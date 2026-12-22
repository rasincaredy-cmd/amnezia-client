package main

import (
	"bytes"
	"context"
	"errors"
	"io"
	"net"
	"net/netip"
	"os"
	"path/filepath"
	"strings"
	"testing"
	"time"

	"github.com/amnezia-vpn/amneziawg-go/v3/tun/netstack"
)

func TestOwner(t *testing.T) {
	exe, err := os.Executable()
	if err != nil {
		t.Fatal(err)
	}
	l, err := net.Listen("tcp4", "127.0.0.1:0")
	if err != nil {
		t.Fatal(err)
	}
	defer l.Close()
	tcp, err := net.Dial("tcp4", l.Addr().String())
	if err != nil {
		t.Fatal(err)
	}
	defer tcp.Close()
	accepted, err := l.Accept()
	if err != nil {
		t.Fatal(err)
	}
	defer accepted.Close()
	udp, err := net.ListenPacket("udp4", "0.0.0.0:0")
	if err != nil {
		t.Fatal(err)
	}
	defer udp.Close()
	for _, f := range []flow{
		{tcp.LocalAddr().(*net.TCPAddr).AddrPort(), tcp.RemoteAddr().(*net.TCPAddr).AddrPort(), true},
		{netip.AddrPortFrom(netip.MustParseAddr("192.0.2.2"), uint16(udp.LocalAddr().(*net.UDPAddr).Port)), netip.MustParseAddrPort("192.0.2.1:3456"), false},
	} {
		o := ownerLookup{paths: []string{strings.ToUpper(exe)}}
		if o.pid(f) != uint32(os.Getpid()) || !o.excluded(f) {
			t.Fatalf("owner mismatch tcp=%v", f.tcp)
		}
		o.paths = []string{exe + ".other"}
		if o.excluded(f) {
			t.Fatal("unselected owner excluded")
		}
		o.programs = []string{filepath.Base(exe)}
		if !o.excluded(f) {
			t.Fatal("missing preset program")
		}
	}
}

func TestChangedOwner(t *testing.T) {
	b := []byte{0x45, 0, 0, 28, 0, 0, 0, 0, 64, 17, 0, 0, 192, 0, 2, 2, 192, 0, 2, 3, 12, 34, 1, 187, 0, 8, 0, 0}
	selected := true
	r := rules{netip.MustParseAddr("192.0.2.2"), func(flow) bool { return selected }, make(map[flow]decision)}
	now := time.Now()
	if !r.bypass(b, now) {
		t.Fatal("UDP exclusion missed")
	}
	selected = false
	if r.bypass(b, now) {
		t.Fatal("reused port sent outside VPN")
	}
	selected = true
	b[22], b[23] = 0, 53
	if r.bypass(b, now) {
		t.Fatal("DNS sent outside VPN")
	}
	for i := range len(b) {
		if r.bypass(b[:i], now) {
			t.Fatal("truncated packet")
		}
	}
}

func TestSplit(t *testing.T) {
	interfaces, err := net.Interfaces()
	if err != nil {
		t.Fatal(err)
	}
	var index uint32
	for _, nic := range interfaces {
		if nic.Flags&net.FlagLoopback != 0 {
			index = uint32(nic.Index)
			break
		}
	}
	if index == 0 {
		t.Fatal("loopback adapter not found")
	}
	dialer := externalDialer(index)
	for _, proto := range []string{"tcp4", "udp4", "site-tcp4", "site-udp4"} {
		t.Run(proto, func(t *testing.T) {
			proto, site := strings.CutPrefix(proto, "site-")
			ctx, cancel := context.WithTimeout(context.Background(), 4*time.Second)
			defer cancel()
			ip := netip.MustParseAddr("192.0.2.2")
			dest := netip.MustParseAddrPort("192.0.2.1:1234")
			nic, client, err := netstack.CreateNetTUN([]netip.Addr{ip}, nil, 1350)
			if err != nil {
				t.Fatal(err)
			}
			selected := func(f flow) bool { return !site && f.src.Addr() == ip && f.dst == dest && f.tcp == (proto == "tcp4") }
			dial := func(ctx context.Context, network, addr string) (net.Conn, error) {
				if network != proto || addr != dest.String() {
					return nil, errors.New("wrong destination")
				}
				if proto == "tcp4" {
					listener, err := net.Listen("tcp4", "127.0.0.1:0")
					if err != nil {
						return nil, err
					}
					go func() {
						defer listener.Close()
						c, err := listener.Accept()
						if err == nil {
							defer c.Close()
							io.Copy(c, c)
						}
					}()
					return dialer.DialContext(ctx, "tcp4", listener.Addr().String())
				}
				listener, err := net.ListenPacket("udp4", "127.0.0.1:0")
				if err != nil {
					return nil, err
				}
				go func() {
					defer listener.Close()
					buf := make([]byte, 1500)
					listener.SetDeadline(time.Now().Add(4 * time.Second))
					n, src, err := listener.ReadFrom(buf)
					if err == nil {
						listener.WriteTo(buf[:n], src)
					}
				}()
				return dialer.DialContext(ctx, "udp4", listener.LocalAddr().String())
			}
			d, err := split(ctx, nic, settings{address: netip.PrefixFrom(ip, 32), mtu: 1350}, selected, dial, "example.test")
			if err != nil {
				t.Fatal(err)
			}
			defer d.Close()
			vpn := make(chan flow, 4)
			go func() {
				b := make([]byte, 1600)
				sizes := []int{0}
				for {
					n, err := d.Read([][]byte{b}, sizes, 16)
					if err != nil {
						return
					}
					if n == 1 {
						f, _, _ := parseFlow(b[16 : 16+sizes[0]])
						select {
						case vpn <- f:
						case <-ctx.Done():
							return
						}
					}
				}
			}()
			endpoint := dest
			if site {
				endpoint = netip.AddrPortFrom(d.sites.virtual(dest.Addr()), dest.Port())
			}
			var c net.Conn
			if proto == "tcp4" {
				c, err = client.DialContextTCPAddrPort(ctx, endpoint)
			} else {
				c, err = client.DialUDPAddrPort(netip.AddrPort{}, endpoint)
			}
			if err != nil {
				t.Fatal(err)
			}
			defer c.Close()
			c.SetDeadline(time.Now().Add(3 * time.Second))
			if _, err = c.Write([]byte("test")); err != nil {
				t.Fatal(err)
			}
			msg := make([]byte, 4)
			if _, err = io.ReadFull(c, msg); err != nil || string(msg) != "test" {
				t.Fatal("echo", err)
			}
			normal, err := client.DialUDPAddrPort(netip.AddrPort{}, netip.MustParseAddrPort("192.0.2.1:443"))
			if err != nil {
				t.Fatal(err)
			}
			defer normal.Close()
			if _, err = normal.Write([]byte("stay in vpn")); err != nil {
				t.Fatal(err)
			}
			select {
			case f := <-vpn:
				if f.dst.Port() != 443 {
					t.Fatal("wrong flow in vpn")
				}
			case <-ctx.Done():
				t.Fatal("missing default route")
			}
		})
	}
}

func TestRecovery(t *testing.T) {
	var out bytes.Buffer
	reportStats(&out, "private_key=secret\nrx_bytes=3000\ntx_bytes=50\n", 5*time.Second)
	if out.String() != "stats 5 3000 50\n" {
		t.Fatal("unexpected telemetry")
	}
	for _, tc := range []struct {
		connected, enabled bool
		code               string
		want               int
	}{
		{true, true, "network", 6}, {false, true, "timeout", 1}, {true, true, "device", 1}, {true, false, "network", 1},
	} {
		count := 0
		err := supervise(context.Background(), profile{Reconnect: tc.enabled}, &out, func(a *attempt, ctx context.Context, w io.Writer) error {
			count++
			a.connected = tc.connected && count == 1
			return errors.New(tc.code)
		}, func(int) time.Duration { return 0 })
		if err == nil || count != tc.want {
			t.Fatal(tc.code, count)
		}
	}
	ctx, cancel := context.WithCancel(context.Background())
	err := supervise(ctx, profile{Reconnect: true}, &out, func(a *attempt, ctx context.Context, w io.Writer) error {
		a.connected = true
		return errors.New("network")
	}, func(int) time.Duration { cancel(); return time.Hour })
	if err != nil {
		t.Fatal("cancel")
	}
}
