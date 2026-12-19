package tcp

import (
	"context"
	"encoding/json"
	"errors"
	"fmt"
	"industrial-telemetry-gateway/gateway/internal/core/bus"
	"industrial-telemetry-gateway/gateway/internal/model"
	"io"
	"log"
	"net"
	"sync"
	"time"
)

type Server struct {
	addr      string
	bus       *bus.Bus
	onCommand func(model.Envelope)
	wg        sync.WaitGroup
}

func NewServer(addr string, eventBus *bus.Bus, onCommand func(model.Envelope)) *Server {
	return &Server{
		addr:      addr,
		bus:       eventBus,
		onCommand: onCommand,
	}
}

func (s *Server) Start(ctx context.Context) error {
	ls, err := net.Listen("tcp", s.addr)
	if err != nil {
		return fmt.Errorf("listen: %w", err)
	}
	go func() {
		<-ctx.Done()
		_ = ls.Close()
	}()
	for {
		conn, err := ls.Accept()
		if err != nil {
			if errors.Is(err, net.ErrClosed) || ctx.Err() != nil {
				break
			}
			log.Printf("tcp accept error: %v", err)
			continue
		}
		s.wg.Add(1)
		go func(c net.Conn) {
			defer s.wg.Done()
			// 请求处理
			s.handleConn(ctx, c)
		}(conn)
	}
	s.wg.Wait()
	return nil
}

func (s *Server) handleConn(ctx context.Context, conn net.Conn) {
	cancelCtx, cancel := context.WithCancel(ctx)
	defer cancel()
	var closeOnce sync.Once
	closeConn := func() {
		closeOnce.Do(func() { _ = conn.Close() })
	}
	defer closeConn()

	var writeWg sync.WaitGroup
	writeWg.Add(1)
	// 写协程
	go func() {
		defer writeWg.Done()
		defer cancel()
		defer closeConn()
		ch, unsub := s.bus.Subscribe(256)
		defer unsub()
		for {
			select {
			case <-cancelCtx.Done():
				return
			case env, ok := <-ch:
				if !ok {
					return
				}
				err := conn.SetWriteDeadline(time.Now().Add(5 * time.Second))
				if err != nil {
					log.Printf("set deadline error: %v", err)
					return
				}
				data, err := json.Marshal(env)
				if err != nil {
					log.Printf("json marshal error: %v", err)
					continue
				}
				err = WriteFrame(conn, data)
				if err != nil {
					log.Printf("write envelope: %v", err)
					return
				}
			}
		}
	}()
	// 读协程
	for {
		var env model.Envelope
		raw, err := ReadFrame(conn)
		if err != nil {
			if errors.Is(err, io.EOF) || errors.Is(err, net.ErrClosed) {
				log.Printf("tcp client %s disconnected", conn.RemoteAddr())
			} else {
				log.Printf("tcp read error (%s): %v", conn.RemoteAddr(), err)
			}
			break
		}
		err = json.Unmarshal(raw, &env)
		if err != nil {
			log.Printf("unmarshal error: %v", err)
			continue
		}
		if s.onCommand != nil {
			s.onCommand(env)
		}
	}
	cancel()
	closeConn()
	writeWg.Wait()
}
