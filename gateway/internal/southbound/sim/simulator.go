package sim

import (
	"context"
	"encoding/hex"
	"fmt"
	"industrial-telemetry-gateway/gateway/internal/core/bus"
	"industrial-telemetry-gateway/gateway/internal/model"
	"industrial-telemetry-gateway/gateway/internal/southbound"
	"log"
	"math"
	"math/rand/v2"
	"strings"
	"sync"
	"sync/atomic"
	"time"
)

var _ southbound.Adapter = (*Simulator)(nil)

// Simulator 模拟南向三个嵌入式节点（视觉 / 传感音频 / 工业总线），
// 用于在真机接入前打通「南向 -> EventBus -> 北向 TCP -> Qt 上位机」的双向闭环。
type Simulator struct {
	bus       *bus.Bus
	startTime time.Time
	seq       atomic.Uint32 // 全局单调递增包序号，无锁并发安全

	mu           sync.Mutex         // 保护下面虚拟喇叭状态（Run 与 HandleCommand 并发访问）
	speakerState model.SpeakerState // 当前喇叭状态枚举
	volumePct    uint8              // 当前音量 (0..100)，默认 75
	activeClipID uint8              // 当前播放预置语音 ID（空闲为 0）
	playUntil    time.Time          // 定时播放到期时间（零值表示循环播放直至 STOP）
}

// NewSimulator 创建南向模拟器实例
func NewSimulator(eventBus *bus.Bus) *Simulator {
	return &Simulator{
		bus:          eventBus,
		startTime:    time.Now(),
		speakerState: model.SpeakerStateIdle,
		volumePct:    75,
	}
}

// publish 将业务载荷封装为统一信封并投递到 EventBus
func (s *Simulator) publish(msgType string, nodeID uint8, nodeType string, payload any) {
	if s.bus == nil {
		return
	}
	seq := s.seq.Add(1)
	nowMs := uint64(time.Now().UnixMilli())
	env, err := model.NewEnvelope(msgType, nodeID, nodeType, seq, nowMs, payload)
	if err != nil {
		log.Printf("sim: marshal envelope (%s) failed: %v", msgType, err)
		return
	}
	env.GatewayRxMS = nowMs
	s.bus.Publish(env)
}

// sendAck 发送下行控制指令执行回执 (CMD_ACK)
func (s *Simulator) sendAck(req model.Envelope, code model.AckResultCode, start time.Time, detail string) {
	ack := model.CmdAckPayload{
		AckSeq:        req.Seq,
		AckMsgType:    req.MsgType,
		ResultCode:    code,
		ExecLatencyMs: uint32(time.Since(start).Milliseconds()),
		Detail:        detail,
	}
	s.publish(model.MsgCmdAck, req.NodeID, model.NodeTypeGateway, ack)
}

// Run 按各传感器额定频率循环生成遥测数据，直至 ctx 取消后优雅退出
func (s *Simulator) Run(ctx context.Context) {
	type job struct {
		name   string
		ticker *time.Ticker
	}

	jobs := []job{
		{"heartbeat", time.NewTicker(2 * time.Second)},         // 0.5 Hz 节点心跳
		{"imu", time.NewTicker(40 * time.Millisecond)},         // 25 Hz 六轴姿态
		{"ultrasonic", time.NewTicker(200 * time.Millisecond)}, // 5 Hz 超声波测距
		{"bus", time.NewTicker(250 * time.Millisecond)},        // 4 Hz 工业总线帧
		{"audio", time.NewTicker(100 * time.Millisecond)},      // 10 Hz 音频与喇叭状态
	}
	defer func() {
		for _, j := range jobs {
			j.ticker.Stop()
		}
	}()

	// 启动后立即发一轮初始快照，避免客户端连入后干等第一个周期
	s.emitHeartbeats()
	s.emitAudioStatus()

	var busTick uint64
	for {
		select {
		case <-ctx.Done():
			return
		case <-jobs[0].ticker.C:
			s.emitHeartbeats()
		case <-jobs[1].ticker.C:
			s.emitIMU()
		case <-jobs[2].ticker.C:
			s.emitUltrasonic()
		case <-jobs[3].ticker.C:
			busTick++
			s.emitBusFrame(busTick)
		case <-jobs[4].ticker.C:
			s.emitAudioStatus()
		}
	}
}

// emitHeartbeats 依次上报 3 个硬件节点的在线心跳
func (s *Simulator) emitHeartbeats() {
	uptime := uint32(time.Since(s.startTime).Seconds())

	// 节点 0x01: ESP32-S3 视觉采集节点
	s.publish(model.MsgNodeHeartbeat, 0x01, model.NodeTypeCam, model.NodeHeartbeatPayload{
		Status:        model.NodeStatusOnline,
		UptimeSec:     uptime,
		RssiDbm:       int8(-56 + rand.IntN(9) - 4),
		FreeHeapBytes: uint32(245760 + rand.IntN(8193) - 4096),
		CpuTempC:      float32(44.2 + (rand.Float64()*2.0-1.0)*1.2),
		ErrorFlags:    0,
		FwVersion:     "0.1.0-sim",
	})

	// 节点 0x02: ESP32-S3 传感与音频节点
	s.publish(model.MsgNodeHeartbeat, 0x02, model.NodeTypeSensorAudio, model.NodeHeartbeatPayload{
		Status:        model.NodeStatusOnline,
		UptimeSec:     uptime,
		RssiDbm:       int8(-51 + rand.IntN(7) - 3),
		FreeHeapBytes: uint32(192512 + rand.IntN(4097) - 2048),
		CpuTempC:      float32(39.6 + (rand.Float64()*2.0-1.0)*1.0),
		ErrorFlags:    0,
		FwVersion:     "0.1.0-sim",
	})

	// 节点 0x03: STM32F103 工业总线节点（有线连接，按协议 RSSI 固定填 -127）
	s.publish(model.MsgNodeHeartbeat, 0x03, model.NodeTypeBus, model.NodeHeartbeatPayload{
		Status:        model.NodeStatusOnline,
		UptimeSec:     uptime,
		RssiDbm:       -127,
		FreeHeapBytes: 11264,
		CpuTempC:      float32(36.1 + (rand.Float64()*2.0-1.0)*0.6),
		ErrorFlags:    0,
		FwVersion:     "0.1.0-sim",
	})
}

// emitIMU 生成连续平滑变化的六轴姿态与加速度/角速度数据
func (s *Simulator) emitIMU() {
	// 保持 float64 连续秒数，避免截断成整数秒导致姿态跳变
	t := time.Since(s.startTime).Seconds()

	rollDeg := 24.0*math.Sin(t*0.85) + 6.5*math.Sin(t*2.1) + jitter(0.15)
	pitchDeg := 16.0*math.Sin(t*0.55+0.7) + 3.5*math.Cos(t*1.7) + jitter(0.12)
	yawDeg := math.Mod(180.0+t*14.0+18.0*math.Sin(t*0.35), 360.0)
	if yawDeg < 0 {
		yawDeg += 360.0
	}

	rollRad := rollDeg * math.Pi / 180.0
	pitchRad := pitchDeg * math.Pi / 180.0

	imu := model.ImuAttitudePayload{
		RollDeg:  float32(rollDeg),
		PitchDeg: float32(pitchDeg),
		YawDeg:   float32(yawDeg),
		AccelVec3: model.Vec3{
			X: -math.Sin(pitchRad) + jitter(0.012),
			Y: math.Cos(pitchRad)*math.Sin(rollRad) + jitter(0.012),
			Z: math.Cos(pitchRad)*math.Cos(rollRad) + jitter(0.015),
		},
		GyroVec3: model.Vec3{
			X: 24.0*0.85*math.Cos(t*0.85) + jitter(0.5),
			Y: 16.0*0.55*math.Cos(t*0.55+0.7) + jitter(0.4),
			Z: 14.0 + 6.3*math.Cos(t*0.35) + jitter(0.3),
		},
		ChipTempC:    float32(34.5 + 0.6*math.Sin(t*0.1)),
		SampleRateHz: 25,
		Calibrated:   true,
	}
	s.publish(model.MsgImuAttitude, 0x02, model.NodeTypeSensorAudio, imu)
}

// emitUltrasonic 生成带周期性近距侵入告警的超声波测距数据
func (s *Simulator) emitUltrasonic() {
	t := time.Since(s.startTime).Seconds()

	// 常规在 46~130cm 波动，每 14 秒触发一次 ~18cm 近距危险告警
	cycle := math.Mod(t, 14.0)
	dist := 88.0 + 42.0*math.Sin(t*0.75) + jitter(1.2)
	if cycle > 8.5 && cycle < 12.0 {
		phase := (cycle - 8.5) / 3.5
		dist = 62.0 - 44.5*math.Sin(phase*math.Pi) + jitter(0.7)
	}
	dist = clamp(dist, 8.0, 180.0)

	const (
		warnCm = float32(60.0)
		critCm = float32(30.0)
	)
	distF := float32(dist)
	level := model.AlarmNormal
	switch {
	case distF < critCm:
		level = model.AlarmCritical
	case distF < warnCm:
		level = model.AlarmWarning
	case distF < 90.0:
		level = model.AlarmInfo
	}

	s.publish(model.MsgUltrasonicAlert, 0x02, model.NodeTypeSensorAudio, model.UltrasonicAlertPayload{
		SensorID:        0,
		DistanceCm:      distF,
		Valid:           true,
		AlarmLevel:      level,
		ThresholdWarnCm: warnCm,
		ThresholdCritCm: critCm,
	})
}

// emitBusFrame 交替生成 RS-485 Modbus-RTU 与 CAN 2.0A/B 工业总线帧
func (s *Simulator) emitBusFrame(tick uint64) {
	busUs := uint32(time.Since(s.startTime).Microseconds())

	if tick%2 == 1 {
		// RS-485 Modbus-RTU 读保持寄存器应答帧
		data := []byte{
			0x04,
			byte(tick & 0xFF),
			byte(rand.IntN(256)),
			0x01,
			byte(rand.IntN(256)),
		}
		s.publish(model.MsgIndustrialBusFrame, 0x03, model.NodeTypeBus, model.IndustrialBusFramePayload{
			BusType:        model.BusTypeRS485ModbusRTU,
			BusChannel:     0,
			Direction:      model.DirectionRX,
			AddrOrCanID:    uint32(1 + tick%4),
			FuncCodeOrDLC:  0x03,
			CrcOk:          true,
			RawCRC16:       uint16(0x1000 + rand.IntN(0xEFFF)),
			PayloadLen:     uint8(len(data)),
			PayloadHex:     strings.ToUpper(hex.EncodeToString(data)),
			BusTimestampUs: busUs,
		})
		return
	}

	// CAN 2.0A 标准帧 / 偶尔夹杂 2.0B 扩展帧
	isExt := tick%8 == 0
	busType := model.BusTypeCANStd20A
	canID := []uint32{0x123, 0x201, 0x285, 0x38A}[(tick/2)%4]
	if isExt {
		busType = model.BusTypeCANExt20B
		canID = 0x18FF50E5
	}
	data := []byte{
		byte(tick & 0xFF),
		byte(rand.IntN(256)),
		byte(rand.IntN(256)),
		byte(rand.IntN(256)),
		0x00, 0x01, 0x02, 0x03,
	}
	s.publish(model.MsgIndustrialBusFrame, 0x03, model.NodeTypeBus, model.IndustrialBusFramePayload{
		BusType:        busType,
		BusChannel:     0,
		Direction:      model.DirectionRX,
		AddrOrCanID:    canID,
		FuncCodeOrDLC:  uint8(len(data)),
		CrcOk:          true,
		IsExtended:     isExt,
		IsRtr:          false,
		PayloadLen:     uint8(len(data)),
		PayloadHex:     strings.ToUpper(hex.EncodeToString(data)),
		BusTimestampUs: busUs,
	})
}

// emitAudioStatus 检查喇叭定时到期状态，并上报当前麦克风电平与喇叭状态
func (s *Simulator) emitAudioStatus() {
	// 仅在读写共享状态时持有互斥锁，绝不持锁调用 publish()
	s.mu.Lock()
	if (s.speakerState == model.SpeakerStatePlayingTone || s.speakerState == model.SpeakerStatePlayingClip) &&
		!s.playUntil.IsZero() && time.Now().After(s.playUntil) {
		s.speakerState = model.SpeakerStateIdle
		s.activeClipID = 0
		s.playUntil = time.Time{}
	}
	state := s.speakerState
	vol := s.volumePct
	clipID := s.activeClipID
	s.mu.Unlock()

	t := time.Since(s.startTime).Seconds()
	baseEnv := 0.16 + 0.10*math.Sin(t*2.3) + 0.06*math.Sin(t*6.7)
	burstGate := math.Max(0, math.Sin(t*0.9-0.5))
	burst := 0.0
	if burstGate > 0.72 {
		burst = 0.42 * (burstGate - 0.72) / 0.28
	}
	// 虚拟喇叭发声时，模拟麦克风拾音电平抬升
	feedback := 0.0
	if state == model.SpeakerStatePlayingTone || state == model.SpeakerStatePlayingClip {
		feedback = 0.22 * (float64(vol) / 100.0)
	}

	rms := clamp(baseEnv+burst+feedback+jitter(0.045), 0.02, 0.96)
	peak := clamp(rms+0.08+rand.Float64()*0.16, rms, 1.0)
	dbfs := 20.0 * math.Log10(math.Max(rms, 1e-4))
	dbSpl := clamp(94.0+dbfs, 34.0, 102.0)

	s.publish(model.MsgAudioStatus, 0x02, model.NodeTypeSensorAudio, model.AudioStatusPayload{
		MicDbSpl:     float32(dbSpl),
		MicDbfs:      float32(dbfs),
		RmsLevel:     float32(rms),
		PeakLevel:    float32(peak),
		SampleRateHz: 16000,
		VadActive:    rms > 0.34,
		NoiseAlarm:   dbSpl > 85.0,
		SpeakerState: state,
		VolumePct:    vol,
		ActiveClipID: clipID,
	})
}

// HandleCommand 接收北向 TCP 下发的控制指令（对齐 tcp.Server.onCommand 回调签名）
func (s *Simulator) HandleCommand(env model.Envelope) {
	start := time.Now()

	switch env.MsgType {
	case model.MsgAudioCtrlCmd:
		s.handleAudioCmd(env, start)
	case model.MsgIndustrialBusTxCmd:
		s.handleBusTxCmd(env, start)
	default:
		log.Printf("sim: unsupported command msg_type=%q seq=%d", env.MsgType, env.Seq)
		s.sendAck(env, model.AckResultInvalidParam, start, fmt.Sprintf("unsupported msg_type: %s", env.MsgType))
	}
}

// handleAudioCmd 处理音频告警与音量控制下行指令，立即刷新音频状态并回传 CMD_ACK
func (s *Simulator) handleAudioCmd(env model.Envelope, start time.Time) {
	var cmd model.AudioCtrlCmdPayload
	if err := env.DecodePayload(&cmd); err != nil {
		s.sendAck(env, model.AckResultInvalidParam, start, fmt.Sprintf("decode audio cmd: %v", err))
		return
	}
	if cmd.VolumePct > 100 && cmd.VolumePct != model.VolumeKeepCurrent {
		s.sendAck(env, model.AckResultInvalidParam, start, fmt.Sprintf("invalid volume_pct: %d", cmd.VolumePct))
		return
	}

	s.mu.Lock()
	if cmd.VolumePct <= 100 {
		s.volumePct = cmd.VolumePct
	}
	switch cmd.Action {
	case model.AudioActionStop:
		s.speakerState = model.SpeakerStateIdle
		s.activeClipID = 0
		s.playUntil = time.Time{}

	case model.AudioActionPlayAlarmTone:
		s.speakerState = model.SpeakerStatePlayingTone
		s.activeClipID = 0
		if cmd.DurationMs > 0 {
			s.playUntil = time.Now().Add(time.Duration(cmd.DurationMs) * time.Millisecond)
		} else {
			s.playUntil = time.Time{} // 0 表示持续播放直至 STOP
		}

	case model.AudioActionPlayPresetClip:
		s.speakerState = model.SpeakerStatePlayingClip
		s.activeClipID = uint8(cmd.ClipID & 0xFF)
		if cmd.DurationMs > 0 {
			s.playUntil = time.Now().Add(time.Duration(cmd.DurationMs) * time.Millisecond)
		} else {
			s.playUntil = time.Now().Add(3 * time.Second) // 预置语音默认播报 3 秒
		}

	case model.AudioActionSetVolume:
		if s.speakerState == model.SpeakerStateMuted && s.volumePct > 0 {
			s.speakerState = model.SpeakerStateIdle
		}

	case model.AudioActionMute:
		s.speakerState = model.SpeakerStateMuted
		s.playUntil = time.Time{}

	case model.AudioActionUnmute:
		if s.speakerState == model.SpeakerStateMuted {
			s.speakerState = model.SpeakerStateIdle
		}

	default:
		s.mu.Unlock()
		s.sendAck(env, model.AckResultInvalidParam, start, fmt.Sprintf("unknown audio action: %d", cmd.Action))
		return
	}
	s.mu.Unlock()

	// 立即推送最新音频状态，让上位机 UI 毫秒级反馈，无需等待下一个 100ms 周期
	s.emitAudioStatus()
	s.sendAck(env, model.AckResultOK, start, "audio command applied")
}

// handleBusTxCmd 处理工业总线下发指令：回显一条 TX 监视帧并回传 CMD_ACK
func (s *Simulator) handleBusTxCmd(env model.Envelope, start time.Time) {
	var frame model.IndustrialBusFramePayload
	if err := env.DecodePayload(&frame); err != nil {
		s.sendAck(env, model.AckResultInvalidParam, start, fmt.Sprintf("decode bus tx cmd: %v", err))
		return
	}
	frame.Direction = model.DirectionTX
	frame.PayloadHex = strings.ToUpper(strings.TrimSpace(frame.PayloadHex))
	frame.BusTimestampUs = uint32(time.Since(s.startTime).Microseconds())

	s.publish(model.MsgIndustrialBusFrame, 0x03, model.NodeTypeBus, frame)
	s.sendAck(env, model.AckResultOK, start, "bus tx frame echoed")
}

// jitter 返回 [-amp, +amp] 区间内的均匀随机扰动
func jitter(amp float64) float64 {
	return (rand.Float64()*2.0 - 1.0) * amp
}

// clamp 将数值限制在 [lo, hi] 闭区间内
func clamp(v, lo, hi float64) float64 {
	if v < lo {
		return lo
	}
	if v > hi {
		return hi
	}
	return v
}
