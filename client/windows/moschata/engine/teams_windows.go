package main

import (
	"context"
	"encoding/binary"
	"errors"
	"fmt"
	"io"
	"net"
	"net/netip"
	"os"
	"path/filepath"
	"strings"
	"sync"
	"syscall"
	"time"
	"unsafe"

	"golang.org/x/sys/windows"
)

type relayEventKey struct{}
type activeStreamsKey struct{}

func runRelayGroups(ctx context.Context, requested int, run func(int, []int)) {
	total := max(workersPerGroup, requested)
	var wg sync.WaitGroup
	defer wg.Wait()
	for start := 0; start < total; start += workersPerGroup {
		if start > 0 {
			select {
			case <-ctx.Done():
				return
			case <-time.After(650 * time.Millisecond):
			}
		}
		ids := make([]int, workersPerGroup)
		for i := range ids {
			ids[i] = start + i + 1
		}
		wg.Add(1)
		go func() { defer wg.Done(); run(1+start/workersPerGroup, ids) }()
	}
}

var relayDialer net.Dialer

func relayReport(ctx context.Context, code string) {
	if code == "" {
		return
	}
	events, ok := ctx.Value(relayEventKey{}).(chan string)
	if !ok {
		return
	}
	select {
	case events <- code:
	case <-ctx.Done():
	default:
	}
}

func relayFailure(message string) string {
	switch {
	case strings.Contains(message, "привязан к другому"):
		return "device"
	case strings.Contains(message, "FATAL_AUTH"):
		return "access"
	}
	return ""
}

func GetCreds(ctx context.Context, link string, streamID int) (string, string, []string, error) {
	return getStreamCache(streamID).getOrRefresh(ctx, link, streamID, fetchTeamsCredentials)
}

func useRelayInterface() error {
	route, err := gateway()
	if err != nil {
		return err
	}
	dns, err := route.InterfaceLUID.DNS()
	if err != nil {
		return errors.New("dns")
	}
	var servers []string
	for _, addr := range dns {
		if addr.Is4() {
			servers = append(servers, net.JoinHostPort(addr.String(), "53"))
		}
	}
	if len(servers) == 0 {
		return errors.New("dns")
	}
	ipv4 := externalDialer(route.InterfaceIndex)
	relayDialer = ipv4
	relayDialer.Resolver = &net.Resolver{PreferGo: true, Dial: func(ctx context.Context, network, _ string) (net.Conn, error) {
		for _, address := range servers {
			conn, err := ipv4.DialContext(ctx, network+"4", address)
			if err == nil {
				return conn, nil
			}
		}
		return nil, errors.New("dns")
	}}
	return nil
}

func externalDialer(ifIndex uint32) net.Dialer {
	var index [4]byte
	binary.BigEndian.PutUint32(index[:], ifIndex)
	return net.Dialer{Timeout: turnDialTimeout, Control: func(network, address string, raw syscall.RawConn) error {
		if network != "tcp4" && network != "udp4" {
			return errors.New("IPv4 relay interface required")
		}
		var socketError error
		if err := raw.Control(func(fd uintptr) {
			const ipUnicastIf = 31
			socketError = windows.SetsockoptInt(windows.Handle(fd), windows.IPPROTO_IP, ipUnicastIf, int(binary.LittleEndian.Uint32(index[:])))
		}); err != nil {
			return err
		}
		return socketError
	}}
}

func connectTeams(ctx context.Context, p profile, pipe io.Writer, startTunnel func(context.Context, settings, []netip.Addr, io.Writer) error) error {
	if err := useRelayInterface(); err != nil {
		return err
	}
	peer, err := net.ResolveUDPAddr("udp4", p.Peer)
	if err != nil {
		return invalid
	}
	wrap, err := deriveWrapKey(p.Password)
	if err != nil {
		return invalid
	}
	if folder := os.Getenv("LOCALAPPDATA"); filepath.IsAbs(folder) {
		cache := filepath.Join(folder, "Moschata", "Moschata VPN")
		if os.MkdirAll(cache, 0700) == nil {
			setTeamsCacheFile(filepath.Join(cache, "teams.dat"))
		}
	}
	enableTeamsUseTracking()
	local, err := net.ListenUDP("udp4", &net.UDPAddr{IP: net.IPv4(127, 0, 0, 1)})
	if err != nil {
		return errors.New("relay_socket")
	}
	events := make(chan string, 16)
	parent := ctx
	ctx, cancel := context.WithCancel(context.WithValue(ctx, relayEventKey{}, events))
	stats := NewStats()
	ctx = context.WithValue(ctx, activeStreamsKey{}, stats)
	dispatcher := NewDispatcher(ctx, local, stats)

	config := make(chan string, 1)
	stopped := make(chan struct{})
	defer func() {
		cancel()
		local.Close()
		dispatcher.Shutdown()
		<-stopped
	}()
	localPort := fmt.Sprint(local.LocalAddr().(*net.UDPAddr).Port)
	transport := p.Transport
	if transport == "" {
		transport = turnTransportTCP
	}
	tp := &TurnParams{Hashes: []string{teamsLinkPlaceholder}, WrapKey: wrap, ObfsMode: normalizeObfsMode("unified"), Transport: transport}
	var pause int32
	fmt.Fprintln(pipe, "step_teams")
	go func() {
		defer close(stopped)
		gate := newConfigGate(config)
		runRelayGroups(ctx, p.Workers, func(group int, ids []int) {
			WorkerGroup(ctx, group, 0, tp, peer, dispatcher, localPort, gate, ids, &pause, p.DeviceID, p.Password, stats, nil, nil)
		})
	}()
	credentialsFailed := false
	requested := false
	timer := time.NewTimer(80 * time.Second)
	defer timer.Stop()
	for {
		select {
		case <-ctx.Done():
			return nil
		case <-stopped:
			for len(events) > 0 {
				if code := <-events; !strings.HasPrefix(code, "step_") {
					return errors.New(code)
				}
			}
			if credentialsFailed {
				return errors.New("teams")
			}
			return errors.New("relay")
		case <-timer.C:
			return errors.New("relay_timeout")
		case code := <-events:
			if code == "teams" {
				credentialsFailed = true
				continue
			}
			if code == "step_relay" && requested {
				continue
			}
			if code == "step_config" {
				if requested {
					code = "step_next"
				}
				requested = true
			}
			if strings.HasPrefix(code, "step_") {
				fmt.Fprintln(pipe, code)
				continue
			}
			return errors.New(code)
		case raw := <-config:
			cfg, err := parse(raw, true)
			if err != nil || cfg.endpoint.Port() != uint16(local.LocalAddr().(*net.UDPAddr).Port) {
				return invalid
			}
			done := make(chan struct{})
			go func() {
				select {
				case <-stopped:
					cancel()
				case <-done:
				case <-ctx.Done():
				}
			}()
			err = startTunnel(ctx, cfg, nil, pipe)
			close(done)
			if err == nil && parent.Err() == nil && ctx.Err() != nil {
				return errors.New("relay")
			}
			return err
		}
	}
}

func readRelayCache(path string) ([]byte, error) {
	raw, err := os.ReadFile(path)
	if err != nil {
		return nil, err
	}
	return protectRelayCache(raw, false)
}

func writeRelayCache(file *os.File, data []byte) (int, error) {
	encrypted, err := protectRelayCache(data, true)
	if err != nil {
		return 0, err
	}
	return file.Write(encrypted)
}

func protectRelayCache(data []byte, encrypt bool) ([]byte, error) {
	if len(data) == 0 {
		return nil, errors.New("empty relay cache")
	}
	in := windows.DataBlob{Size: uint32(len(data)), Data: &data[0]}
	var out windows.DataBlob
	var err error
	if encrypt {
		err = windows.CryptProtectData(&in, nil, nil, 0, nil, windows.CRYPTPROTECT_UI_FORBIDDEN, &out)
	} else {
		err = windows.CryptUnprotectData(&in, nil, nil, 0, nil, windows.CRYPTPROTECT_UI_FORBIDDEN, &out)
	}
	if err != nil {
		return nil, err
	}
	defer windows.LocalFree(windows.Handle(uintptr(unsafe.Pointer(out.Data))))
	result := unsafe.Slice(out.Data, int(out.Size))
	defer clear(result)
	return append([]byte(nil), result...), nil
}
