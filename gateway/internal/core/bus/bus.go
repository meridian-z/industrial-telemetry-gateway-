package bus

import (
	"industrial-telemetry-gateway/gateway/internal/model"
	"log"
	"sync"
	"sync/atomic"
	"time"
)

type Bus struct {
	mu      sync.RWMutex
	dropped atomic.Uint64
	subs    map[uint64]chan model.Envelope
	id      uint64
}

func NewBus() *Bus {
	return &Bus{
		subs: make(map[uint64]chan model.Envelope),
	}
}

// Subscribe 订阅者
func (b *Bus) Subscribe(bufSize uint64) (<-chan model.Envelope, func()) {
	if bufSize == 0 {
		bufSize = 256
	}
	one := sync.Once{}
	b.mu.Lock()
	b.id++
	subID := b.id
	channel := make(chan model.Envelope, bufSize)
	b.subs[subID] = channel
	b.mu.Unlock()
	log.Printf("ID: %d 订阅成功\n", subID)
	unsub := func() {
		one.Do(func() {
			b.mu.Lock()
			if c, ok := b.subs[subID]; ok {
				delete(b.subs, subID)
				close(c)
			}
			b.mu.Unlock()
			log.Printf("ID: %d 取消订阅\n", subID)
		})
	}
	return channel, unsub
}

func (b *Bus) Publish(env model.Envelope) {
	if env.GatewayRxMS == 0 {
		env.GatewayRxMS = uint64(time.Now().UnixMilli())
	}
	b.mu.RLock()
	for _, ch := range b.subs {
		select {
		case ch <- env:
		default:
			b.dropped.Add(1)
		}
	}
	b.mu.RUnlock()
}

// DroppedCount 返回因订阅者缓冲满而被丢弃的累计消息数
func (b *Bus) DroppedCount() uint64 {
	return b.dropped.Load()
}
