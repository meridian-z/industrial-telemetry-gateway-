#include "GatewayDataSource.h"

#include <QDateTime>
#include <array>

namespace datasource {

GatewayDataSource::GatewayDataSource(QObject* parent)
    : IDataSource(parent) {}

core::DataSourceMode GatewayDataSource::mode() const {
    return core::DataSourceMode::LiveGateway;
}

bool GatewayDataSource::isConnected() const {
    return connected_;
}

QString GatewayDataSource::host() const {
    return host_;
}

quint16 GatewayDataSource::port() const {
    return port_;
}

bool GatewayDataSource::connectToEndpoint(const QString& host, quint16 port) {
    host_ = host.isEmpty() ? QStringLiteral("127.0.0.1") : host;
    port_ = port;
    connected_ = false;

    emit logGenerated(
        core::LogLevel::Warn,
        QStringLiteral("GATEWAY"),
        QStringLiteral("实机网关客户端 (GatewayDataSource) 当前为阶段二预留空壳，目标 %1:%2 待阶段三接入 Go 网关 TCP/gRPC")
            .arg(host_)
            .arg(port_));
    emit connectionStateChanged(
        false,
        QStringLiteral("实机网关未接入 (预留占位 %1:%2)").arg(host_).arg(port_));
    return false;
}

void GatewayDataSource::disconnectFromEndpoint() {
    connected_ = false;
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

    emit connectionStateChanged(false, QStringLiteral("实机网关已断开"));
    emit logGenerated(
        core::LogLevel::Info,
        QStringLiteral("GATEWAY"),
        QStringLiteral("实机网关数据源已断开"));
}

void GatewayDataSource::sendAudioCommand(const core::AudioControlCommandData& command) {
    emit logGenerated(
        core::LogLevel::Warn,
        QStringLiteral("GATEWAY"),
        QStringLiteral("未连接到实机网关，忽略音频下发指令: action=%1")
            .arg(core::audioActionName(command.action)));
}

void GatewayDataSource::sendBusFrameCommand(const core::IndustrialBusFrameData& frame) {
    emit logGenerated(
        core::LogLevel::Warn,
        QStringLiteral("GATEWAY"),
        QStringLiteral("未连接到实机网关，忽略总线帧下发指令: %1 id=0x%2")
            .arg(core::busProtocolShortName(frame.protocol))
            .arg(frame.addrOrCanId, 0, 16));
}

} // namespace datasource
