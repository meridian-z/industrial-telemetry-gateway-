#pragma once

#include <QMetaType>
#include <QString>
#include <cstdint>

namespace core {
// proto对应类别
enum class NodeKind : std::uint8_t {
  Cam = 1,
  SensorAudio = 2,
  Bus = 3,
  Gateway = 4
};

enum class NodeStatus : std::uint8_t {
  Offline = 0,
  Online = 1,
  Degraded = 2,
  Fault = 3
};

enum class AlarmLevel : std::uint8_t {
  Normal = 0,
  Info = 1,
  Warning = 2,
  Critical = 3
};

enum class BusProtocol : std::uint8_t {
  Rs485ModbusRtu = 1,
  CanStd20A = 2,
  CanExt20B = 3
};

enum class BusDirection : std::uint8_t { Rx = 0, Tx = 1 };

enum class SpeakerState : std::uint8_t {
  Idle = 0,
  PlayingTone = 1,
  PlayingClip = 2,
  Muted = 3
};

enum class AudioAction : std::uint8_t {
  Stop = 0,
  PlayAlarmTone = 1,
  PlayPresetClip = 2,
  SetVolume = 3,
  Mute = 4,
  Unmute = 5
};

enum class DataSourceMode : std::uint8_t { Mock = 0, LiveGateway = 1 };

enum class LogLevel : std::uint8_t { Info = 0, Warn = 1, Error = 2 };

struct NodeHeartbeatData {
  std::uint8_t nodeId{0};
  NodeKind kind{NodeKind::Gateway};
  NodeStatus status{NodeStatus::Offline};
  std::uint32_t uptimeSec{0};
  std::int8_t rssiDbm{-127};
  std::uint32_t freeHeapBytes{0};
  float cpuTempC{0.0f};
  std::uint32_t errorFlags{0};
  QString fwVersion;
  std::uint64_t timestampMs{0};
};

struct ImuAttitudeData {
  float rollDeg{0.0f};
  float pitchDeg{0.0f};
  float yawDeg{0.0f};
  float accelXG{0.0f};
  float accelYG{0.0f};
  float accelZG{1.0f};
  float gyroXDps{0.0f};
  float gyroYDps{0.0f};
  float gyroZDps{0.0f};
  float chipTempC{0.0f};
  std::uint8_t sampleRateHz{30};
  bool calibrated{true};
  std::uint64_t timestampMs{0};
};

struct UltrasonicAlertData {
  std::uint8_t sensorId{0};
  float distanceCm{0.0f};
  bool valid{true};
  AlarmLevel alarmLevel{AlarmLevel::Normal};
  float thresholdWarnCm{60.0f};
  float thresholdCritCm{30.0f};
  std::uint64_t timestampMs{0};
};

struct IndustrialBusFrameData {
  BusProtocol protocol{BusProtocol::Rs485ModbusRtu};
  std::uint8_t channel{0};
  BusDirection direction{BusDirection::Rx};
  std::uint32_t addrOrCanId{0};
  std::uint8_t funcCodeOrDlc{0};
  bool crcOk{true};
  bool isExtended{false};
  bool isRtr{false};
  std::uint16_t rawCrc16{0};
  std::uint8_t payloadLength{0};
  QString payloadHex;
  std::uint64_t timestampMs{0};
  std::uint32_t busTimestampUs{0};
};

struct AudioStatusData {
  float micDbSpl{40.0f};
  float micDbfs{-54.0f};
  float rmsLevel{0.0f};
  float peakLevel{0.0f};
  std::uint32_t sampleRateHz{16000};
  bool vadActive{false};
  bool noiseAlarm{false};
  SpeakerState speakerState{SpeakerState::Idle};
  std::uint8_t volumePct{70};
  std::uint8_t activeClipId{0};
  std::uint64_t timestampMs{0};
};

struct AudioControlCommandData {
  AudioAction action{AudioAction::Stop};
  std::uint16_t clipId{0};
  std::uint16_t toneFreqHz{1800};
  std::uint32_t durationMs{2000};
  std::uint8_t volumePct{255}; // 0..100, 255 means keep current volume
  bool highInterrupt{false};
};

struct CameraFrameMetaData {
  std::uint8_t streamId{0};
  std::uint32_t frameId{0};
  std::uint16_t width{640};
  std::uint16_t height{360};
  QString pixelFormat{QStringLiteral("JPEG")};
  float fps{0.0f};
  std::uint8_t targetFps{15};
  std::uint32_t frameSizeBytes{0};
  std::uint8_t jpegQuality{12};
  std::uint64_t captureTimestampMs{0};
};

inline QString nodeStatusText(NodeStatus status) {
  switch (status) {
  case NodeStatus::Online:
    return QStringLiteral("ONLINE");
  case NodeStatus::Degraded:
    return QStringLiteral("DEGRADED");
  case NodeStatus::Fault:
    return QStringLiteral("FAULT");
  case NodeStatus::Offline:
  default:
    return QStringLiteral("OFFLINE");
  }
}

inline QString alarmLevelText(AlarmLevel level) {
  switch (level) {
  case AlarmLevel::Critical:
    return QStringLiteral("CRITICAL");
  case AlarmLevel::Warning:
    return QStringLiteral("WARNING");
  case AlarmLevel::Info:
    return QStringLiteral("INFO");
  case AlarmLevel::Normal:
  default:
    return QStringLiteral("NORMAL");
  }
}

inline QString busProtocolShortName(BusProtocol protocol) {
  switch (protocol) {
  case BusProtocol::Rs485ModbusRtu:
    return QStringLiteral("RS485");
  case BusProtocol::CanStd20A:
    return QStringLiteral("CAN 2.0A");
  case BusProtocol::CanExt20B:
    return QStringLiteral("CAN 2.0B");
  default:
    return QStringLiteral("UNKNOWN");
  }
}

inline QString audioActionName(AudioAction action) {
  switch (action) {
  case AudioAction::Stop:
    return QStringLiteral("STOP");
  case AudioAction::PlayAlarmTone:
    return QStringLiteral("PLAY_ALARM_TONE");
  case AudioAction::PlayPresetClip:
    return QStringLiteral("PLAY_PRESET_CLIP");
  case AudioAction::SetVolume:
    return QStringLiteral("SET_VOLUME");
  case AudioAction::Mute:
    return QStringLiteral("MUTE");
  case AudioAction::Unmute:
    return QStringLiteral("UNMUTE");
  default:
    return QStringLiteral("UNKNOWN");
  }
}

inline QString speakerStateName(SpeakerState state) {
  switch (state) {
  case SpeakerState::PlayingTone:
    return QStringLiteral("PLAYING TONE");
  case SpeakerState::PlayingClip:
    return QStringLiteral("PLAYING CLIP");
  case SpeakerState::Muted:
    return QStringLiteral("MUTED");
  case SpeakerState::Idle:
  default:
    return QStringLiteral("IDLE");
  }
}

} // namespace core
// 注册Qt类别
Q_DECLARE_METATYPE(core::NodeHeartbeatData)
Q_DECLARE_METATYPE(core::ImuAttitudeData)
Q_DECLARE_METATYPE(core::UltrasonicAlertData)
Q_DECLARE_METATYPE(core::IndustrialBusFrameData)
Q_DECLARE_METATYPE(core::AudioStatusData)
Q_DECLARE_METATYPE(core::AudioControlCommandData)
Q_DECLARE_METATYPE(core::CameraFrameMetaData)
Q_DECLARE_METATYPE(core::LogLevel)
Q_DECLARE_METATYPE(core::DataSourceMode)
