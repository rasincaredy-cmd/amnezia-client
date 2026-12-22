package main

import (
	"context"
	"sync"
	"testing"
)

func TestRelayGroups(t *testing.T) {
	p := profile{Peer: "192.0.2.2:1234", Password: "sample", DeviceID: "test"}
	for _, n := range []int{0, 9, 18, 27, 36, 37, -9, 10, 45} {
		p.Workers = n
		if p.valid() != (n >= 0 && n <= 36 && n%9 == 0) {
			t.Fatal(n)
		}
	}
	p.Workers = 18
	p.Transport = "udp"
	if !p.valid() {
		t.Fatal("UDP")
	}
	p.Transport = "invalid"
	if p.valid() {
		t.Fatal("invalid transport")
	}
	var mu sync.Mutex
	slots := make(map[int]int)
	runRelayGroups(context.Background(), 36, func(group int, ids []int) {
		mu.Lock()
		defer mu.Unlock()
		for _, id := range ids {
			slots[id] = group
		}
	})
	for i := 1; i <= 36; i++ {
		if slots[i] != (i-1)/9+1 {
			t.Fatal(i)
		}
	}
	ctx, cancel := context.WithCancel(context.Background())
	runRelayGroups(ctx, 36, func(group int, ids []int) {
		cancel()
		if group != 1 {
			t.Error(group)
		}
	})
}
