package main

import (
	"context"
	"errors"
	"io"
	"net"
	"net/netip"
	"sync"
	"time"

	"github.com/amnezia-vpn/amneziawg-go/v3/tun"
	"gvisor.dev/gvisor/pkg/buffer"
	"gvisor.dev/gvisor/pkg/tcpip"
	"gvisor.dev/gvisor/pkg/tcpip/adapters/gonet"
	"gvisor.dev/gvisor/pkg/tcpip/header"
	"gvisor.dev/gvisor/pkg/tcpip/link/channel"
	"gvisor.dev/gvisor/pkg/tcpip/network/ipv4"
	"gvisor.dev/gvisor/pkg/tcpip/stack"
	"gvisor.dev/gvisor/pkg/tcpip/transport/tcp"
	"gvisor.dev/gvisor/pkg/tcpip/transport/udp"
	"gvisor.dev/gvisor/pkg/waiter"
)

type splitDevice struct {
	tun.Device
	rules   rules
	sites   *siteRoutes
	link    *channel.Endpoint
	stack   *stack.Stack
	ctx     context.Context
	cancel  context.CancelFunc
	dial    func(context.Context, string, string) (net.Conn, error)
	writeMu sync.Mutex
	readMu  sync.Mutex
	closed  bool
	slots   chan struct{}
}

func split(ctx context.Context, adapter tun.Device, c settings, lookup func(flow) bool, dial func(context.Context, string, string) (net.Conn, error), domains ...string) (*splitDevice, error) {
	ctx, cancel := context.WithCancel(ctx)
	s := stack.New(stack.Options{
		NetworkProtocols:   []stack.NetworkProtocolFactory{ipv4.NewProtocol},
		TransportProtocols: []stack.TransportProtocolFactory{tcp.NewProtocol, udp.NewProtocol},
	})
	d := &splitDevice{Device: adapter, ctx: ctx, cancel: cancel, stack: s, link: channel.New(512, uint32(c.mtu), ""),
		sites: newSites(c, domains), rules: rules{c.address.Addr(), lookup, make(map[flow]decision)}, dial: dial, slots: make(chan struct{}, 1024)}
	if adapter.BatchSize() != 1 || s.CreateNIC(1, d.link) != nil || s.SetPromiscuousMode(1, true) != nil || s.SetSpoofing(1, true) != nil {
		d.Close()
		return nil, errors.New("split")
	}
	s.SetRouteTable([]tcpip.Route{{Destination: header.IPv4EmptySubnet, NIC: 1}})
	s.SetTransportProtocolHandler(tcp.ProtocolNumber, tcp.NewForwarder(s, 0, 256, d.forwardTCP).HandlePacket)
	s.SetTransportProtocolHandler(udp.ProtocolNumber, udp.NewForwarder(s, d.forwardUDP).HandlePacket)
	go d.responses()
	return d, nil
}

func (d *splitDevice) Read(bufs [][]byte, sizes []int, off int) (int, error) {
	for {
		n, err := d.Device.Read(bufs, sizes, off)
		if err != nil || n != 1 {
			return n, err
		}
		b := bufs[0][off : off+sizes[0]]
		direct := false
		if d.sites != nil && len(b) >= 20 && b[16] == 198 {
			f, _, valid := parseFlow(b)
			if valid && f.src.Addr() == d.rules.ip {
				_, direct = d.sites.target(f.dst.Addr())
			}
		}
		if !direct && !d.rules.bypass(b, time.Now()) {
			return n, nil
		}
		d.readMu.Lock()
		if d.ctx.Err() != nil {
			d.readMu.Unlock()
			return 0, net.ErrClosed
		}
		pkt := stack.NewPacketBuffer(stack.PacketBufferOptions{Payload: buffer.MakeWithData(append([]byte(nil), b...))})
		d.link.InjectInbound(ipv4.ProtocolNumber, pkt)
		pkt.DecRef()
		d.readMu.Unlock()
	}
}

func (d *splitDevice) Write(b [][]byte, off int) (int, error) {
	d.writeMu.Lock()
	defer d.writeMu.Unlock()
	if d.closed {
		return 0, net.ErrClosed
	}
	if d.sites != nil && len(b) == 1 && len(b[0]) >= off+28 && b[0][off+9] == 17 && b[0][off+21] == 53 {
		return d.Device.Write([][]byte{d.sites.rewrite(b[0][off:])}, 0)
	}
	return d.Device.Write(b, off)
}

func (d *splitDevice) responses() {
	for {
		pkt := d.link.ReadContext(d.ctx)
		if pkt == nil {
			return
		}
		v := pkt.ToView()
		pkt.DecRef()
		_, err := d.Write([][]byte{v.AsSlice()}, 0)
		v.Release()
		if err != nil {
			return
		}
	}
}

func (d *splitDevice) Close() error {
	d.writeMu.Lock()
	if d.closed {
		d.writeMu.Unlock()
		return nil
	}
	d.closed = true
	d.cancel()
	d.writeMu.Unlock()
	err := d.Device.Close()
	d.readMu.Lock()
	d.stack.Close()
	d.link.Close()
	d.readMu.Unlock()
	return err
}

func (d *splitDevice) destination(id stack.TransportEndpointID) string {
	dst, _ := d.sites.target(netip.AddrFrom4(id.LocalAddress.As4()))
	return netip.AddrPortFrom(dst, id.LocalPort).String()
}

func (d *splitDevice) forwardTCP(req *tcp.ForwarderRequest) {
	select {
	case d.slots <- struct{}{}:
		defer func() { <-d.slots }()
	default:
		req.Complete(true)
		return
	}
	remote, err := d.dial(d.ctx, "tcp4", d.destination(req.ID()))
	if err != nil {
		req.Complete(true)
		return
	}
	defer remote.Close()
	var q waiter.Queue
	ep, e := req.CreateEndpoint(&q)
	req.Complete(e != nil)
	if e != nil {
		return
	}
	local := gonet.NewTCPConn(&q, ep)
	defer local.Close()
	done := make(chan struct{}, 2)
	copyStream := func(to, from net.Conn) {
		_, err := io.Copy(to, from)
		if cw, ok := to.(interface{ CloseWrite() error }); ok && err == nil {
			cw.CloseWrite()
		} else {
			to.Close()
		}
		done <- struct{}{}
	}
	go copyStream(local, remote)
	go copyStream(remote, local)
	for range 2 {
		select {
		case <-done:
		case <-d.ctx.Done():
			return
		}
	}
}

func (d *splitDevice) forwardUDP(req *udp.ForwarderRequest) {
	select {
	case d.slots <- struct{}{}:
	default:
		return
	}
	var q waiter.Queue
	ep, e := req.CreateEndpoint(&q)
	if e != nil {
		<-d.slots
		return
	}
	addr := d.destination(req.ID())
	go func() {
		defer func() { <-d.slots }()
		local := gonet.NewUDPConn(d.stack, &q, ep)
		defer local.Close()
		remote, err := d.dial(d.ctx, "udp4", addr)
		if err != nil {
			return
		}
		defer remote.Close()
		done := make(chan struct{}, 2)
		pump := func(to, from net.Conn) {
			defer func() { done <- struct{}{} }()
			buf := make([]byte, 65535)
			for {
				n, err := from.Read(buf)
				if err != nil {
					return
				}
				until := time.Now().Add(90 * time.Second)
				local.SetDeadline(until)
				remote.SetDeadline(until)
				if _, err = to.Write(buf[:n]); err != nil {
					return
				}
			}
		}
		go pump(local, remote)
		go pump(remote, local)
		select {
		case <-done:
		case <-d.ctx.Done():
		}
	}()
}
