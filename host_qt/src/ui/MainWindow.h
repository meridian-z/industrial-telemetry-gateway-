#pragma once

#include "TelemetryTypes.h"

#include <QElapsedTimer>
#include <QMainWindow>
#include <QTimer>
#include <cstdint>

class QLabel;

namespace datasource {
class IDataSource;
class MockDataSource;
class GatewayDataSource;
} // namespace datasource

namespace ui {

class TopControlBar;
class VideoMonitorCard;
class AttitudeMonitorCard;
class UltrasonicMonitorCard;
class BusMonitorWidget;
class AudioInteractionWidget;
class SystemLogWidget;

// 上位机主窗口：组装纯代码布局仪表盘，并通过 IDataSource 抽象层解耦仿真/实机数据源
class MainWindow final : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(QWidget* parent = nullptr);
    ~MainWindow() override;

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private slots:
    void onConnectRequested(const QString& host, quint16 port);
    void onDisconnectRequested();
    void onModeChanged(core::DataSourceMode mode);
    void onConnectionStateChanged(bool connected, const QString& detail);
    void onAudioCommandRequested(const core::AudioControlCommandData& command);
    void onStatusBarRefreshTick();

private:
    void buildUi();
    void buildStatusBar();
    void attachDataSource(datasource::IDataSource* source);
    void switchDataSource(core::DataSourceMode mode);
    void recordTelemetryFrame();

    // 多态数据源层（UI 仅通过 IDataSource* 交互，不依赖具体实现）
    datasource::MockDataSource* mockSource_{nullptr};
    datasource::GatewayDataSource* gatewaySource_{nullptr};
    datasource::IDataSource* activeSource_{nullptr};

    // 纯代码构建的 Qt6 Widgets 仪表盘分区组件
    TopControlBar* topBar_{nullptr};
    VideoMonitorCard* videoCard_{nullptr};
    AttitudeMonitorCard* attitudeCard_{nullptr};
    UltrasonicMonitorCard* ultrasonicCard_{nullptr};
    BusMonitorWidget* busMonitor_{nullptr};
    AudioInteractionWidget* audioWidget_{nullptr};
    SystemLogWidget* logWidget_{nullptr};

    // 底部状态栏指标标签与 UI 帧率统计
    QLabel* modeStatusLabel_{nullptr};
    QLabel* connectionStatusLabel_{nullptr};
    QLabel* totalFramesLabel_{nullptr};
    QLabel* uiRefreshLabel_{nullptr};

    QTimer statusTimer_;
    QElapsedTimer uiFpsClock_;
    std::uint64_t totalFramesReceived_{0};
    int paintTicksInWindow_{0};
    double uiRefreshHz_{0.0};
};

} // namespace ui
