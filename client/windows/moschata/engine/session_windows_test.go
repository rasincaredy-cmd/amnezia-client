package main

import (
	"bufio"
	"context"
	"fmt"
	"io"
	"net"
	"testing"
	"time"
)

func TestSessionReuse(t *testing.T) {
	client, worker := net.Pipe()
	defer client.Close()
	client.SetDeadline(time.Now().Add(4 * time.Second))
	closed := make(chan struct{})
	sessions := 0
	go func() {
		defer close(closed)
		defer worker.Close()
		serve(worker, func(a *attempt, ctx context.Context, out io.Writer) error {
			fmt.Fprintln(out, "connected")
			<-ctx.Done()
			sessions++
			return nil
		})
	}()
	rd := bufio.NewReader(client)
	request := func(msg, expected string) {
		t.Helper()
		if _, err := fmt.Fprintln(client, msg); err != nil {
			t.Fatal(err)
		}
		if got, err := rd.ReadString('\n'); err != nil || got != expected+"\n" {
			t.Fatalf("received %q, %v", got, err)
		}
	}
	const config = `{"peer":"192.0.2.2:1234","password":"example","deviceid":"test"}`
	request(config, "connected")
	request("stop", "ended stopped")
	request("{}", "ended profile")
	request(config, "connected")
	client.Close()
	select {
	case <-closed:
		if sessions != 2 {
			t.Fatal("missing cleanup")
		}
	case <-time.After(2 * time.Second):
		t.Fatal("worker survived closed channel")
	}
}
