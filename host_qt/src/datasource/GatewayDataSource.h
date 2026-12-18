#pragma once

#include "IDataSource.h"

namespace datasource {

/**
 * @brief Stub implementation reserved for Stage 3 Go Gateway (TCP / gRPC)
 * integration.
 *
 * Implements the exact same IDataSource contract as MockDataSource so
 * MainWindow and all visualization widgets switch between Mock and Live modes
 * with zero UI changes.
 */
class GatewayDataSource final : public IDataSource {
  Q_OBJECT

public:
  explicit GatewayDataSource(QObject *parent = nullptr);
  ~GatewayDataSource() override = default;

  [[nodiscard]] core::DataSourceMode mode() const override;
  [[nodiscard]] bool isConnected() const override;

  [[nodiscard]] QString host() const;
  [[nodiscard]] quint16 port() const;

public slots:
  bool connectToEndpoint(const QString &host, quint16 port) override;
  void disconnectFromEndpoint() override;
  void sendAudioCommand(const core::AudioControlCommandData &command) override;
  void sendBusFrameCommand(const core::IndustrialBusFrameData &frame) override;

private:
  bool connected_{false};
  QString host_{QStringLiteral("127.0.0.1")};
  quint16 port_{9000};
};

} // namespace datasource
