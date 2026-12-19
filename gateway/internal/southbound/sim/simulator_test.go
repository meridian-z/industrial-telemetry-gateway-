package sim

import (
	"context"
	"industrial-telemetry-gateway/gateway/internal/core/bus"
	"industrial-telemetry-gateway/gateway/internal/model"
	"io"
	"log"
	"sync"
	"testing"
	"time"
)

func silenceLog(t *testing.T) {
	t.Helper()
	prev := log.Writer()
	log.SetOutput(io.Discard)
	t.Cleanup(func() { log.SetOutput(prev) })
}

func readEnvelope(t *testing.T, ch <-chan model.Envelope, timeout time.Duration) model.Envelope {
	t.Helper()
	select {
	case env, ok := <-ch:
		if !ok {
			t.Fatal("event channel closed unexpectedly")
		}
		return env
	case <-time.After(timeout):
		t.Fatalf("timed out after %v waiting for envelope", timeout)
		return model.Envelope{}
	}
}

func TestSimulator_RunEmitsAllTelemetryTypes(t *testing.T) {
	silenceLog(t)

	eventBus := bus.NewBus()
	ch, unsub := eventBus.Subscribe(512)
	defer unsub()

	s := NewSimulator(eventBus)
	ctx, cancel := context.WithCancel(context.Background())

	done := make(chan struct{})
	go func() {
		defer close(done)
		s.Run(ctx)
	}()

	// 运行 600ms，足以覆盖启动快照以及 40ms/100ms/200ms/250ms 全部定时任务
	time.Sleep(600 * time.Millisecond)
	cancel()

	select {
	case <-done:
	case <-time.After(time.Second):
		t.Fatal("Simulator.Run did not exit after ctx cancel")
	}

	var (
		gotTypes   = make(map[string]int)
		hbNodes    = make(map[uint8]model.NodeHeartbeatPayload)
		gotRS485   bool
		gotCAN     bool
		lastSeq    uint32
		totalCount int
	)

drain:
	for {
		select {
		case env := <-ch:
			totalCount++
			if env.Seq <= lastSeq {
				t.Fatalf("seq not strictly increasing: got %d after %d", env.Seq, lastSeq)
			}
			lastSeq = env.Seq
			if env.GatewayRxMS == 0 || env.TimestampMS == 0 {
				t.Fatalf("missing timestamps on %s: ts=%d rx=%d", env.MsgType, env.TimestampMS, env.GatewayRxMS)
			}
			gotTypes[env.MsgType]++

			switch env.MsgType {
			case model.MsgNodeHeartbeat:
				var hb model.NodeHeartbeatPayload
				if err := env.DecodePayload(&hb); err != nil {
					t.Fatalf("decode heartbeat: %v", err)
				}
				hbNodes[env.NodeID] = hb

			case model.MsgImuAttitude:
				var imu model.ImuAttitudePayload
				if err := env.DecodePayload(&imu); err != nil {
					t.Fatalf("decode imu: %v", err)
				}
				if !imu.Calibrated || imu.SampleRateHz != 25 {
					t.Fatalf("unexpected imu metadata: calibrated=%v rate=%d", imu.Calibrated, imu.SampleRateHz)
				}

			case model.MsgUltrasonicAlert:
				var u model.UltrasonicAlertPayload
				if err := env.DecodePayload(&u); err != nil {
					t.Fatalf("decode ultrasonic: %v", err)
				}
				if !u.Valid || u.DistanceCm < 8.0 || u.DistanceCm > 180.0 {
					t.Fatalf("unexpected ultrasonic reading: valid=%v dist=%v", u.Valid, u.DistanceCm)
				}

			case model.MsgIndustrialBusFrame:
				var f model.IndustrialBusFramePayload
				if err := env.DecodePayload(&f); err != nil {
					t.Fatalf("decode bus frame: %v", err)
				}
				if f.PayloadHex == "" {
					t.Fatal("bus frame PayloadHex is empty")
				}
				if f.BusType == model.BusTypeRS485ModbusRTU {
					gotRS485 = true
				}
				if f.BusType == model.BusTypeCANStd20A || f.BusType == model.BusTypeCANExt20B {
					gotCAN = true
				}
			}
		default:
			break drain
		}
	}

	if totalCount == 0 {
		t.Fatal("received 0 envelopes from simulator")
	}

	for _, required := range []string{
		model.MsgNodeHeartbeat,
		model.MsgImuAttitude,
		model.MsgUltrasonicAlert,
		model.MsgIndustrialBusFrame,
		model.MsgAudioStatus,
	} {
		if gotTypes[required] == 0 {
			t.Errorf("expected at least 1 %s envelope, got 0", required)
		}
	}

	// 验证 3 个硬件节点心跳齐全，且节点 0x03（STM32 有线串口）RSSI 固定为 -127
	for _, nodeID := range []uint8{0x01, 0x02, 0x03} {
		hb, ok := hbNodes[nodeID]
		if !ok {
			t.Fatalf("missing heartbeat for node 0x%02X", nodeID)
		}
		if hb.Status != model.NodeStatusOnline {
			t.Errorf("node 0x%02X status = %v, want ONLINE", nodeID, hb.Status)
		}
	}
	if hbNodes[0x03].RssiDbm != -127 {
		t.Errorf("node 0x03 RSSI = %d, want -127", hbNodes[0x03].RssiDbm)
	}
	if !gotRS485 || !gotCAN {
		t.Errorf("expected both RS-485 and CAN frames, got rs485=%v can=%v", gotRS485, gotCAN)
	}
}

func TestSimulator_HandleAudioCommandLifecycle(t *testing.T) {
	silenceLog(t)

	eventBus := bus.NewBus()
	ch, unsub := eventBus.Subscribe(64)
	defer unsub()

	s := NewSimulator(eventBus)

	sendAudioCmd := func(seq uint32, cmd model.AudioCtrlCmdPayload) (model.AudioStatusPayload, model.CmdAckPayload) {
		t.Helper()
		env, err := model.NewEnvelope(model.MsgAudioCtrlCmd, 0x02, model.NodeTypeSensorAudio, seq, uint64(time.Now().UnixMilli()), cmd)
		if err != nil {
			t.Fatalf("NewEnvelope audio cmd: %v", err)
		}
		s.HandleCommand(env)

		// handleAudioCmd 先推送一条 AUDIO_STATUS，再推送一条 CMD_ACK
		statusEnv := readEnvelope(t, ch, time.Second)
		if statusEnv.MsgType != model.MsgAudioStatus {
			t.Fatalf("first response = %s, want %s", statusEnv.MsgType, model.MsgAudioStatus)
		}
		var status model.AudioStatusPayload
		if err := statusEnv.DecodePayload(&status); err != nil {
			t.Fatalf("decode AUDIO_STATUS: %v", err)
		}

		ackEnv := readEnvelope(t, ch, time.Second)
		if ackEnv.MsgType != model.MsgCmdAck {
			t.Fatalf("second response = %s, want %s", ackEnv.MsgType, model.MsgCmdAck)
		}
		var ack model.CmdAckPayload
		if err := ackEnv.DecodePayload(&ack); err != nil {
			t.Fatalf("decode CMD_ACK: %v", err)
		}
		return status, ack
	}

	// 1. 触发定时告警音（85% 音量，持续 80ms）
	st, ack := sendAudioCmd(1001, model.AudioCtrlCmdPayload{
		Action:     model.AudioActionPlayAlarmTone,
		VolumePct:  85,
		DurationMs: 80,
	})
	if ack.ResultCode != model.AckResultOK || ack.AckSeq != 1001 || ack.AckMsgType != model.MsgAudioCtrlCmd {
		t.Fatalf("unexpected ack: %+v", ack)
	}
	if st.SpeakerState != model.SpeakerStatePlayingTone || st.VolumePct != 85 {
		t.Fatalf("unexpected audio status after PLAY_ALARM_TONE: %+v", st)
	}

	// 2. 等待定时到期，验证自动回落为 IDLE
	time.Sleep(110 * time.Millisecond)
	s.emitAudioStatus()
	expiredEnv := readEnvelope(t, ch, time.Second)
	var expiredStatus model.AudioStatusPayload
	if err := expiredEnv.DecodePayload(&expiredStatus); err != nil {
		t.Fatalf("decode expired status: %v", err)
	}
	if expiredStatus.SpeakerState != model.SpeakerStateIdle {
		t.Fatalf("speaker state after duration expiry = %v, want IDLE", expiredStatus.SpeakerState)
	}

	// 3. 播放预置语音，且 VolumePct = VolumeKeepCurrent (255) 保持 85% 音量不变
	st, ack = sendAudioCmd(1002, model.AudioCtrlCmdPayload{
		Action:    model.AudioActionPlayPresetClip,
		ClipID:    3,
		VolumePct: model.VolumeKeepCurrent,
	})
	if ack.ResultCode != model.AckResultOK || st.SpeakerState != model.SpeakerStatePlayingClip || st.ActiveClipID != 3 || st.VolumePct != 85 {
		t.Fatalf("unexpected state after PLAY_PRESET_CLIP: status=%+v ack=%+v", st, ack)
	}

	// 4. 静音 -> 调音量自动解除静音 -> STOP
	st, _ = sendAudioCmd(1003, model.AudioCtrlCmdPayload{
		Action:    model.AudioActionMute,
		VolumePct: model.VolumeKeepCurrent,
	})
	if st.SpeakerState != model.SpeakerStateMuted {
		t.Fatalf("after MUTE got %v, want MUTED", st.SpeakerState)
	}

	st, _ = sendAudioCmd(1004, model.AudioCtrlCmdPayload{
		Action:    model.AudioActionSetVolume,
		VolumePct: 60,
	})
	if st.SpeakerState != model.SpeakerStateIdle || st.VolumePct != 60 {
		t.Fatalf("after SET_VOLUME(60) from MUTED got status=%+v, want IDLE & vol=60", st)
	}

	st, _ = sendAudioCmd(1005, model.AudioCtrlCmdPayload{
		Action:    model.AudioActionStop,
		VolumePct: model.VolumeKeepCurrent,
	})
	if st.SpeakerState != model.SpeakerStateIdle || st.ActiveClipID != 0 {
		t.Fatalf("after STOP got status=%+v", st)
	}
}

func TestSimulator_HandleBusTxCmd(t *testing.T) {
	silenceLog(t)

	eventBus := bus.NewBus()
	ch, unsub := eventBus.Subscribe(16)
	defer unsub()

	s := NewSimulator(eventBus)
	req, err := model.NewEnvelope(model.MsgIndustrialBusTxCmd, 0x03, model.NodeTypeBus, 2001, uint64(time.Now().UnixMilli()), model.IndustrialBusFramePayload{
		BusType:       model.BusTypeRS485ModbusRTU,
		BusChannel:    0,
		AddrOrCanID:   1,
		FuncCodeOrDLC: 0x06,
		PayloadLen:    4,
		PayloadHex:    " 0001abef ",
	})
	if err != nil {
		t.Fatalf("NewEnvelope bus tx cmd: %v", err)
	}

	s.HandleCommand(req)

	// 先回显一条 TX 方向的 INDUSTRIAL_BUS_FRAME
	echoEnv := readEnvelope(t, ch, time.Second)
	if echoEnv.MsgType != model.MsgIndustrialBusFrame || echoEnv.NodeID != 0x03 {
		t.Fatalf("unexpected echo envelope: type=%s node=%d", echoEnv.MsgType, echoEnv.NodeID)
	}
	var echoed model.IndustrialBusFramePayload
	if err := echoEnv.DecodePayload(&echoed); err != nil {
		t.Fatalf("decode echoed bus frame: %v", err)
	}
	if echoed.Direction != model.DirectionTX || echoed.PayloadHex != "0001ABEF" {
		t.Fatalf("unexpected echoed bus payload: dir=%v hex=%q", echoed.Direction, echoed.PayloadHex)
	}

	// 再返回 CMD_ACK (OK)
	ackEnv := readEnvelope(t, ch, time.Second)
	var ack model.CmdAckPayload
	if err := ackEnv.DecodePayload(&ack); err != nil {
		t.Fatalf("decode bus ack: %v", err)
	}
	if ack.ResultCode != model.AckResultOK || ack.AckSeq != 2001 || ack.AckMsgType != model.MsgIndustrialBusTxCmd {
		t.Fatalf("unexpected bus ack: %+v", ack)
	}
}

func TestSimulator_HandleInvalidCommands(t *testing.T) {
	silenceLog(t)

	eventBus := bus.NewBus()
	ch, unsub := eventBus.Subscribe(16)
	defer unsub()

	s := NewSimulator(eventBus)

	cases := []struct {
		name string
		env  model.Envelope
	}{
		{
			name: "unsupported_msg_type",
			env: model.Envelope{
				Version: 1,
				MsgType: model.MsgCameraCtrlCmd,
				NodeID:  0x01,
				Seq:     3001,
			},
		},
		{
			name: "malformed_audio_json",
			env: model.Envelope{
				Version: 1,
				MsgType: model.MsgAudioCtrlCmd,
				NodeID:  0x02,
				Seq:     3002,
				Payload: []byte(`{bad-json`),
			},
		},
		{
			name: "invalid_volume_over_100",
			env: func() model.Envelope {
				e, _ := model.NewEnvelope(model.MsgAudioCtrlCmd, 0x02, model.NodeTypeSensorAudio, 3003, 0, model.AudioCtrlCmdPayload{
					Action:    model.AudioActionSetVolume,
					VolumePct: 150,
				})
				return e
			}(),
		},
	}

	for _, tc := range cases {
		t.Run(tc.name, func(t *testing.T) {
			s.HandleCommand(tc.env)
			ackEnv := readEnvelope(t, ch, time.Second)
			if ackEnv.MsgType != model.MsgCmdAck {
				t.Fatalf("got msg_type=%s, want %s", ackEnv.MsgType, model.MsgCmdAck)
			}
			var ack model.CmdAckPayload
			if err := ackEnv.DecodePayload(&ack); err != nil {
				t.Fatalf("decode ack: %v", err)
			}
			if ack.ResultCode != model.AckResultInvalidParam || ack.AckSeq != tc.env.Seq {
				t.Fatalf("got ack=%+v, want ResultCode=INVALID_PARAM AckSeq=%d", ack, tc.env.Seq)
			}
		})
	}
}

func TestSimulator_ConcurrentRunAndCommands(t *testing.T) {
	silenceLog(t)

	eventBus := bus.NewBus()
	_, unsub := eventBus.Subscribe(128)
	defer unsub()

	s := NewSimulator(eventBus)
	ctx, cancel := context.WithCancel(context.Background())

	var runWg sync.WaitGroup
	runWg.Add(1)
	go func() {
		defer runWg.Done()
		s.Run(ctx)
	}()

	var cmdWg sync.WaitGroup
	for g := 0; g < 4; g++ {
		cmdWg.Add(1)
		go func(gid int) {
			defer cmdWg.Done()
			for i := 0; i < 30; i++ {
				action := model.AudioActionPlayAlarmTone
				if i%3 == 1 {
					action = model.AudioActionSetVolume
				} else if i%3 == 2 {
					action = model.AudioActionStop
				}
				env, _ := model.NewEnvelope(model.MsgAudioCtrlCmd, 0x02, model.NodeTypeSensorAudio, uint32(gid*100+i), 0, model.AudioCtrlCmdPayload{
					Action:     action,
					VolumePct:  uint8((i * 13) % 101),
					DurationMs: 20,
				})
				s.HandleCommand(env)
			}
		}(g)
	}

	cmdWg.Wait()
	cancel()
	runWg.Wait()
}
