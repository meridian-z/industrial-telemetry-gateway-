package model

// 本文件定义网关内部流转与北向 JSON 传输使用的标准化业务载荷模型。
// 设计原则：
//   1. 与 Qt 上位机 host_qt/src/core/TelemetryTypes.h 及 proto/v1/telemetry.proto 语义一一对齐；
//   2. 仅承载归一化后的业务字段，不暴露 MCU 南向二进制妥协（如 x100 定点数、reserved 填充、位掩码）；
//   3. 数值/布尔字段不使用 omitempty，避免合法的 0 或 false 在 JSON 序列化时被省略。

// =============================================================================
// 通用枚举与协议常量
// =============================================================================

// 节点类型字符串常量（用于 Envelope.NodeType）
const (
	NodeTypeCam         = "cam"
	NodeTypeSensorAudio = "sensor_audio"
	NodeTypeBus         = "bus"
	NodeTypeGateway     = "gateway"
)

// NodeKind 节点类型枚举值（与 TelemetryTypes.h::NodeKind 对齐）
type NodeKind uint8

const (
	NodeKindCam         NodeKind = 1 // 节点 A: ESP32-S3 + GC2640
	NodeKindSensorAudio NodeKind = 2 // 节点 B: ESP32-S3 + 超声/IMU/音频
	NodeKindBus         NodeKind = 3 // 节点 C: STM32F103 + RS-485/CAN
	NodeKindGateway     NodeKind = 4 // Go 汇聚网关
)

// NodeStatus 节点在线状态（与 TelemetryTypes.h::NodeStatus 对齐）
type NodeStatus uint8

const (
	NodeStatusOffline  NodeStatus = 0 // 离线
	NodeStatusOnline   NodeStatus = 1 // 在线正常
	NodeStatusDegraded NodeStatus = 2 // 降级运行
	NodeStatusFault    NodeStatus = 3 // 硬件或链路故障
)

// AlarmLevel 超声波测距告警级别（与 TelemetryTypes.h::AlarmLevel 对齐）
type AlarmLevel uint8

const (
	AlarmNormal   AlarmLevel = 0 // 安全距离
	AlarmInfo     AlarmLevel = 1 // 进入关注区
	AlarmWarning  AlarmLevel = 2 // 低于预警阈值
	AlarmCritical AlarmLevel = 3 // 低于危险阈值
)

// BusType 工业总线协议类型（与 TelemetryTypes.h::BusProtocol 对齐）
type BusType uint8

const (
	BusTypeRS485ModbusRTU BusType = 1 // RS-485 Modbus-RTU
	BusTypeCANStd20A      BusType = 2 // CAN 2.0A 标准帧 (11-bit ID)
	BusTypeCANExt20B      BusType = 3 // CAN 2.0B 扩展帧 (29-bit ID)
)

// BusDirection 工业总线帧传输方向（与 TelemetryTypes.h::BusDirection 对齐）
type BusDirection uint8

const (
	DirectionRX BusDirection = 0 // 现场采集上行
	DirectionTX BusDirection = 1 // 上位机/网关下发
)

// SpeakerState 喇叭播报状态（与 TelemetryTypes.h::SpeakerState 对齐）
type SpeakerState uint8

const (
	SpeakerStateIdle        SpeakerState = 0 // 空闲
	SpeakerStatePlayingTone SpeakerState = 1 // 播放告警音
	SpeakerStatePlayingClip SpeakerState = 2 // 播放预置语音
	SpeakerStateMuted       SpeakerState = 3 // 静音
)

// AudioAction 音频控制下行动作（与 TelemetryTypes.h::AudioAction 对齐）
type AudioAction uint8

const (
	AudioActionStop           AudioAction = 0 // 停止播放
	AudioActionPlayAlarmTone  AudioAction = 1 // 播放蜂鸣/告警音
	AudioActionPlayPresetClip AudioAction = 2 // 播放预置音频片段
	AudioActionSetVolume      AudioAction = 3 // 调整音量
	AudioActionMute           AudioAction = 4 // 静音
	AudioActionUnmute         AudioAction = 5 // 取消静音
)

// VolumeKeepCurrent 音频特殊音量约定：255 表示保持当前音量不变
const VolumeKeepCurrent uint8 = 255

// PixelFormat 摄像头像素格式（与 proto/v1/telemetry.proto::PixelFormat 对齐）
type PixelFormat uint8

const (
	PixelFormatJPEG      PixelFormat = 1
	PixelFormatRGB565    PixelFormat = 2
	PixelFormatGrayscale PixelFormat = 3
)

// AckResultCode 指令执行应答结果码（与 proto/v1/telemetry.proto::AckResultCode 对齐）
type AckResultCode uint8

const (
	AckResultOK            AckResultCode = 0   // 执行成功
	AckResultInvalidParam  AckResultCode = 1   // 参数非法
	AckResultBusy          AckResultCode = 2   // 设备忙
	AckResultBusTimeout    AckResultCode = 3   // 工业总线响应超时
	AckResultCRCError      AckResultCode = 4   // 校验失败
	AckResultNodeOffline   AckResultCode = 5   // 目标节点离线
	AckResultInternalError AckResultCode = 255 // 内部错误
)

// =============================================================================
// 业务载荷结构体（对应 Envelope.Payload）
// =============================================================================

// NodeHeartbeatPayload 节点心跳与健康状态载荷 (NODE_HEARTBEAT)
type NodeHeartbeatPayload struct {
	Status        NodeStatus `json:"status"`          // 在线/降级/故障/离线状态
	UptimeSec     uint32     `json:"uptime_sec"`      // 节点连续运行时长 (s)
	RssiDbm       int8       `json:"rssi_dbm"`        // Wi-Fi 信号强度 (dBm)；有线节点填 -127
	FreeHeapBytes uint32     `json:"free_heap_bytes"` // 当前可用堆内存 (bytes)
	CpuTempC      float32    `json:"cpu_temp_c"`      // 芯片温度 (°C)
	ErrorFlags    uint32     `json:"error_flags"`     // 故障位掩码（0=无故障）
	FwVersion     string     `json:"fw_version"`      // 固件版本号，如 "0.1.0"
}

type Vec3 struct {
	X float64 `json:"x"`
	Y float64 `json:"y"`
	Z float64 `json:"z"`
}

// ImuAttitudePayload MPU6050 六轴姿态与惯导载荷 (IMU_ATTITUDE)
type ImuAttitudePayload struct {
	RollDeg      float32 `json:"roll_deg"`       // 横滚角 Roll (deg)
	PitchDeg     float32 `json:"pitch_deg"`      // 俯仰角 Pitch (deg)
	YawDeg       float32 `json:"yaw_deg"`        // 偏航角 Yaw (deg)
	AccelVec3    Vec3    `json:"accel"`          // 3轴加速度
	GyroVec3     Vec3    `json:"gyro"`           // 角加速度
	ChipTempC    float32 `json:"chip_temp_c"`    // MPU6050 芯片温度 (°C)
	SampleRateHz uint8   `json:"sample_rate_hz"` // 传感器输出频率 (Hz)
	Calibrated   bool    `json:"calibrated"`     // 是否已完成零偏校准
}

// UltrasonicAlertPayload 超声波测距与分级告警载荷 (ULTRASONIC_ALERT)
type UltrasonicAlertPayload struct {
	SensorID        uint8      `json:"sensor_id"`         // 探头编号（默认 0）
	DistanceCm      float32    `json:"distance_cm"`       // 实测距离 (cm)；无效时填 -1.0
	Valid           bool       `json:"valid"`             // 测量值是否有效
	AlarmLevel      AlarmLevel `json:"alarm_level"`       // 告警等级
	ThresholdWarnCm float32    `json:"threshold_warn_cm"` // 预警阈值 (cm)
	ThresholdCritCm float32    `json:"threshold_crit_cm"` // 危险告警阈值 (cm)
}

// IndustrialBusFramePayload 工业总线原始帧载荷 (INDUSTRIAL_BUS_FRAME 上行 / INDUSTRIAL_BUS_TX_CMD 下行共用)
type IndustrialBusFramePayload struct {
	BusType        BusType      `json:"bus_type"`         // RS-485 Modbus-RTU / CAN 2.0A / CAN 2.0B
	BusChannel     uint8        `json:"bus_channel"`      // 总线通道索引（默认 0）
	Direction      BusDirection `json:"direction"`        // RX 上行 / TX 下行
	AddrOrCanID    uint32       `json:"addr_or_can_id"`   // Modbus 从站地址 (0..247) 或 CAN ID (11/29-bit)
	FuncCodeOrDLC  uint8        `json:"func_code_or_dlc"` // Modbus 功能码或 CAN DLC (0..8)
	CrcOk          bool         `json:"crc_ok"`           // Modbus-RTU CRC 校验是否通过
	IsExtended     bool         `json:"is_extended"`      // CAN 29-bit 扩展帧标志
	IsRtr          bool         `json:"is_rtr"`           // CAN 远程请求帧标志
	RawCRC16       uint16       `json:"raw_crc16"`        // 原始 Modbus CRC16（CAN 或 TX 填 0）
	PayloadLen     uint8        `json:"payload_len"`      // 载荷字节数
	PayloadHex     string       `json:"payload_hex"`      // 十六进制大写载荷字符串，如 "0400FA012C"
	BusTimestampUs uint32       `json:"bus_timestamp_us"` // STM32 硬件定时器微秒时间戳
}

// AudioStatusPayload 麦克风电平与喇叭播放状态载荷 (AUDIO_STATUS)
type AudioStatusPayload struct {
	MicDbSpl     float32      `json:"mic_db_spl"`     // 估算声压级 (dB SPL)
	MicDbfs      float32      `json:"mic_dbfs"`       // 数字满量程电平 (dBFS, -96~0)
	RmsLevel     float32      `json:"rms_level"`      // 归一化 RMS 电平 (0.0~1.0)
	PeakLevel    float32      `json:"peak_level"`     // 归一化峰值电平 (0.0~1.0)
	SampleRateHz uint32       `json:"sample_rate_hz"` // 麦克风采样率 (Hz，如 16000)
	VadActive    bool         `json:"vad_active"`     // 语音活动检测触发标志
	NoiseAlarm   bool         `json:"noise_alarm"`    // 环境噪声超限告警标志
	SpeakerState SpeakerState `json:"speaker_state"`  // 当前喇叭状态
	VolumePct    uint8        `json:"volume_pct"`     // 当前音量百分比 (0..100)
	ActiveClipID uint8        `json:"active_clip_id"` // 当前播放的预置音频 ID（空闲为 0）
}

// AudioCtrlCmdPayload 喇叭告警与音量控制下行载荷 (AUDIO_CTRL_CMD)
type AudioCtrlCmdPayload struct {
	Action        AudioAction `json:"action"`         // 控制动作枚举
	ClipID        uint16      `json:"clip_id"`        // 预置语音编号 (PLAY_PRESET_CLIP 有效)
	ToneFreqHz    uint16      `json:"tone_freq_hz"`   // 告警音频率 (Hz，PLAY_ALARM_TONE 有效)
	DurationMs    uint32      `json:"duration_ms"`    // 持续时长 (ms)，0 表示循环播放至 STOP
	VolumePct     uint8       `json:"volume_pct"`     // 目标音量 0..100；255 表示保持当前音量
	HighInterrupt bool        `json:"high_interrupt"` // true 表示立即打断当前播放
}

// CameraFrameMetaPayload 摄像头视频帧元数据载荷 (CAMERA_FRAME_META)
type CameraFrameMetaPayload struct {
	StreamID           uint8       `json:"stream_id"`            // 摄像头流通道号（默认 0）
	FrameID            uint32      `json:"frame_id"`             // 单调递增帧编号，用于关联图像载荷
	Width              uint16      `json:"width"`                // 图像宽度 (px)
	Height             uint16      `json:"height"`               // 图像高度 (px)
	PixelFormat        PixelFormat `json:"pixel_format"`         // 像素编码格式
	FPS                float32     `json:"fps"`                  // 实测滑动平均帧率
	TargetFPS          uint8       `json:"target_fps"`           // 目标采集帧率
	FrameSizeBytes     uint32      `json:"frame_size_bytes"`     // 压缩后帧大小 (bytes)
	JpegQuality        uint8       `json:"jpeg_quality"`         // JPEG 质量参数 (0..63)
	CaptureTimestampMs uint64      `json:"capture_timestamp_ms"` // 采集完成时间戳 (ms)
}

// CmdAckPayload 下行控制指令执行回执载荷 (CMD_ACK)
type CmdAckPayload struct {
	AckSeq        uint32        `json:"ack_seq"`          // 对应下行指令的 Envelope.Seq
	AckMsgType    string        `json:"ack_msg_type"`     // 对应下行指令的 Envelope.MsgType
	ResultCode    AckResultCode `json:"result_code"`      // 执行结果码
	ExecLatencyMs uint32        `json:"exec_latency_ms"`  // 指令执行耗时 (ms)
	Detail        string        `json:"detail,omitempty"` // 可选人类可读诊断说明
}
