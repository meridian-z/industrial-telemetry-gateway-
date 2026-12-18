#pragma once

#include "IDataSource.h"

#include <QElapsedTimer>
#include <QTimer>
#include <cstdint>

namespace datasource {

class MockDataSource final : public IDataSource {
    Q_OBJECT

public:
    explicit MockDataSource(QObject* parent = nullptr);
    ~MockDataSource() override = default;

    [[nodiscard]] core::DataSourceMode mode() const override;
    [[nodiscard]] bool isConnected() const override;

public slots:
    bool connectToEndpoint(const QString& host, quint16 port) override;
    void disconnectFromEndpoint() override;
    void sendAudioCommand(const core::AudioControlCommandData& command) override;
    void sendBusFrameCommand(const core::IndustrialBusFrameData& frame) override;

private slots:
    void onHeartbeatTick();
    void onImuTick();
    void onUltrasonicTick();
    void onBusFrameTick();
    void onAudioTick();
    void onCameraTick();

private:
    QImage renderMockCameraFrame(std::uint32_t frameId, double elapsedSec) const;
    void emitAllNodesOffline();

    QTimer heartbeatTimer_;
    QTimer imuTimer_;
    QTimer ultrasonicTimer_;
    QTimer busTimer_;
    QTimer audioTimer_;
    QTimer cameraTimer_;
    QElapsedTimer clock_;

    bool connected_{false};
    QString endpointHost_{QStringLiteral("127.0.0.1")};
    quint16 endpointPort_{9000};

    std::uint32_t uptimeSec_{0};
    std::uint32_t cameraFrameId_{0};
    std::uint32_t busTickCounter_{0};
    core::AlarmLevel lastUltrasonicLevel_{core::AlarmLevel::Normal};

    // Simulated MAX98357A speaker state
    core::SpeakerState speakerState_{core::SpeakerState::Idle};
    std::uint8_t speakerVolumePct_{72};
    std::uint8_t activeClipId_{0};
    qint64 speakerToneUntilMs_{0};
};

} // namespace datasource
