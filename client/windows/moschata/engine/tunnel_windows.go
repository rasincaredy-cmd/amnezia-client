package main

import (
	"context"
	"errors"
	"fmt"
	"io"
	"net/netip"
	"strconv"
	"strings"
	"time"

	"github.com/amnezia-vpn/amneziawg-go/v3/conn"
	"github.com/amnezia-vpn/amneziawg-go/v3/device"
	"github.com/amnezia-vpn/amneziawg-go/v3/tun"
	"golang.org/x/sys/windows"
	"golang.zx2c4.com/wireguard/windows/tunnel/winipcfg"
)

var routing = errors.New("routes")

func gateway() (winipcfg.MibIPforwardRow2, error) {
	var best winipcfg.MibIPforwardRow2
	routes, err := winipcfg.GetIPForwardTable2(windows.AF_INET)
	if err != nil {
		return best, routing
	}
	cost := uint64(1) << 34
	for _, r := range routes {
		if r.DestinationPrefix.Prefix().Bits() != 0 || r.Loopback {
			continue
		}
		i, err := r.InterfaceLUID.IPInterface(windows.AF_INET)
		if err != nil || !i.Connected {
			continue
		}
		if m := uint64(i.Metric) + uint64(r.Metric); m < cost {
			best = r
			cost = m
		}
	}
	if best.InterfaceLUID == 0 {
		return best, routing
	}
	return best, nil
}

func (a *attempt) run(ctx context.Context, c settings, exceptions []netip.Addr, pipe io.Writer) error {
	fmt.Fprintln(pipe, "step_adapter")
	gw, err := gateway()
	if err != nil {
		return err
	}
	adapter, err := tun.CreateTUN("Moschata", c.mtu)
	if err != nil {
		return errors.New("adapter")
	}
	id := winipcfg.LUID(adapter.(*tun.NativeTun).LUID())
	if len(a.profile.Exclude)+len(a.profile.Domains)+len(a.profile.Programs) > 0 {
		dialer := externalDialer(gw.InterfaceIndex)
		owner := &ownerLookup{paths: a.profile.Exclude, programs: a.profile.Programs}
		adapter, err = split(ctx, adapter, c, owner.excluded, dialer.DialContext, a.profile.Domains...)
		if err != nil {
			return err
		}
	}
	d := device.NewDevice(adapter, conn.NewDefaultBind(), device.NewLogger(device.LogLevelSilent, ""))
	defer d.Close()
	if d.IpcSet(c.ipc) != nil {
		return invalid
	}
	if id.SetIPAddresses([]netip.Prefix{c.address, netip.MustParsePrefix("fd92:b1ac:802c::2/128")}) != nil {
		return routing
	}
	for _, family := range []winipcfg.AddressFamily{windows.AF_INET, windows.AF_INET6} {
		i, e := id.IPInterface(family)
		if e != nil {
			return routing
		}
		i.UseAutomaticMetric = false
		i.Metric = 1
		i.NLMTU = uint32(c.mtu)
		if family == windows.AF_INET6 && i.NLMTU < 1280 {
			i.NLMTU = 1280
		}
		if i.Set() != nil {
			return routing
		}
	}
	if d.Up() != nil {
		return errors.New("adapter")
	}
	fmt.Fprintln(pipe, "step_handshake")
	tick := time.NewTicker(time.Second)
	defer tick.Stop()
	started := time.Now()
	ready := false
	var connected time.Time
	var checked time.Time
	for {
		select {
		case <-ctx.Done():
			return nil
		case <-d.Wait():
			return errors.New("adapter")
		case <-tick.C:
			info, err := d.IpcGet()
			if err != nil {
				return errors.New("adapter")
			}
			last := handshake(info)
			if last == 0 {
				if time.Since(started) > 18*time.Second {
					return errors.New("timeout")
				}
				continue
			}
			if time.Since(time.Unix(last, 0)) > 3*time.Minute {
				return errors.New("timeout")
			}
			if ready {
				if time.Since(checked) > 5*time.Second {
					current, err := gateway()
					if err != nil || current.InterfaceLUID != gw.InterfaceLUID || current.NextHop.Addr() != gw.NextHop.Addr() {
						return errors.New("network")
					}
					checked = time.Now()
				}
				if stats, ok := ctx.Value(activeStreamsKey{}).(*Stats); ok {
					fmt.Fprintln(pipe, "streams", stats.ActiveConnections.Load())
				}
				reportStats(pipe, info, time.Since(connected))
				continue
			}
			fmt.Fprintln(pipe, "step_routes")
			for _, ip := range exceptions {
				dst := netip.PrefixFrom(ip, 32)
				hop := gw.NextHop.Addr()
				err := gw.InterfaceLUID.AddRoute(dst, hop, 0)
				if err == nil {
					defer gw.InterfaceLUID.DeleteRoute(dst, hop)
				} else if !errors.Is(err, windows.ERROR_OBJECT_ALREADY_EXISTS) {
					return routing
				}
			}
			if id.SetDNS(windows.AF_INET, c.dns, nil) != nil {
				return errors.New("dns")
			}
			defer id.FlushDNS(windows.AF_INET)
			defer id.FlushRoutes(windows.AF_UNSPEC)
			for _, route := range []string{"0.0.0.0/1", "128.0.0.0/1", "::/1", "8000::/1"} {
				dst := netip.MustParsePrefix(route)
				via := netip.IPv4Unspecified()
				if dst.Addr().Is6() {
					via = netip.IPv6Unspecified()
				}
				if id.AddRoute(dst, via, 0) != nil {
					return routing
				}
			}
			ready = true
			connected = time.Now()
			a.connected = true
			fmt.Fprintln(pipe, "connected")
		}
	}
}

func counter(ipc, key string) uint64 {
	for line := range strings.SplitSeq(ipc, "\n") {
		if v, ok := strings.CutPrefix(line, key+"="); ok {
			n, _ := strconv.ParseUint(v, 10, 64)
			return n
		}
	}
	return 0
}

func handshake(ipc string) int64 { return int64(counter(ipc, "last_handshake_time_sec")) }

func reportStats(pipe io.Writer, info string, elapsed time.Duration) {
	fmt.Fprintln(pipe, "stats", int64(elapsed/time.Second), counter(info, "rx_bytes"), counter(info, "tx_bytes"))
}
