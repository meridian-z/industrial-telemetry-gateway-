package main

import (
	"context"
	"flag"
	"industrial-telemetry-gateway/gateway/internal/core/bus"
	"industrial-telemetry-gateway/gateway/internal/northbound/tcp"
	"industrial-telemetry-gateway/gateway/internal/southbound"
	"industrial-telemetry-gateway/gateway/internal/southbound/sim"
	"log"
	"os"
	"os/signal"
	"sync"
	"syscall"
)

func main() {
	addr := flag.String("addr", "127.0.0.1:9000", "northbound TCP listen address")
	flag.Parse()
	ctx, stop := signal.NotifyContext(context.Background(), os.Interrupt, syscall.SIGTERM)
	defer stop()
	var wg sync.WaitGroup
	eventBus := bus.NewBus()
	var adapter southbound.Adapter
	adapter = sim.NewSimulator(eventBus)
	wg.Go(func() {
		adapter.Run(ctx)
	})
	server := tcp.NewServer(*addr, eventBus, adapter.HandleCommand)
	log.Printf("gateway starting on %s (press Ctrl+C to stop)", *addr)
	if err := server.Start(ctx); err != nil {
		log.Printf("gateway tcp server error: %v", err)
		stop()    // 取消 ctx，通知 simulator.Run 退出
		wg.Wait() // 等待后台协程安全退出
		os.Exit(1)
	}

	wg.Wait()
	log.Println("gateway stopped cleanly")
}
