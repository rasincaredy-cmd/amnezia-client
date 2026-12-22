package main

import (
	"encoding/binary"
	"math/rand/v2"
	"net/netip"
	"slices"
	"strings"
	"sync"

	"golang.org/x/net/dns/dnsmessage"
	"gvisor.dev/gvisor/pkg/tcpip/checksum"
	"gvisor.dev/gvisor/pkg/tcpip/header"
)

type siteRoutes struct {
	suffix  map[string]bool
	servers []netip.Addr
	client  netip.Addr
	mu      sync.RWMutex
	alias   map[netip.Addr]netip.Addr
	targets map[netip.Addr]netip.Addr
	next    uint32
}

func newSites(c settings, names []string) *siteRoutes {
	if len(names) == 0 {
		return nil
	}
	s := &siteRoutes{suffix: make(map[string]bool), servers: c.dns, client: c.address.Addr(), alias: make(map[netip.Addr]netip.Addr), targets: make(map[netip.Addr]netip.Addr), next: rand.Uint32N(1 << 17)}
	for _, domain := range names {
		s.suffix[domain] = true
	}
	return s
}

func (s *siteRoutes) matches(host string) bool {
	name := strings.TrimSuffix(strings.ToLower(host), ".")
	for name != "" {
		if s.suffix[name] {
			return true
		}
		_, name, _ = strings.Cut(name, ".")
	}
	return false
}

func (s *siteRoutes) virtual(ip netip.Addr) netip.Addr {
	s.mu.Lock()
	defer s.mu.Unlock()
	if a, ok := s.alias[ip]; ok {
		return a
	}
	if len(s.alias) >= 60000 {
		return netip.Addr{}
	}
	for {
		n := s.next
		s.next++
		a := netip.AddrFrom4([4]byte{198, 18 + byte(n>>16&1), byte(n >> 8), byte(n)})
		if a == s.client || slices.Contains(s.servers, a) || byte(n) == 0 || byte(n) == 255 {
			continue
		}
		s.alias[ip] = a
		s.targets[a] = ip
		return a
	}
}

func (s *siteRoutes) target(ip netip.Addr) (netip.Addr, bool) {
	if s == nil || !ip.Is4() {
		return ip, false
	}
	b := ip.As4()
	if b[0] != 198 || b[1]&254 != 18 {
		return ip, false
	}
	s.mu.RLock()
	dst, ok := s.targets[ip]
	s.mu.RUnlock()
	if !ok {
		return ip, false
	}
	return dst, true
}

func (s *siteRoutes) rewrite(b []byte) []byte {
	if s == nil || len(b) < 40 || b[0] != 0x45 || b[9] != 17 || b[20] != 0 || b[21] != 53 ||
		binary.BigEndian.Uint16(b[6:])&0x3fff != 0 || int(binary.BigEndian.Uint16(b[2:])) != len(b) ||
		netip.AddrFrom4([4]byte(b[16:20])) != s.client || !slices.Contains(s.servers, netip.AddrFrom4([4]byte(b[12:16]))) {
		return b
	}
	var m dnsmessage.Message
	if m.Unpack(b[28:]) != nil || !m.Response || m.OpCode != 0 || m.Truncated || m.RCode != dnsmessage.RCodeSuccess || len(m.Questions) != 1 || len(m.Answers) == 0 {
		return b
	}
	q := m.Questions[0]
	if q.Class != dnsmessage.ClassINET || !s.matches(q.Name.String()) {
		return b
	}
	switch q.Type {
	case dnsmessage.TypeA:
		name := q.Name.String()
		ttl := uint32(20)
		for i := 0; i < 12; i++ {
			found := false
			for _, r := range m.Answers {
				if c, ok := r.Body.(*dnsmessage.CNAMEResource); ok && strings.EqualFold(r.Header.Name.String(), name) {
					name = c.CNAME.String()
					ttl = min(ttl, r.Header.TTL)
					found = true
					break
				}
			}
			if !found {
				break
			}
		}
		var records []dnsmessage.Resource
		for _, r := range m.Answers {
			a, ok := r.Body.(*dnsmessage.AResource)
			if !ok || r.Header.Class != dnsmessage.ClassINET || !strings.EqualFold(r.Header.Name.String(), name) {
				continue
			}
			ip := netip.AddrFrom4(a.A)
			if !ip.IsGlobalUnicast() || ip.IsPrivate() {
				continue
			}
			alias := s.virtual(ip)
			if !alias.IsValid() {
				return b
			}
			r.Header.Name = q.Name
			r.Header.TTL = min(ttl, r.Header.TTL)
			r.Body = &dnsmessage.AResource{A: alias.As4()}
			records = append(records, r)
		}
		if len(records) == 0 {
			return b
		}
		m.Answers = records
	case dnsmessage.TypeAAAA, 65:
		m.Answers = nil
	default:
		return b
	}
	m.AuthenticData = false
	m.Authoritative = false
	m.Authorities = nil
	m.Additionals = nil
	payload, err := m.Pack()
	if err != nil || len(payload)+28 > len(b) {
		return b
	}
	result := make([]byte, len(payload)+28)
	copy(result, b[:28])
	copy(result[28:], payload)
	ip := header.IPv4(result)
	ip.SetTotalLength(uint16(len(result)))
	ip.SetChecksum(0)
	ip.SetChecksum(^ip.CalculateChecksum())
	udp := header.UDP(result[20:])
	udp.SetLength(uint16(len(result) - 20))
	udp.SetChecksum(0)
	sum := header.PseudoHeaderChecksum(header.UDPProtocolNumber, ip.SourceAddress(), ip.DestinationAddress(), udp.Length())
	sum = ^checksum.Checksum(result[20:], sum)
	if sum == 0 {
		sum = 0xffff
	}
	udp.SetChecksum(sum)
	return result
}
