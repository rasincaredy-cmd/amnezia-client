package main

import (
	"net"
	"os"
	"path/filepath"
	"strings"
	"time"

	"github.com/Microsoft/go-winio"
	"golang.org/x/sys/windows"
	"golang.org/x/sys/windows/svc"
)

const pipeName = `\\.\pipe\MoschataVPN.v1`

type tunnelService struct {
	client string
}

func runService() {
	if windows.SetDefaultDllDirectories(windows.LOAD_LIBRARY_SEARCH_APPLICATION_DIR|windows.LOAD_LIBRARY_SEARCH_SYSTEM32) != nil {
		os.Exit(1)
	}
	exe, err := os.Executable()
	if err != nil {
		os.Exit(1)
	}
	if err := svc.Run("MoschataVPN", tunnelService{filepath.Join(filepath.Dir(exe), "MoschataVPN.exe")}); err != nil {
		os.Exit(1)
	}
}

func listenLocal(name string) (net.Listener, error) {
	return winio.ListenPipe(name, &winio.PipeConfig{
		SecurityDescriptor: "D:P(A;;GA;;;SY)(A;;GA;;;BA)(A;;GRGW;;;IU)",
		InputBufferSize:    65536, OutputBufferSize: 65536,
	})
}

func allowedClient(conn net.Conn, expected string) bool {
	f, ok := conn.(interface{ Fd() uintptr })
	if !ok {
		return false
	}
	var pid uint32
	if windows.GetNamedPipeClientProcessId(windows.Handle(f.Fd()), &pid) != nil || pid == 0 {
		return false
	}
	proc, err := windows.OpenProcess(windows.PROCESS_QUERY_LIMITED_INFORMATION, false, pid)
	if err != nil {
		return false
	}
	defer windows.CloseHandle(proc)
	buf := make([]uint16, 32768)
	size := uint32(len(buf))
	if windows.QueryFullProcessImageName(proc, 0, &buf[0], &size) != nil {
		return false
	}
	return strings.EqualFold(windows.UTF16ToString(buf[:size]), expected)
}

func (s tunnelService) Execute(args []string, requests <-chan svc.ChangeRequest, changes chan<- svc.Status) (bool, uint32) {
	changes <- svc.Status{State: svc.StartPending}
	listener, err := listenLocal(pipeName)
	if err != nil {
		return true, 1
	}
	defer listener.Close()
	incoming := make(chan net.Conn)
	exit := make(chan struct{})
	defer close(exit)
	go func() {
		defer close(incoming)
		for {
			conn, err := listener.Accept()
			if err != nil {
				return
			}
			select {
			case incoming <- conn:
			case <-exit:
				conn.Close()
				return
			}
		}
	}()
	status := svc.Status{State: svc.Running, Accepts: svc.AcceptStop | svc.AcceptShutdown}
	changes <- status
	var current net.Conn
	var done chan struct{}
	for {
		select {
		case cmd, ok := <-requests:
			if !ok || cmd.Cmd == svc.Stop || cmd.Cmd == svc.Shutdown {
				changes <- svc.Status{State: svc.StopPending, WaitHint: 12000}
				if current != nil {
					current.Close()
					select {
					case <-done:
					case <-time.After(10 * time.Second):
					}
				}
				return false, 0
			}
			if cmd.Cmd == svc.Interrogate {
				changes <- status
			}
		case conn, ok := <-incoming:
			if !ok {
				if current != nil {
					current.Close()
					<-done
				}
				return true, 2
			}
			if current != nil || !allowedClient(conn, s.client) {
				conn.Close()
				continue
			}
			current = conn
			done = make(chan struct{})
			go func() {
				defer close(done)
				defer conn.Close()
				serve(conn, (*attempt).connect)
			}()
		case <-done:
			done = nil
			current = nil
		}
	}
}
