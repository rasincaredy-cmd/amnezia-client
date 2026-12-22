package main

import (
	"bufio"
	"fmt"
	"github.com/Microsoft/go-winio"
	"net"
	"os"
	"testing"
	"time"
)

func TestServicePipe(t *testing.T) {
	name := fmt.Sprintf("%s.test.%d", pipeName, os.Getpid())
	listener, err := listenLocal(name)
	if err != nil {
		t.Fatal(err)
	}
	defer listener.Close()
	accepted := make(chan net.Conn, 1)
	go func() { c, _ := listener.Accept(); accepted <- c }()
	timeout := 3 * time.Second
	client, err := winio.DialPipe(name, &timeout)
	if err != nil {
		t.Fatal(err)
	}
	defer client.Close()
	client.SetDeadline(time.Now().Add(timeout))
	server := <-accepted
	if server == nil {
		t.Fatal("no connection")
	}
	defer server.Close()
	exe, err := os.Executable()
	if err != nil || !allowedClient(server, exe) || allowedClient(server, exe+".fake") {
		t.Fatal("client identity")
	}
	go serve(server, (*attempt).connect)
	fmt.Fprintln(client, "{}")
	if line, err := bufio.NewReader(client).ReadString('\n'); err != nil || line != "ended profile\n" {
		t.Fatalf("invalid response %q: %v", line, err)
	}
}
