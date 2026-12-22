package main

import (
	"encoding/binary"
	"net/netip"
	"path/filepath"
	"strings"
	"time"
	"unsafe"

	"golang.org/x/sys/windows"
)

var ipHelper = windows.NewLazySystemDLL("iphlpapi.dll")
var tcpTable = ipHelper.NewProc("GetExtendedTcpTable")
var udpTable = ipHelper.NewProc("GetExtendedUdpTable")

type flow struct {
	src, dst netip.AddrPort
	tcp      bool
}

func parseFlow(b []byte) (flow, bool, bool) {
	if len(b) < 20 || b[0]>>4 != 4 || b[9] != 6 && b[9] != 17 || binary.BigEndian.Uint16(b[6:])&0x3fff != 0 {
		return flow{}, false, false
	}
	off := int(b[0]&15) * 4
	if off < 20 || len(b) < off+8 || b[9] == 6 && len(b) < off+20 {
		return flow{}, false, false
	}
	f := flow{
		netip.AddrPortFrom(netip.AddrFrom4([4]byte(b[12:16])), binary.BigEndian.Uint16(b[off:])),
		netip.AddrPortFrom(netip.AddrFrom4([4]byte(b[16:20])), binary.BigEndian.Uint16(b[off+2:])),
		b[9] == 6,
	}
	return f, f.tcp && b[off+13]&0x12 == 2, f.dst.Addr().IsGlobalUnicast() && f.dst.Port() != 0 && f.dst.Port() != 53
}

type ownerLookup struct {
	buf      []byte
	paths    []string
	programs []string
}

func (o *ownerLookup) pid(f flow) uint32 {
	proc, class, stride := udpTable, uintptr(1), 12
	if f.tcp {
		proc, class, stride = tcpTable, 5, 24
	}
	if len(o.buf) == 0 {
		o.buf = make([]byte, 16384)
	}
	for attempts := 0; attempts < 3; attempts++ {
		size := uint32(len(o.buf))
		rc, _, _ := proc.Call(uintptr(unsafe.Pointer(&o.buf[0])), uintptr(unsafe.Pointer(&size)), 0, windows.AF_INET, class, 0)
		if rc == uintptr(windows.ERROR_INSUFFICIENT_BUFFER) && size < 32<<20 {
			o.buf = make([]byte, size+4096)
			continue
		}
		if rc != 0 || size < 4 {
			return 0
		}
		n := binary.LittleEndian.Uint32(o.buf)
		if n > (size-4)/uint32(stride) {
			return 0
		}
		var found uint32
		for row := range int(n) {
			b := o.buf[4+row*stride:]
			if f.tcp {
				b = b[4:]
				if binary.BigEndian.Uint16(b[12:]) != f.dst.Port() || [4]byte(b[8:12]) != f.dst.Addr().As4() {
					continue
				}
			}
			if binary.BigEndian.Uint16(b[4:]) != f.src.Port() {
				continue
			}
			local := [4]byte(b[:4])
			if local != f.src.Addr().As4() && (f.tcp || local != [4]byte{}) {
				continue
			}
			pidOffset := 8
			if f.tcp {
				pidOffset = 16
			}
			pid := binary.LittleEndian.Uint32(b[pidOffset:])
			if pid == 0 || found != 0 && found != pid {
				return 0
			}
			found = pid
		}
		return found
	}
	return 0
}

func (o *ownerLookup) excluded(f flow) bool {
	if len(o.paths) == 0 && len(o.programs) == 0 {
		return false
	}
	pid := o.pid(f)
	if pid == 0 {
		return false
	}
	h, err := windows.OpenProcess(windows.PROCESS_QUERY_LIMITED_INFORMATION, false, pid)
	if err != nil {
		return false
	}
	defer windows.CloseHandle(h)
	buf := make([]uint16, 1024)
	n := uint32(len(buf))
	if windows.QueryFullProcessImageName(h, 0, &buf[0], &n) != nil {
		return false
	}
	image := windows.UTF16ToString(buf[:n])
	for _, name := range o.programs {
		if strings.EqualFold(name, filepath.Base(image)) {
			return true
		}
	}
	for _, path := range o.paths {
		if strings.EqualFold(image, filepath.Clean(path)) {
			return true
		}
	}
	return false
}

type decision struct {
	direct bool
	until  time.Time
}

type rules struct {
	ip     netip.Addr
	lookup func(flow) bool
	flows  map[flow]decision
}

func (r *rules) bypass(b []byte, now time.Time) bool {
	f, syn, ok := parseFlow(b)
	if !ok || f.src.Addr() != r.ip {
		return false
	}
	d, exists := r.flows[f]
	if !syn && exists && now.Before(d.until) {
		return d.direct
	}
	if f.tcp && !syn && !exists {
		return false
	}
	if len(r.flows) >= 8192 {
		for k, v := range r.flows {
			if !now.Before(v.until) {
				delete(r.flows, k)
			}
		}
		if len(r.flows) >= 8192 && !exists {
			return false
		}
	}
	direct := r.lookup(f)
	ttl := time.Second
	if !f.tcp && direct {
		delete(r.flows, f)
		return true
	}
	if f.tcp {
		if !direct {
			delete(r.flows, f)
			return false
		}
		ttl = 2 * time.Minute
	}
	r.flows[f] = decision{direct, now.Add(ttl)}
	return direct
}
