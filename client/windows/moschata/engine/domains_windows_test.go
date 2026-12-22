package main

import (
	"bytes"
	"context"
	"golang.org/x/net/dns/dnsmessage"
	"gvisor.dev/gvisor/pkg/tcpip/checksum"
	"gvisor.dev/gvisor/pkg/tcpip/header"
	"net"
	"net/netip"
	"testing"
	"time"
)

func TestSiteDNS(t *testing.T) {
	s := newSites(settings{address: netip.MustParsePrefix("192.0.2.2/32"), dns: []netip.Addr{netip.MustParseAddr("192.0.2.1")}}, []string{"example.test"})
	if !s.matches("WWW.Example.test.") || s.matches("otherexample.test") || s.matches("example.test.com") {
		t.Fatal("domain boundaries")
	}
	build := func(name string) []byte {
		q := dnsmessage.Question{Name: dnsmessage.MustNewName(name), Class: dnsmessage.ClassINET, Type: dnsmessage.TypeA}
		m := dnsmessage.Message{Header: dnsmessage.Header{ID: 99, Response: true}, Questions: []dnsmessage.Question{q}, Answers: []dnsmessage.Resource{{Header: dnsmessage.ResourceHeader{Name: q.Name, Class: q.Class, Type: q.Type, TTL: 120}, Body: &dnsmessage.AResource{A: [4]byte{192, 0, 2, 3}}}}}
		data, err := m.Pack()
		if err != nil {
			t.Fatal(err)
		}
		packet := append([]byte{0x45, 0, 0, 0, 0, 0, 0, 0, 64, 17, 0, 0, 192, 0, 2, 1, 192, 0, 2, 2, 0, 53, 0x24, 0x34, 0, 0, 0, 0}, data...)
		header.IPv4(packet).SetTotalLength(uint16(len(packet)))
		header.UDP(packet[20:]).SetLength(uint16(len(packet) - 20))
		return packet
	}
	packet := build("www.example.test.")
	updated := s.rewrite(packet)
	ip := header.IPv4(updated)
	udp := header.UDP(updated[20:])
	if ip.CalculateChecksum() != 0xffff || !udp.IsChecksumValid(ip.SourceAddress(), ip.DestinationAddress(), checksum.Checksum(updated[28:], 0)) {
		t.Fatal("invalid checksums")
	}
	var answer dnsmessage.Message
	if answer.Unpack(updated[28:]) != nil || len(answer.Answers) != 1 {
		t.Fatal("bad DNS")
	}
	a := netip.AddrFrom4(answer.Answers[0].Body.(*dnsmessage.AResource).A)
	dst, ok := s.target(a)
	if !ok || dst.String() != "192.0.2.3" || a == dst {
		t.Fatal("route")
	}
	other := build("another.test.")
	if !bytes.Equal(other, s.rewrite(other)) {
		t.Fatal("shared address leaked")
	}
	if _, ok = s.target(dst); ok {
		t.Fatal("original address bypassed")
	}
	for i := range len(packet) {
		s.rewrite(packet[:i])
	}
}

func TestLostWindowsConfig(t *testing.T) {
	ctx, cancel := context.WithTimeout(context.Background(), 7*time.Second)
	defer cancel()
	ch := make(chan string, 1)
	gate := newConfigGate(ch)
	first, server := net.Pipe()
	defer first.Close()
	defer server.Close()
	server.SetDeadline(time.Now().Add(6 * time.Second))
	result := make(chan error, 1)
	start := time.Now()
	go func() { _, err := gate.authenticate(ctx, first, false, "8000", "id", "pw"); result <- err }()
	buf := make([]byte, 128)
	if n, err := server.Read(buf); err != nil || string(buf[:n]) != "GETCONF:8000|id|pw" {
		t.Fatal("no initial WG request")
	}
	next := &configConn{reply: "[Interface]"}
	ok, err := gate.authenticate(ctx, next, false, "8000", "id", "pw")
	if !ok || err != nil || <-result == nil || len(ch) != 1 || time.Since(start) > 5*time.Second {
		t.Fatal("lost WG reply not recovered")
	}
	t.Log("recovered", time.Since(start))
}
