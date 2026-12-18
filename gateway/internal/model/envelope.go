package model

// 定义统一遥测与控制消息信封
import (
	"encoding/json"
	"fmt"
)

const (
	MsgNodeHeartbeat      = "NODE_HEARTBEAT"
	MsgImuAttitude        = "IMU_ATTITUDE"
	MsgUltrasonicAlert    = "ULTRASONIC_ALERT"
	MsgIndustrialBusFrame = "INDUSTRIAL_BUS_FRAME"
	MsgAudioStatus        = "AUDIO_STATUS"
	MsgCameraFrameMeta    = "CAMERA_FRAME_META"
	MsgCmdAck             = "CMD_ACK"
	MsgIndustrialBusTxCmd = "INDUSTRIAL_BUS_TX_CMD"
	MsgAudioCtrlCmd       = "AUDIO_CTRL_CMD"
	MsgCameraFrameBinary  = "CAMERA_FRAME_BINARY"
	MsgCameraCtrlCmd      = "CAMERA_CTRL_CMD"
)

type Envelope struct {
	Version     uint8           `json:"version"`
	MsgType     string          `json:"msg_type"`
	NodeID      uint8           `json:"node_id"`
	NodeType    string          `json:"node_type"`
	Seq         uint32          `json:"seq"`
	TimestampMS uint64          `json:"timestamp_ms"`
	GatewayRxMS uint64          `json:"gateway_rx_ms,omitempty"`
	Replayed    bool            `json:"replayed"`
	Payload     json.RawMessage `json:"payload"`
}

// NewEnvelope 将具体业务结构体序列化并封装为标准信封
func NewEnvelope(msgType string, nodeID uint8, nodeType string, seq uint32, tsMs uint64, payload any) (Envelope, error) {
	raw, err := json.Marshal(payload)
	if err != nil {
		return Envelope{}, fmt.Errorf("envelope marshal payload: %w", err)
	}
	return Envelope{
		Version:     1,
		NodeType:    nodeType,
		MsgType:     msgType,
		NodeID:      nodeID,
		Seq:         seq,
		TimestampMS: tsMs,
		Payload:     raw,
	}, nil
}

// DecodePayload 按具体业务类型二次反序列化 Payload
func (e Envelope) DecodePayload(dst any) error {
	return json.Unmarshal(e.Payload, dst)
}
