package main

import (
	"bytes"
	"crypto/ecdh"
	"crypto/rand"
	"encoding/base64"
	"fmt"
	"net/netip"
	"strings"
	"testing"
	"time"

	"github.com/amnezia-vpn/amneziawg-go/v3/conn/bindtest"
	"github.com/amnezia-vpn/amneziawg-go/v3/device"
	"github.com/amnezia-vpn/amneziawg-go/v3/tun/tuntest"
)

func sample(key, peer []byte, ip string, endpoint string, extra string) string {
	return fmt.Sprintf("[Interface]\nPrivateKey = %s\nAddress = %s/32\nDNS = 192.0.2.1\n%s\n[Peer]\nPublicKey = %s\nAllowedIPs = 0.0.0.0/0, ::/0\nEndpoint = %s\nPersistentKeepalive = 25", base64.StdEncoding.EncodeToString(key), ip, extra, base64.StdEncoding.EncodeToString(peer), endpoint)
}

func TestProfiles(t *testing.T) {
	raw := sample(bytes.Repeat([]byte{1}, 32), bytes.Repeat([]byte{2}, 32), "192.0.2.2", "192.0.2.3:1234", "Jc = 3")
	if !(profile{Config: raw}).valid() {
		t.Fatal("direct")
	}
	if !(profile{Peer: "192.0.2.2:1234", Password: "example", DeviceID: "test"}).valid() {
		t.Fatal("relay")
	}
	for _, bad := range []string{"", raw + "\n[Peer]", raw + "\nHeaderProtectionKey = invalid", raw + "\nRandomTrailers = invalid", strings.Replace(raw, "/32", "/8", 1), strings.Replace(raw, "192.0.2.3", "127.0.0.1", 1), strings.Replace(raw, "PublicKey", "Bad", 1)} {
		if (profile{Config: bad}).valid() {
			t.Fatal("accepted invalid profile")
		}
	}
	if handshake("last_handshake_time_sec=0\n") != 0 {
		t.Fatal("early success")
	}
}

func TestRelayFailure(t *testing.T) {
	for message, want := range map[string]string{
		"FATAL_AUTH: пароль привязан к другому устройству": "device",
		"FATAL_AUTH: denied": "access",
		"request timeout":    "",
	} {
		if relayFailure(message) != want {
			t.Errorf("unexpected classification for %q", message)
		}
	}
}

func TestTraffic(t *testing.T) {
	for _, relay := range []bool{false, true} {
		t.Run(fmt.Sprintf("relay=%t", relay), func(t *testing.T) {
			var keys [2]*ecdh.PrivateKey
			var tunnels [2]*tuntest.ChannelTUN
			var devices [2]*device.Device
			binds := bindtest.NewChannelBinds()
			var ports [2]string
			extra := "Jc = 3\nJmin = 15\nJmax = 80\nS1 = 30\nS2 = 40\nS3 = 16\nS4 = 16\nH1 = 309\nH2 = 466\nH3 = 567\nH4 = 655\nHeaderProtectionKey = " + base64.StdEncoding.EncodeToString(bytes.Repeat([]byte{7}, 32)) + "\nRandomTrailers = on\nDisableCookies = off"
			if relay {
				extra = ""
			}
			for i := range keys {
				key, err := ecdh.X25519().GenerateKey(rand.Reader)
				if err != nil {
					t.Fatal(err)
				}
				keys[i] = key
				tunnels[i] = tuntest.NewChannelTUN()
				devices[i] = device.NewDevice(tunnels[i].TUN(), binds[i], device.NewLogger(device.LogLevelSilent, ""))
				t.Cleanup(devices[i].Close)
				if err := devices[i].Up(); err != nil {
					t.Fatal(err)
				}
				status, _ := devices[i].IpcGet()
				for line := range strings.SplitSeq(status, "\n") {
					if strings.HasPrefix(line, "listen_port=") {
						ports[i] = strings.TrimPrefix(line, "listen_port=")
					}
				}
			}
			for i := range keys {
				host := "192.0.2.1:"
				if relay {
					host = "127.0.0.1:"
				}
				s, err := parse(sample(keys[i].Bytes(), keys[1-i].PublicKey().Bytes(), fmt.Sprintf("192.0.2.%d", i+2), host+ports[1-i], extra), relay)
				if err != nil {
					t.Fatal(err)
				}
				if err := devices[i].IpcSet(s.ipc); err != nil {
					t.Fatal(err)
				}
			}
			msg := tuntest.Ping(netip.MustParseAddr("192.0.2.2"), netip.MustParseAddr("192.0.2.3"))
			tunnels[1].Outbound <- msg
			select {
			case got := <-tunnels[0].Inbound:
				if !bytes.Equal(got, msg) {
					t.Fatal("payload changed")
				}
			case <-time.After(7 * time.Second):
				t.Fatal("no packet")
			}
			status, _ := devices[0].IpcGet()
			if handshake(status) == 0 {
				t.Fatal("handshake absent")
			}
		})
	}
}
