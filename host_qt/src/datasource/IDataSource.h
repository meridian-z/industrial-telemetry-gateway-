#pragma once

#include "TelemetryTypes.h"

#include <QImage>
#include <QObject>
#include <QString>

namespace datasource {

class IDataSource : public QObject {
    Q_OBJECT

public:
    explicit IDataSource(QObject* parent = nullptr)
        : QObject(parent) {}

    ~IDataSource() override = default;

    [[nodiscard]] virtual core::DataSourceMode mode() const = 0;
    [[nodiscard]] virtual bool isConnected() const = 0;

public slots:
    virtual bool connectToEndpoint(const QString& host, quint16 port) = 0;
    virtual void disconnectFromEndpoint() = 0;
    virtual void sendAudioCommand(const core::AudioControlCommandData& command) = 0;
    virtual void sendBusFrameCommand(const core::IndustrialBusFrameData& frame) = 0;

signals:
    void connectionStateChanged(bool connected, const QString& detail);
    void heartbeatReceived(const core::NodeHeartbeatData& heartbeat);
    void imuAttitudeReceived(const core::ImuAttitudeData& attitude);
    void ultrasonicReceived(const core::UltrasonicAlertData& alert);
    void busFrameReceived(const core::IndustrialBusFrameData& frame);
    void audioStatusReceived(const core::AudioStatusData& status);
    void cameraFrameReceived(const QImage& frame, const core::CameraFrameMetaData& meta);
    void logGenerated(core::LogLevel level, const QString& source, const QString& message);
};

} // namespace datasource
