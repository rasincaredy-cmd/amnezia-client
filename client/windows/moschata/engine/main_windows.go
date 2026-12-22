package main

import (
	"bufio"
	"context"
	"encoding/json"
	"errors"
	"fmt"
	"io"
	"log"
	"net/netip"
	"os"
	"time"
)

func main() {
	log.SetOutput(io.Discard)
	if len(os.Args) != 2 {
		return
	}
	if os.Args[1] == "--check" {
		var profiles []profile
		if json.NewDecoder(io.LimitReader(os.Stdin, 2<<20)).Decode(&profiles) != nil || len(profiles) == 0 {
			os.Exit(1)
		}
		for _, p := range profiles {
			if !p.valid() {
				os.Exit(1)
			}
		}
		return
	}
	if os.Args[1] == "--service" {
		runService()
	}
}

func serve(pipe io.ReadWriter, connect func(*attempt, context.Context, io.Writer) error) {
	scanner := bufio.NewScanner(pipe)
	scanner.Buffer(nil, 2<<20)
	var cancel context.CancelFunc
	var done chan struct{}
	stop := func() {
		if cancel != nil {
			cancel()
			<-done
			cancel = nil
		}
	}
	defer stop()
	for scanner.Scan() {
		stop()
		if string(scanner.Bytes()) == "stop" {
			continue
		}
		var p profile
		if json.Unmarshal(scanner.Bytes(), &p) != nil || !p.valid() {
			fmt.Fprintln(pipe, "ended profile")
			continue
		}
		ctx, finish := context.WithCancel(context.Background())
		cancel = finish
		done = make(chan struct{})
		go func() {
			defer close(done)
			err := supervise(ctx, p, pipe, connect, retryDelay)
			if err != nil && ctx.Err() == nil {
				fmt.Fprintln(pipe, "ended", err)
			} else {
				fmt.Fprintln(pipe, "ended stopped")
			}
		}()
	}
}

type attempt struct {
	profile   profile
	connected bool
}

func retryDelay(n int) time.Duration { return time.Second << min(n, 4) }

func supervise(ctx context.Context, p profile, pipe io.Writer, connect func(*attempt, context.Context, io.Writer) error, delay func(int) time.Duration) error {
	established := false
	tries := 0
	for {
		if ctx.Err() != nil {
			return nil
		}
		if p.Expires > 0 && time.Now().Unix() >= p.Expires {
			return errors.New("expired")
		}
		a := attempt{profile: p}
		err := connect(&a, ctx, pipe)
		if err == nil || ctx.Err() != nil {
			return nil
		}
		if a.connected {
			established = true
			tries = 0
		}
		if !established || !p.Reconnect || tries >= 5 {
			return err
		}
		switch err.Error() {
		case "network", "timeout", "relay", "relay_timeout", "teams", "routes", "dns", "adapter":
		default:
			return err
		}
		fmt.Fprintln(pipe, "retry", tries+1)
		select {
		case <-ctx.Done():
			return nil
		case <-time.After(delay(tries)):
		}
		tries++
	}
}

func (a *attempt) connect(ctx context.Context, pipe io.Writer) error {
	p := a.profile
	if p.Config != "" {
		cfg, err := parse(p.Config, false)
		if err != nil {
			return err
		}
		return a.run(ctx, cfg, []netip.Addr{cfg.endpoint.Addr()}, pipe)
	}
	return connectTeams(ctx, p, pipe, a.run)
}
