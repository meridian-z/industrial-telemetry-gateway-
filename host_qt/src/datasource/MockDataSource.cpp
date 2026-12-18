#include "MockDataSource.h"

#include <QDateTime>
#include <QLinearGradient>
#include <QPainter>
#include <QPen>
#include <QRandomGenerator>
#include <algorithm>
#include <array>
#include <cmath>

namespace datasource {

namespace {

constexpr double kPi = 3.14159265358979323846;

QString formatHexBytes(const QByteArray& bytes) {
    QStringList parts;
    parts.reserve(bytes.size());
    for (const char ch : bytes) {
        const auto byteVal = static_cast<unsigned int>(static_cast<std::uint8_t>(ch));
        parts.append(QStringLiteral("%1").arg(byteVal, 2, 16, QLatin1Char('0')).toUpper());
    }
    return parts.join(QLatin1Char(' '));
}

} // namespace

MockDataSource::MockDataSource(QObject* parent)
    : IDataSource(parent) {
    heartbeatTimer_.setInterval(1000);
    imuTimer_.setInterval(33);        // ~30 Hz
    ultrasonicTimer_.setInterval(125); // 8 Hz
    busTimer_.setInterval(140);        // ~7 Hz
    audioTimer_.setInterval(50);       // 20 Hz
    cameraTimer_.setInterval(66);      // ~15 FPS

    connect(&heartbeatTimer_, &QTimer::timeout, this, &MockDataSource::onHeartbeatTick);
    connect(&imuTimer_, &QTimer::timeout, this, &MockDataSource::onImuTick);
    connect(&ultrasonicTimer_, &QTimer::timeout, this, &MockDataSource::onUltrasonicTick);
    connect(&busTimer_, &QTimer::timeout, this, &MockDataSource::onBusFrameTick);
    connect(&audioTimer_, &QTimer::timeout, this, &MockDataSource::onAudioTick);
    connect(&cameraTimer_, &QTimer::timeout, this, &MockDataSource::onCameraTick);
}

core::DataSourceMode MockDataSource::mode() const {
    return core::DataSourceMode::Mock;
}

bool MockDataSource::isConnected() const {
    return connected_;
}

bool MockDataSource::connectToEndpoint(const QString& host, quint16 port) {
    endpointHost_ = host.isEmpty() ? QStringLiteral("127.0.0.1") : host;
    endpointPort_ = port;

    if (connected_) {
        return true;
    }

    connected_ = true;
    clock_.restart();
    lastUltrasonicLevel_ = core::AlarmLevel::Normal;

    heartbeatTimer_.start();
    imuTimer_.start();
    ultrasonicTimer_.start();
    busTimer_.start();
    audioTimer_.start();
    cameraTimer_.start();

    emit connectionStateChanged(
        true,
        QStringLiteral("仿真引擎已启动 (目标地址占位 %1:%2)").arg(endpointHost_).arg(endpointPort_));
    emit logGenerated(
        core::LogLevel::Info,
        QStringLiteral("MOCK"),
        QStringLiteral("仿真数据源已连接，正在生成 ESP32-CAM / ESP32-Sensor / STM32-Bus 实时遥测流"));

    // Emit initial snapshot immediately so UI populates without waiting a full timer cycle
    onHeartbeatTick();
    onImuTick();
    onUltrasonicTick();
    onAudioTick();
    onCameraTick();
    return true;
}

void MockDataSource::disconnectFromEndpoint() {
    if (!connected_) {
        return;
    }

    connected_ = false;
    heartbeatTimer_.stop();
    imuTimer_.stop();
    ultrasonicTimer_.stop();
    busTimer_.stop();
    audioTimer_.stop();
    cameraTimer_.stop();

    emitAllNodesOffline();
    emit connectionStateChanged(false, QStringLiteral("仿真引擎已停止"));
    emit logGenerated(
        core::LogLevel::Info,
        QStringLiteral("MOCK"),
        QStringLiteral("仿真数据源已断开"));
}

void MockDataSource::sendAudioCommand(const core::AudioControlCommandData& command) {
    const qint64 nowMs = QDateTime::currentMSecsSinceEpoch();

    if (command.volumePct <= 100U) {
        speakerVolumePct_ = command.volumePct;
    }

    switch (command.action) {
        case core::AudioAction::PlayAlarmTone:
            speakerState_ = core::SpeakerState::PlayingTone;
            activeClipId_ = 0;
            speakerToneUntilMs_ = (command.durationMs > 0U)
                ? (nowMs + static_cast<qint64>(command.durationMs))
                : (nowMs + 5000);
            emit logGenerated(
                core::LogLevel::Warn,
                QStringLiteral("AUDIO-TX"),
                QStringLiteral("[模拟下发 -> NODE_B MAX98357A] action=%1 freq=%2Hz duration=%3ms vol=%4%% priority=%5")
                    .arg(core::audioActionName(command.action))
                    .arg(command.toneFreqHz)
                    .arg(command.durationMs)
                    .arg(speakerVolumePct_)
                    .arg(command.highInterrupt ? QStringLiteral("HIGH") : QStringLiteral("NORMAL")));
            break;

        case core::AudioAction::PlayPresetClip:
            speakerState_ = core::SpeakerState::PlayingClip;
            activeClipId_ = static_cast<std::uint8_t>(command.clipId & 0xFFU);
            speakerToneUntilMs_ = nowMs + 3000;
            emit logGenerated(
                core::LogLevel::Info,
                QStringLiteral("AUDIO-TX"),
                QStringLiteral("[模拟下发 -> NODE_B MAX98357A] action=%1 clip_id=%2 vol=%3%%")
                    .arg(core::audioActionName(command.action))
                    .arg(command.clipId)
                    .arg(speakerVolumePct_));
            break;

        case core::AudioAction::SetVolume:
            if (speakerState_ == core::SpeakerState::Muted && speakerVolumePct_ > 0U) {
                speakerState_ = core::SpeakerState::Idle;
            }
            emit logGenerated(
                core::LogLevel::Info,
                QStringLiteral("AUDIO-TX"),
                QStringLiteral("[模拟下发 -> NODE_B MAX98357A] action=SET_VOLUME volume=%1%%")
                    .arg(speakerVolumePct_));
            break;

        case core::AudioAction::Mute:
            speakerState_ = core::SpeakerState::Muted;
            speakerToneUntilMs_ = 0;
            emit logGenerated(
                core::LogLevel::Info,
                QStringLiteral("AUDIO-TX"),
                QStringLiteral("[模拟下发 -> NODE_B MAX98357A] action=MUTE 功放已静音"));
            break;

        case core::AudioAction::Unmute:
            speakerState_ = core::SpeakerState::Idle;
            emit logGenerated(
                core::LogLevel::Info,
                QStringLiteral("AUDIO-TX"),
                QStringLiteral("[模拟下发 -> NODE_B MAX98357A] action=UNMUTE 功放恢复音量 %1%%")
                    .arg(speakerVolumePct_));
            break;

        case core::AudioAction::Stop:
        default:
            speakerState_ = core::SpeakerState::Idle;
            activeClipId_ = 0;
            speakerToneUntilMs_ = 0;
            emit logGenerated(
                core::LogLevel::Info,
                QStringLiteral("AUDIO-TX"),
                QStringLiteral("[模拟下发 -> NODE_B MAX98357A] action=STOP"));
            break;
    }

    if (connected_) {
        onAudioTick();
    }
}

void MockDataSource::sendBusFrameCommand(const core::IndustrialBusFrameData& frame) {
    core::IndustrialBusFrameData echoed = frame;
    echoed.direction = core::BusDirection::Tx;
    echoed.timestampMs = static_cast<std::uint64_t>(QDateTime::currentMSecsSinceEpoch());
    echoed.busTimestampUs = static_cast<std::uint32_t>(clock_.nsecsElapsed() / 1000);

    emit busFrameReceived(echoed);
    emit logGenerated(
        core::LogLevel::Info,
        QStringLiteral("BUS-TX"),
        QStringLiteral("[模拟下发 -> NODE_C STM32] %1 id=0x%2 payload=[%3]")
            .arg(core::busProtocolShortName(echoed.protocol))
            .arg(echoed.addrOrCanId, 0, 16)
            .arg(echoed.payloadHex));
}

void MockDataSource::onHeartbeatTick() {
    ++uptimeSec_;
    const auto nowMs = static_cast<std::uint64_t>(QDateTime::currentMSecsSinceEpoch());
    auto* rng = QRandomGenerator::global();

    core::NodeHeartbeatData cam;
    cam.nodeId = 0x01;
    cam.kind = core::NodeKind::Cam;
    cam.status = core::NodeStatus::Online;
    cam.uptimeSec = uptimeSec_;
    cam.rssiDbm = static_cast<std::int8_t>(-56 + rng->bounded(-4, 5));
    cam.freeHeapBytes = 245760U + static_cast<std::uint32_t>(rng->bounded(-4096, 4096));
    cam.cpuTempC = 44.2f + static_cast<float>(rng->bounded(-12, 13)) * 0.1f;
    cam.fwVersion = QStringLiteral("0.1.0-mock");
    cam.timestampMs = nowMs;
    emit heartbeatReceived(cam);

    core::NodeHeartbeatData sensor;
    sensor.nodeId = 0x02;
    sensor.kind = core::NodeKind::SensorAudio;
    sensor.status = core::NodeStatus::Online;
    sensor.uptimeSec = uptimeSec_;
    sensor.rssiDbm = static_cast<std::int8_t>(-51 + rng->bounded(-3, 4));
    sensor.freeHeapBytes = 192512U + static_cast<std::uint32_t>(rng->bounded(-2048, 2048));
    sensor.cpuTempC = 39.6f + static_cast<float>(rng->bounded(-10, 11)) * 0.1f;
    sensor.fwVersion = QStringLiteral("0.1.0-mock");
    sensor.timestampMs = nowMs;
    emit heartbeatReceived(sensor);

    core::NodeHeartbeatData bus;
    bus.nodeId = 0x03;
    bus.kind = core::NodeKind::Bus;
    bus.status = core::NodeStatus::Online;
    bus.uptimeSec = uptimeSec_;
    bus.rssiDbm = -127; // Wired UART / USB-CDC link
    bus.freeHeapBytes = 11264U;
    bus.cpuTempC = 36.1f + static_cast<float>(rng->bounded(-6, 7)) * 0.1f;
    bus.fwVersion = QStringLiteral("0.1.0-mock");
    bus.timestampMs = nowMs;
    emit heartbeatReceived(bus);
}

void MockDataSource::onImuTick() {
    const double t = static_cast<double>(clock_.elapsed()) * 0.001;
    auto* rng = QRandomGenerator::global();
    const auto jitter = [rng](double amp) {
        return (rng->generateDouble() * 2.0 - 1.0) * amp;
    };

    const double rollDeg = 24.0 * std::sin(t * 0.85) + 6.5 * std::sin(t * 2.1) + jitter(0.15);
    const double pitchDeg = 16.0 * std::sin(t * 0.55 + 0.7) + 3.5 * std::cos(t * 1.7) + jitter(0.12);
    const double yawDeg = std::fmod(180.0 + t * 14.0 + 18.0 * std::sin(t * 0.35), 360.0);

    const double rollRad = rollDeg * kPi / 180.0;
    const double pitchRad = pitchDeg * kPi / 180.0;

    core::ImuAttitudeData imu;
    imu.rollDeg = static_cast<float>(rollDeg);
    imu.pitchDeg = static_cast<float>(pitchDeg);
    imu.yawDeg = static_cast<float>(yawDeg < 0.0 ? yawDeg + 360.0 : yawDeg);
    imu.accelXG = static_cast<float>(-std::sin(pitchRad) + jitter(0.012));
    imu.accelYG = static_cast<float>(std::cos(pitchRad) * std::sin(rollRad) + jitter(0.012));
    imu.accelZG = static_cast<float>(std::cos(pitchRad) * std::cos(rollRad) + jitter(0.015));
    imu.gyroXDps = static_cast<float>(24.0 * 0.85 * std::cos(t * 0.85) + jitter(0.5));
    imu.gyroYDps = static_cast<float>(16.0 * 0.55 * std::cos(t * 0.55 + 0.7) + jitter(0.4));
    imu.gyroZDps = static_cast<float>(14.0 + 6.3 * std::cos(t * 0.35) + jitter(0.3));
    imu.chipTempC = 34.5f + static_cast<float>(0.6 * std::sin(t * 0.1));
    imu.sampleRateHz = 30;
    imu.calibrated = true;
    imu.timestampMs = static_cast<std::uint64_t>(QDateTime::currentMSecsSinceEpoch());

    emit imuAttitudeReceived(imu);
}

void MockDataSource::onUltrasonicTick() {
    const double t = static_cast<double>(clock_.elapsed()) * 0.001;
    auto* rng = QRandomGenerator::global();

    // Base wave oscillates between 45cm and 135cm; every ~14s dips down to ~18cm for proximity alarm demo
    const double cycle = std::fmod(t, 14.0);
    double distanceCm = 88.0 + 42.0 * std::sin(t * 0.75) + (rng->generateDouble() - 0.5) * 2.4;
    if (cycle > 8.5 && cycle < 12.0) {
        const double phase = (cycle - 8.5) / 3.5; // 0..1
        const double dip = std::sin(phase * kPi);
        distanceCm = 62.0 - 44.5 * dip + (rng->generateDouble() - 0.5) * 1.4;
    }
    distanceCm = std::clamp(distanceCm, 8.0, 180.0);

    core::UltrasonicAlertData alert;
    alert.sensorId = 0;
    alert.distanceCm = static_cast<float>(distanceCm);
    alert.valid = true;
    alert.thresholdWarnCm = 60.0f;
    alert.thresholdCritCm = 30.0f;
    alert.timestampMs = static_cast<std::uint64_t>(QDateTime::currentMSecsSinceEpoch());

    if (alert.distanceCm < alert.thresholdCritCm) {
        alert.alarmLevel = core::AlarmLevel::Critical;
    } else if (alert.distanceCm < alert.thresholdWarnCm) {
        alert.alarmLevel = core::AlarmLevel::Warning;
    } else {
        alert.alarmLevel = core::AlarmLevel::Normal;
    }

    if (alert.alarmLevel != lastUltrasonicLevel_) {
        if (alert.alarmLevel == core::AlarmLevel::Critical) {
            emit logGenerated(
                core::LogLevel::Error,
                QStringLiteral("ULTRASONIC"),
                QStringLiteral("RCWL-1605 近距严重告警: 当前距离 %1 cm (< %2 cm)")
                    .arg(alert.distanceCm, 0, 'f', 1)
                    .arg(alert.thresholdCritCm, 0, 'f', 0));
        } else if (alert.alarmLevel == core::AlarmLevel::Warning) {
            emit logGenerated(
                core::LogLevel::Warn,
                QStringLiteral("ULTRASONIC"),
                QStringLiteral("RCWL-1605 接近预警: 当前距离 %1 cm (< %2 cm)")
                    .arg(alert.distanceCm, 0, 'f', 1)
                    .arg(alert.thresholdWarnCm, 0, 'f', 0));
        } else if (lastUltrasonicLevel_ == core::AlarmLevel::Critical) {
            emit logGenerated(
                core::LogLevel::Info,
                QStringLiteral("ULTRASONIC"),
                QStringLiteral("RCWL-1605 告警解除，距离恢复至 %1 cm").arg(alert.distanceCm, 0, 'f', 1));
        }
        lastUltrasonicLevel_ = alert.alarmLevel;
    }

    emit ultrasonicReceived(alert);
}

void MockDataSource::onBusFrameTick() {
    ++busTickCounter_;
    auto* rng = QRandomGenerator::global();

    core::IndustrialBusFrameData frame;
    frame.channel = 0;
    frame.timestampMs = static_cast<std::uint64_t>(QDateTime::currentMSecsSinceEpoch());
    frame.busTimestampUs = static_cast<std::uint32_t>(clock_.nsecsElapsed() / 1000);

    const bool isModbus = (rng->bounded(100) < 55);
    if (isModbus) {
        frame.protocol = core::BusProtocol::Rs485ModbusRtu;
        frame.direction = (rng->bounded(100) < 22) ? core::BusDirection::Tx : core::BusDirection::Rx;
        frame.addrOrCanId = static_cast<std::uint32_t>(rng->bounded(1, 5));

        static constexpr std::array<std::uint8_t, 4> kFuncCodes{0x03, 0x04, 0x06, 0x10};
        frame.funcCodeOrDlc = kFuncCodes[static_cast<std::size_t>(rng->bounded(static_cast<int>(kFuncCodes.size())))];
        frame.crcOk = true;
        frame.rawCrc16 = static_cast<std::uint16_t>(rng->bounded(0x1000, 0xFFFF));

        QByteArray pdu;
        if (frame.direction == core::BusDirection::Tx || frame.funcCodeOrDlc == 0x06) {
            pdu.resize(4);
            pdu[0] = static_cast<char>(0x00);
            pdu[1] = static_cast<char>(rng->bounded(0, 16));
            pdu[2] = static_cast<char>(rng->bounded(0, 4));
            pdu[3] = static_cast<char>(rng->bounded(1, 255));
        } else {
            const int regCount = rng->bounded(2, 5);
            const int byteCount = regCount * 2;
            pdu.resize(1 + byteCount);
            pdu[0] = static_cast<char>(byteCount);
            for (int i = 0; i < byteCount; ++i) {
                pdu[1 + i] = static_cast<char>(rng->bounded(0, 256));
            }
        }
        frame.payloadLength = static_cast<std::uint8_t>(pdu.size());
        frame.payloadHex = formatHexBytes(pdu);
    } else {
        const bool isExtended = (rng->bounded(100) < 25);
        frame.protocol = isExtended ? core::BusProtocol::CanExt20B : core::BusProtocol::CanStd20A;
        frame.isExtended = isExtended;
        frame.isRtr = false;
        frame.direction = (rng->bounded(100) < 18) ? core::BusDirection::Tx : core::BusDirection::Rx;

        if (isExtended) {
            static constexpr std::array<std::uint32_t, 3> kExtIds{0x18FF50E5U, 0x18F00400U, 0x0CF00300U};
            frame.addrOrCanId = kExtIds[static_cast<std::size_t>(rng->bounded(static_cast<int>(kExtIds.size())))];
        } else {
            static constexpr std::array<std::uint32_t, 5> kStdIds{0x123U, 0x201U, 0x285U, 0x38AU, 0x410U};
            frame.addrOrCanId = kStdIds[static_cast<std::size_t>(rng->bounded(static_cast<int>(kStdIds.size())))];
        }

        const int dlc = rng->bounded(4, 9); // 4..8 bytes
        frame.funcCodeOrDlc = static_cast<std::uint8_t>(dlc);
        frame.payloadLength = static_cast<std::uint8_t>(dlc);

        QByteArray data(dlc, '\0');
        data[0] = static_cast<char>(busTickCounter_ & 0xFFU);
        for (int i = 1; i < dlc; ++i) {
            data[i] = static_cast<char>(rng->bounded(0, 256));
        }
        frame.payloadHex = formatHexBytes(data);
    }

    emit busFrameReceived(frame);
}

void MockDataSource::onAudioTick() {
    const qint64 nowMs = QDateTime::currentMSecsSinceEpoch();
    const double t = static_cast<double>(clock_.elapsed()) * 0.001;
    auto* rng = QRandomGenerator::global();

    if ((speakerState_ == core::SpeakerState::PlayingTone || speakerState_ == core::SpeakerState::PlayingClip) &&
        speakerToneUntilMs_ > 0 && nowMs >= speakerToneUntilMs_) {
        speakerState_ = core::SpeakerState::Idle;
        activeClipId_ = 0;
        speakerToneUntilMs_ = 0;
    }

    // Dynamic ambient level + speech/mechanical burst envelopes
    const double baseEnv = 0.16 + 0.10 * std::sin(t * 2.3) + 0.06 * std::sin(t * 6.7);
    const double burstGate = std::max(0.0, std::sin(t * 0.9 - 0.5));
    const double burst = (burstGate > 0.72) ? (0.42 * (burstGate - 0.72) / 0.28) : 0.0;
    const double speakerFeedback = (speakerState_ == core::SpeakerState::PlayingTone) ? 0.22 : 0.0;

    const double rms = std::clamp(baseEnv + burst + speakerFeedback + (rng->generateDouble() - 0.5) * 0.09, 0.02, 0.96);
    const double peak = std::clamp(rms + 0.08 + rng->generateDouble() * 0.16, rms, 1.0);
    const double dbfs = 20.0 * std::log10(std::max(rms, 1e-4));
    const double dbSpl = std::clamp(94.0 + dbfs, 34.0, 102.0);

    core::AudioStatusData status;
    status.micDbSpl = static_cast<float>(dbSpl);
    status.micDbfs = static_cast<float>(dbfs);
    status.rmsLevel = static_cast<float>(rms);
    status.peakLevel = static_cast<float>(peak);
    status.sampleRateHz = 16000;
    status.vadActive = (rms > 0.34);
    status.noiseAlarm = (dbSpl > 84.0);
    status.speakerState = speakerState_;
    status.volumePct = speakerVolumePct_;
    status.activeClipId = activeClipId_;
    status.timestampMs = static_cast<std::uint64_t>(nowMs);

    emit audioStatusReceived(status);
}

void MockDataSource::onCameraTick() {
    ++cameraFrameId_;
    const double t = static_cast<double>(clock_.elapsed()) * 0.001;
    const QImage frame = renderMockCameraFrame(cameraFrameId_, t);

    core::CameraFrameMetaData meta;
    meta.streamId = 0;
    meta.frameId = cameraFrameId_;
    meta.width = static_cast<std::uint16_t>(frame.width());
    meta.height = static_cast<std::uint16_t>(frame.height());
    meta.pixelFormat = QStringLiteral("JPEG");
    meta.fps = 15.0f + static_cast<float>(std::sin(t * 0.8) * 0.3);
    meta.targetFps = 15;
    meta.frameSizeBytes = 28400U + static_cast<std::uint32_t>(QRandomGenerator::global()->bounded(0, 6200));
    meta.jpegQuality = 12;
    meta.captureTimestampMs = static_cast<std::uint64_t>(QDateTime::currentMSecsSinceEpoch());

    emit cameraFrameReceived(frame, meta);
}

QImage MockDataSource::renderMockCameraFrame(std::uint32_t frameId, double elapsedSec) const {
    constexpr int kWidth = 640;
    constexpr int kHeight = 360;
    QImage image(kWidth, kHeight, QImage::Format_RGB32);

    QPainter p(&image);
    p.setRenderHint(QPainter::Antialiasing, true);

    // Industrial dark chamber gradient background
    QLinearGradient bg(0, 0, 0, kHeight);
    bg.setColorAt(0.0, QColor(14, 22, 34));
    bg.setColorAt(0.55, QColor(18, 30, 44));
    bg.setColorAt(1.0, QColor(10, 15, 22));
    p.fillRect(image.rect(), bg);

    // Subtle perspective grid floor
    p.setPen(QPen(QColor(0, 209, 255, 28), 1));
    for (int x = 0; x <= kWidth; x += 40) {
        p.drawLine(x, 0, x, kHeight);
    }
    for (int y = 0; y <= kHeight; y += 40) {
        p.drawLine(0, y, kWidth, y);
    }

    // Simulated industrial conveyor belt track
    p.setPen(QPen(QColor(56, 86, 114, 140), 2));
    p.drawLine(40, 275, kWidth - 40, 275);
    p.drawLine(40, 305, kWidth - 40, 305);

    const int beltOffset = static_cast<int>(std::fmod(elapsedSec * 90.0, 40.0));
    for (int x = 40 + beltOffset; x < kWidth - 40; x += 40) {
        p.drawLine(x, 275, x - 14, 305);
    }

    // Moving tracked target object + bounding box (simulating edge visual inspection)
    const double normX = 0.5 + 0.30 * std::sin(elapsedSec * 0.9);
    const double normY = 0.52 + 0.08 * std::cos(elapsedSec * 1.4);
    const int boxW = 92;
    const int boxH = 66;
    const int boxX = static_cast<int>(normX * kWidth) - boxW / 2;
    const int boxY = static_cast<int>(normY * kHeight) - boxH / 2;

    p.setPen(QPen(QColor(0, 209, 255, 210), 2));
    p.setBrush(QColor(0, 140, 180, 45));
    p.drawRoundedRect(QRect(boxX, boxY, boxW, boxH), 4, 4);

    // Inner simulated industrial workpiece silhouette
    p.setPen(QPen(QColor(150, 225, 255, 190), 1.5));
    p.setBrush(QColor(42, 68, 92, 180));
    p.drawRect(QRect(boxX + 14, boxY + 14, boxW - 28, boxH - 28));
    p.setBrush(QColor(0, 209, 255, 210));
    p.drawEllipse(QPoint(boxX + boxW / 2, boxY + boxH / 2), 6, 6);

    p.setPen(QColor(0, 209, 255));
    p.setFont(QFont(QStringLiteral("Consolas"), 9, QFont::Bold));
    p.drawText(boxX, boxY - 6, QStringLiteral("OBJ#01 CONF 0.98 [F:%1]").arg(frameId));

    // Faint signal waveform at bottom of synthetic video frame
    p.setPen(QPen(QColor(34, 197, 94, 110), 1.5));
    QPoint prev(40, 330);
    for (int x = 44; x <= kWidth - 40; x += 6) {
        const double phase = static_cast<double>(x) * 0.035 + elapsedSec * 5.0;
        const int y = 332 + static_cast<int>(10.0 * std::sin(phase) * std::cos(phase * 0.35));
        const QPoint curr(x, y);
        p.drawLine(prev, curr);
        prev = curr;
    }

    p.end();
    return image;
}

void MockDataSource::emitAllNodesOffline() {
    const auto nowMs = static_cast<std::uint64_t>(QDateTime::currentMSecsSinceEpoch());
    const std::array<std::pair<std::uint8_t, core::NodeKind>, 3> nodes{{
        {0x01, core::NodeKind::Cam},
        {0x02, core::NodeKind::SensorAudio},
        {0x03, core::NodeKind::Bus},
    }};
    for (const auto& [id, kind] : nodes) {
        core::NodeHeartbeatData hb;
        hb.nodeId = id;
        hb.kind = kind;
        hb.status = core::NodeStatus::Offline;
        hb.timestampMs = nowMs;
        emit heartbeatReceived(hb);
    }
}

} // namespace datasource
