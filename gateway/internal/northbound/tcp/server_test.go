package tcp

import (
	"context"
	"encoding/json"
	"errors"
	"industrial-telemetry-gateway/gateway/internal/core/bus"
	"industrial-telemetry-gateway/gateway/internal/model"
	"io"
	"log"
	"net"
	"testing"
	"time"
)

// getFreeAddr 申请一个本机临时空闲端口，避免测试端口冲突
func getFreeAddr(t *testing.T) string {
	t.Helper()
	ln, err := net.Listen("tcp", "127.0.0.1:0")
	if err != nil {
		t.Fatalf("failed to allocate free port: %v", err)
	}
	addr := ln.Addr().String()
	_ = ln.Close()
	return addr
}

// startTestServer 启动北向 TCP Server，并返回地址、停止函数与退出结果通道
func startTestServer(t *testing.T, eventBus *bus.Bus, onCmd func(model.Envelope)) (string, context.CancelFunc, <-chan error) {
	t.Helper()
	prevLog := log.Writer()
	log.SetOutput(io.Discard)
	t.Cleanup(func() { log.SetOutput(prevLog) })

	addr := getFreeAddr(t)
	srv := NewServer(addr, eventBus, onCmd)

	ctx, cancel := context.WithCancel(context.Background())
	errCh := make(chan error, 1)
	go func() {
		errCh <- srv.Start(ctx)
	}()

	// 等待服务端真正进入 Listen 状态
	deadline := time.Now().Add(2 * time.Second)
	for time.Now().Before(deadline) {
		c, err := net.DialTimeout("tcp", addr, 50*time.Millisecond)
		if err == nil {
			_ = c.Close()
			return addr, cancel, errCh
		}
		time.Sleep(15 * time.Millisecond)
	}

	cancel()
	t.Fatalf("server at %s did not start listening within timeout", addr)
	return "", nil, nil
}

// dialClient 连接测试服务器，并稍作等待确保服务端写协程已完成 bus.Subscribe
func dialClient(t *testing.T, addr string) net.Conn {
	t.Helper()
	conn, err := net.DialTimeout("tcp", addr, time.Second)
	if err != nil {
		t.Fatalf("dial %s failed: %v", addr, err)
	}
	t.Cleanup(func() { _ = conn.Close() })
	// 给服务端 handleConn 里的写协程留出完成 Subscribe 的调度窗口
	time.Sleep(40 * time.Millisecond)
	return conn
}

func TestServer_MultiFramePush(t *testing.T) {
	eventBus := bus.NewBus()
	addr, cancel, errCh := startTestServer(t, eventBus, nil)
	defer func() {
		cancel()
		select {
		case err := <-errCh:
			if err != nil {
				t.Errorf("Server.Start returned unexpected error: %v", err)
			}
		case <-time.After(time.Second):
			t.Error("Server.Start did not exit after cancel")
		}
	}()

	// 模拟 2 个 Qt 上位机同时连接，验证多帧广播推送
	c1 := dialClient(t, addr)
	c2 := dialClient(t, addr)

	const frameCount = 5
	sent := make([]model.Envelope, 0, frameCount)
	for i := uint32(1); i <= frameCount; i++ {
		env, err := model.NewEnvelope(
			model.MsgImuAttitude,
			2,
			"sensor_audio",
			i,
			1765866002000+uint64(i*20),
			map[string]any{"roll_deg": float64(i) * 1.5, "pitch_deg": -0.5},
		)
		if err != nil {
			t.Fatalf("NewEnvelope #%d failed: %v", i, err)
		}
		sent = append(sent, env)
		eventBus.Publish(env)
	}

	for clientIdx, conn := range []net.Conn{c1, c2} {
		_ = conn.SetReadDeadline(time.Now().Add(2 * time.Second))
		for i := 0; i < frameCount; i++ {
			raw, err := ReadFrame(conn)
			if err != nil {
				t.Fatalf("client #%d ReadFrame #%d failed: %v", clientIdx+1, i+1, err)
			}
			var got model.Envelope
			if err := json.Unmarshal(raw, &got); err != nil {
				t.Fatalf("client #%d Unmarshal #%d failed: %v", clientIdx+1, i+1, err)
			}
			want := sent[i]
			if got.MsgType != want.MsgType || got.NodeID != want.NodeID || got.Seq != want.Seq {
				t.Fatalf("client #%d frame #%d mismatch: got (%s, node=%d, seq=%d), want (%s, node=%d, seq=%d)",
					clientIdx+1, i+1, got.MsgType, got.NodeID, got.Seq, want.MsgType, want.NodeID, want.Seq)
			}
			if got.GatewayRxMS == 0 {
				t.Fatalf("client #%d frame #%d GatewayRxMS = 0, want populated", clientIdx+1, i+1)
			}
		}
	}
}

func TestServer_DownlinkCommand(t *testing.T) {
	eventBus := bus.NewBus()
	cmdCh := make(chan model.Envelope, 4)

	addr, cancel, errCh := startTestServer(t, eventBus, func(env model.Envelope) {
		cmdCh <- env
	})
	defer func() {
		cancel()
		select {
		case err := <-errCh:
			if err != nil {
				t.Errorf("Server.Start returned unexpected error: %v", err)
			}
		case <-time.After(time.Second):
			t.Error("Server.Start did not exit after cancel")
		}
	}()

	conn := dialClient(t, addr)

	// 1. 发送第一条下行控制指令：AUDIO_CTRL_CMD
	audioCmd, err := model.NewEnvelope(
		model.MsgAudioCtrlCmd,
		2,
		"sensor_audio",
		3001,
		1765866002400,
		map[string]any{
			"action":       "PLAY_ALARM_TONE",
			"tone_freq_hz": 1800,
			"duration_ms":  3000,
			"volume_pct":   85,
		},
	)
	if err != nil {
		t.Fatalf("NewEnvelope audioCmd failed: %v", err)
	}
	raw1, _ := json.Marshal(audioCmd)
	if err := WriteFrame(conn, raw1); err != nil {
		t.Fatalf("WriteFrame audioCmd failed: %v", err)
	}

	// 2. 夹带一帧非法 JSON，验证服务端忽略坏包但不踢断连接
	if err := WriteFrame(conn, []byte(`{invalid-json`)); err != nil {
		t.Fatalf("WriteFrame invalid json failed: %v", err)
	}

	// 3. 发送第二条下行控制指令：INDUSTRIAL_BUS_TX_CMD
	busCmd, err := model.NewEnvelope(
		model.MsgIndustrialBusTxCmd,
		3,
		"bus",
		3002,
		1765866002500,
		map[string]any{
			"bus_type":    "RS485_MODBUS_RTU",
			"slave_addr":  1,
			"func_code":   6,
			"payload_hex": "00010064",
		},
	)
	if err != nil {
		t.Fatalf("NewEnvelope busCmd failed: %v", err)
	}
	raw2, _ := json.Marshal(busCmd)
	if err := WriteFrame(conn, raw2); err != nil {
		t.Fatalf("WriteFrame busCmd failed: %v", err)
	}

	// 校验第 1 条回调
	select {
	case got := <-cmdCh:
		if got.MsgType != model.MsgAudioCtrlCmd || got.Seq != 3001 || got.NodeID != 2 {
			t.Fatalf("cmd #1 mismatch: got (%s, node=%d, seq=%d)", got.MsgType, got.NodeID, got.Seq)
		}
		var body struct {
			Action     string `json:"action"`
			ToneFreqHz int    `json:"tone_freq_hz"`
			VolumePct  int    `json:"volume_pct"`
		}
		if err := got.DecodePayload(&body); err != nil {
			t.Fatalf("DecodePayload cmd #1 failed: %v", err)
		}
		if body.Action != "PLAY_ALARM_TONE" || body.ToneFreqHz != 1800 || body.VolumePct != 85 {
			t.Fatalf("cmd #1 payload mismatch: %+v", body)
		}
	case <-time.After(time.Second):
		t.Fatal("timed out waiting for AUDIO_CTRL_CMD callback")
	}

	// 校验第 2 条回调（确认坏 JSON 未中断连接）
	select {
	case got := <-cmdCh:
		if got.MsgType != model.MsgIndustrialBusTxCmd || got.Seq != 3002 || got.NodeID != 3 {
			t.Fatalf("cmd #2 mismatch: got (%s, node=%d, seq=%d)", got.MsgType, got.NodeID, got.Seq)
		}
	case <-time.After(time.Second):
		t.Fatal("timed out waiting for INDUSTRIAL_BUS_TX_CMD callback")
	}
}

func TestServer_DisconnectAndGracefulShutdown(t *testing.T) {
	t.Run("client_disconnect_cleans_up", func(t *testing.T) {
		eventBus := bus.NewBus()
		addr, cancel, errCh := startTestServer(t, eventBus, nil)

		conn := dialClient(t, addr)
		// 客户端主动断开
		if err := conn.Close(); err != nil {
			t.Fatalf("client close failed: %v", err)
		}

		// 等待服务端读/写协程联动退出，再发布消息不应阻塞或触发任何异常
		time.Sleep(50 * time.Millisecond)
		eventBus.Publish(model.Envelope{
			Version: 1,
			MsgType: model.MsgNodeHeartbeat,
			NodeID:  2,
			Seq:     99,
		})

		cancel()
		select {
		case err := <-errCh:
			if err != nil {
				t.Fatalf("Server.Start returned error: %v", err)
			}
		case <-time.After(time.Second):
			t.Fatal("Server.Start hung after client disconnect and cancel")
		}
	})

	t.Run("server_graceful_shutdown_closes_active_conn", func(t *testing.T) {
		eventBus := bus.NewBus()
		addr, cancel, errCh := startTestServer(t, eventBus, nil)

		conn := dialClient(t, addr)

		// 客户端不断开，直接取消服务端 ctx 触发优雅关机
		cancel()

		// 服务端应在短时间内完成连接清理并退出 Start()
		select {
		case err := <-errCh:
			if err != nil {
				t.Fatalf("Server.Start returned error on shutdown: %v", err)
			}
		case <-time.After(time.Second):
			t.Fatal("Server.Start did not finish graceful shutdown in time")
		}

		// 客户端侧读取应立即收到 EOF 或连接关闭错误，不会挂死
		_ = conn.SetReadDeadline(time.Now().Add(time.Second))
		_, err := ReadFrame(conn)
		if err == nil {
			t.Fatal("expected ReadFrame error after server shutdown, got nil")
		}
		if !errors.Is(err, io.EOF) && !errors.Is(err, net.ErrClosed) {
			// Windows 上对端强制关闭有时会返回 WSAECONNRESET，同样表示连接已断开
			var netErr net.Error
			if errors.As(err, &netErr) && netErr.Timeout() {
				t.Fatalf("client ReadFrame timed out instead of seeing closed connection: %v", err)
			}
		}
	})
}
