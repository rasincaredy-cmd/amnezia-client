package main

import (
	"bytes"
	"encoding/base64"
	"encoding/hex"
	"errors"
	"fmt"
	"net/netip"
	"path/filepath"
	"strconv"
	"strings"
)

type profile struct {
	Config    string
	Peer      string
	Password  string
	DeviceID  string
	Exclude   []string
	Domains   []string
	Programs  []string
	Workers   int
	Transport string
	Reconnect bool
	Expires   int64
}

type settings struct {
	address  netip.Prefix
	dns      []netip.Addr
	endpoint netip.AddrPort
	mtu      int
	ipc      string
}

var invalid = errors.New("profile")

func (p profile) valid() bool {
	if p.Workers < 0 || p.Workers > 4*workersPerGroup || p.Workers%workersPerGroup != 0 || p.Transport != "" && p.Transport != turnTransportTCP && p.Transport != turnTransportUDP {
		return false
	}
	if len(p.Domains) > 1024 || len(p.Programs) > 64 {
		return false
	}
	for _, domain := range p.Domains {
		if len(domain) > 253 || !strings.Contains(domain, ".") {
			return false
		}
		for _, label := range strings.Split(domain, ".") {
			if len(label) == 0 || len(label) > 63 || strings.Trim(label, "-") != label {
				return false
			}
			for _, r := range label {
				if !(r >= 'a' && r <= 'z' || r >= '0' && r <= '9' || r == '-') {
					return false
				}
			}
		}
	}
	for _, app := range p.Programs {
		if app != filepath.Base(app) || filepath.Ext(app) != ".exe" {
			return false
		}
	}
	if len(p.Exclude) > 128 {
		return false
	}
	for _, path := range p.Exclude {
		if len(path) > 4096 || !filepath.IsAbs(path) || len(filepath.VolumeName(path)) != 2 || !strings.EqualFold(filepath.Ext(path), ".exe") {
			return false
		}
	}
	if p.Config != "" {
		_, err := parse(p.Config, false)
		return err == nil && p.Peer == ""
	}
	addr, err := netip.ParseAddrPort(p.Peer)
	return err == nil && addr.Addr().Is4() && addr.Port() != 0 && !addr.Addr().IsLoopback() && !addr.Addr().IsUnspecified() &&
		p.Password != "" && !strings.ContainsAny(p.Password+p.DeviceID, "|\r\n") && p.DeviceID != ""
}

func parse(raw string, relay bool) (settings, error) {
	c := settings{mtu: 1350}
	fields := map[string]string{}
	section := ""
	for _, line := range strings.Split(raw, "\n") {
		line, _, _ = strings.Cut(line, "#")
		line = strings.TrimSpace(line)
		if line == "" {
			continue
		}
		if line == "[Interface]" && section == "" || line == "[Peer]" && section == "[Interface]" {
			section = line
			continue
		}
		key, val, ok := strings.Cut(line, "=")
		key = strings.ToLower(strings.TrimSpace(key))
		val = strings.TrimSpace(val)
		if !ok || fields[key] != "" || val == "" || strings.ContainsAny(val, "\r\x00") || section == "" {
			return c, invalid
		}
		fields[key] = val
	}
	if section != "[Peer]" {
		return c, invalid
	}
	var err error
	c.address, err = netip.ParsePrefix(fields["address"])
	if err != nil || !c.address.Addr().Is4() || c.address.Bits() != 32 {
		return c, invalid
	}
	c.endpoint, err = netip.ParseAddrPort(fields["endpoint"])
	if err != nil || !c.endpoint.Addr().Is4() || c.endpoint.Port() == 0 || c.endpoint.Addr().IsLoopback() != relay || c.endpoint.Addr().IsUnspecified() {
		return c, invalid
	}
	for _, d := range strings.Split(fields["dns"], ",") {
		a, err := netip.ParseAddr(strings.TrimSpace(d))
		if err != nil || !a.Is4() {
			return c, invalid
		}
		c.dns = append(c.dns, a)
	}
	if s := fields["mtu"]; s != "" {
		c.mtu, err = strconv.Atoi(s)
		if err != nil || c.mtu < 576 || c.mtu > 1500 {
			return c, invalid
		}
	}
	var b strings.Builder
	for _, k := range strings.Fields("private_key jc jmin jmax s1 s2 s3 s4 h1 h2 h3 h4 i1 i2 i3 i4 i5 header_protection_key content_padding_addition random_trailers disable_cookies public_key preshared_key") {
		v := fields[strings.ReplaceAll(k, "_", "")]
		if v == "" && k != "private_key" && k != "public_key" {
			continue
		}
		switch k {
		case "private_key", "public_key", "preshared_key", "header_protection_key":
			data, err := base64.StdEncoding.DecodeString(v)
			if err != nil || len(data) != 32 || bytes.Equal(data, make([]byte, 32)) {
				return c, invalid
			}
			v = hex.EncodeToString(data)
		case "random_trailers", "disable_cookies":
			switch strings.ToLower(v) {
			case "1", "on", "true", "yes":
				v = "true"
			case "0", "off", "false", "no":
				v = "false"
			default:
				return c, invalid
			}
		}
		fmt.Fprintf(&b, "%s=%s\n", k, v)
	}
	if !strings.Contains(","+strings.ReplaceAll(fields["allowedips"], " ", "")+",", ",0.0.0.0/0,") {
		return c, invalid
	}
	interval := 25
	if v := fields["persistentkeepalive"]; v != "" {
		interval, err = strconv.Atoi(v)
		if err != nil || interval < 1 || interval > 65535 {
			return c, invalid
		}
	}
	fmt.Fprintf(&b, "endpoint=%s\nallowed_ip=0.0.0.0/0\nallowed_ip=::/0\npersistent_keepalive_interval=%d\n", c.endpoint, interval)
	c.ipc = b.String()
	return c, nil
}
