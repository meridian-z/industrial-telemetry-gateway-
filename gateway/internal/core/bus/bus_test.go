package bus

import (
	"industrial-telemetry-gateway/gateway/internal/model"
	"io"
	"log"
	"sync"
	"testing"
	"time"
)

func TestBus_FanOut(t *testing.T) {
	b := NewBus()
	ch1, unsub1 := b.Subscribe(16)
	defer unsub1()
	ch2, unsub2 := b.Subscribe(16)
	defer unsub2()

	want := model.Envelope{
		Version:     1,
		MsgType:     model.MsgImuAttitude,
		NodeID:      2,
		NodeType:    "sensor_audio",
		Seq:         1088,
		TimestampMS: 1765866002050,
	}

	b.Publish(want)

	for idx, ch := range []<-chan model.Envelope{ch1, ch2} {
		select {
		case got := <-ch:
			if got.MsgType != want.MsgType || got.Seq != want.Seq {
				t.Fatalf("subscriber #%d got (MsgType=%q, Seq=%d), want (%q, %d)",
					idx+1, got.MsgType, got.Seq, want.MsgType, want.Seq)
			}
			if got.GatewayRxMS == 0 {
				t.Fatalf("subscriber #%d got GatewayRxMS=0, want auto-populated timestamp", idx+1)
			}
		case <-time.After(time.Second):
			t.Fatalf("subscriber #%d timed out waiting for published envelope", idx+1)
		}
	}
}

func TestBus_SlowConsumerIsolation(t *testing.T) {
	b := NewBus()

	// 订阅者 A：bufSize = 1 且一直不读
	_, unsubA := b.Subscribe(1)
	defer unsubA()

	// 订阅者 B：bufSize = 64
	chB, unsubB := b.Subscribe(64)
	defer unsubB()

	const total = 20
	done := make(chan struct{})
	go func() {
		defer close(done)
		for i := uint32(1); i <= total; i++ {
			b.Publish(model.Envelope{
				Version: 1,
				MsgType: model.MsgUltrasonicAlert,
				NodeID:  2,
				Seq:     i,
			})
		}
	}()

	// 断言 Publish 不会被慢消费者 A 阻塞超时
	select {
	case <-done:
	case <-time.After(500 * time.Millisecond):
		t.Fatal("Publish blocked by slow consumer A")
	}

	// 断言订阅者 B 完整收到 20 条且顺序一致
	for i := uint32(1); i <= total; i++ {
		select {
		case got := <-chB:
			if got.Seq != i {
				t.Fatalf("subscriber B msg #%d got Seq=%d, want %d", i, got.Seq, i)
			}
		case <-time.After(time.Second):
			t.Fatalf("subscriber B timed out at msg #%d", i)
		}
	}

	// 断言慢消费者 A 只收下了第 1 条，其余 19 条被非阻塞丢弃
	if got := b.DroppedCount(); got != total-1 {
		t.Fatalf("DroppedCount() = %d, want %d", got, total-1)
	}
}

func TestBus_ConcurrentStressAndRace(t *testing.T) {
	// 屏蔽高频订阅/取消订阅日志，避免刷屏
	prevOut := log.Writer()
	log.SetOutput(io.Discard)
	t.Cleanup(func() { log.SetOutput(prevOut) })

	b := NewBus()

	const (
		publisherCount  = 5
		subscriberCount = 5
		publishPerG     = 300
		subCyclesPerG   = 40
	)

	var wg sync.WaitGroup

	// 5 个发布者并发高频 Publish
	for p := 0; p < publisherCount; p++ {
		wg.Add(1)
		go func(pid int) {
			defer wg.Done()
			for i := 0; i < publishPerG; i++ {
				b.Publish(model.Envelope{
					Version: 1,
					MsgType: model.MsgIndustrialBusFrame,
					NodeID:  3,
					Seq:     uint32(pid*publishPerG + i),
				})
			}
		}(p)
	}

	// 5 个订阅者反复 Subscribe -> 读几条 -> 连续调用两次 unsub()
	for s := 0; s < subscriberCount; s++ {
		wg.Add(1)
		go func() {
			defer wg.Done()
			for c := 0; c < subCyclesPerG; c++ {
				ch, unsub := b.Subscribe(8)
				for r := 0; r < 3; r++ {
					select {
					case _, ok := <-ch:
						if !ok {
							break
						}
					case <-time.After(2 * time.Millisecond):
					}
				}
				// 连续调用两次 unsub，验证 sync.Once 幂等且无 panic/race
				unsub()
				unsub()
			}
		}()
	}

	wg.Wait()
	_ = b.DroppedCount()
}
