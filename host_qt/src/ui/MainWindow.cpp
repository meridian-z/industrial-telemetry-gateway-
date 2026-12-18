#include "MainWindow.h"

#include "AttitudeIndicatorWidget.h"
#include "AudioInteractionWidget.h"
#include "BusMonitorWidget.h"
#include "GatewayDataSource.h"
#include "IDataSource.h"
#include "MockDataSource.h"
#include "SystemLogWidget.h"
#include "TopControlBar.h"
#include "UltrasonicRadarWidget.h"
#include "VideoCanvasWidget.h"

#include <QEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QLocale>
#include <QSplitter>
#include <QStatusBar>
#include <QVBoxLayout>
#include <QWidget>

namespace ui {

MainWindow::MainWindow(QWidget* parent)
    : QMainWindow(parent) {
    setWindowTitle(QStringLiteral("多协议工业边缘遥测网关上位机 · Industrial Edge Telemetry Host"));
    setMinimumSize(1160, 720);
    resize(1460, 900);

    mockSource_ = new datasource::MockDataSource(this);
    gatewaySource_ = new datasource::GatewayDataSource(this);

    buildUi();
    buildStatusBar();

    // 监听视频画布的 Paint 事件以统计实时 UI 刷新率
    uiFpsClock_.start();
    videoCard_->canvas()->installEventFilter(this);

    // 每 500ms 刷新一次底部状态栏的收帧数与 FPS
    statusTimer_.setInterval(500);
    connect(&statusTimer_, &QTimer::timeout, this, &MainWindow::onStatusBarRefreshTick);
    statusTimer_.start();

    // 默认以仿真模式启动，便于无硬件环境下直接联调 UI
    switchDataSource(core::DataSourceMode::Mock);
    onConnectRequested(topBar_->gatewayHost(), topBar_->gatewayPort());
}

MainWindow::~MainWindow() {
    if (activeSource_ != nullptr && activeSource_->isConnected()) {
        activeSource_->disconnectFromEndpoint();
    }
}

void MainWindow::buildUi() {
    auto* central = new QWidget(this);
    auto* rootLayout = new QVBoxLayout(central);
    rootLayout->setContentsMargins(0, 0, 0, 0);
    rootLayout->setSpacing(0);

    // 1. 顶部网关连接与节点在线状态栏
    topBar_ = new TopControlBar(central);
    rootLayout->addWidget(topBar_);

    // 2. 主垂直分割器：上方为双栏监控区，下方为系统事件日志
    auto* verticalSplitter = new QSplitter(Qt::Vertical, central);
    verticalSplitter->setChildrenCollapsible(false);

    // 上方水平分割器：左栏（视觉 + 姿态/超声），右栏（工业总线 + 双向音频）
    auto* workspaceContainer = new QWidget(verticalSplitter);
    auto* workspaceLayout = new QVBoxLayout(workspaceContainer);
    workspaceLayout->setContentsMargins(10, 10, 10, 6);
    workspaceLayout->setSpacing(0);

    auto* horizontalSplitter = new QSplitter(Qt::Horizontal, workspaceContainer);
    horizontalSplitter->setChildrenCollapsible(false);

    // 左栏：GC2640 视频画布 + 下方并排的 MPU6050 姿态仪与 RCWL-1605 超声雷达
    auto* leftColumn = new QWidget(horizontalSplitter);
    auto* leftLayout = new QVBoxLayout(leftColumn);
    leftLayout->setContentsMargins(0, 0, 4, 0);
    leftLayout->setSpacing(10);

    videoCard_ = new VideoMonitorCard(leftColumn);
    leftLayout->addWidget(videoCard_, 5);

    auto* spatialRow = new QHBoxLayout();
    spatialRow->setSpacing(10);
    attitudeCard_ = new AttitudeMonitorCard(leftColumn);
    ultrasonicCard_ = new UltrasonicMonitorCard(leftColumn);
    spatialRow->addWidget(attitudeCard_, 1);
    spatialRow->addWidget(ultrasonicCard_, 1);
    leftLayout->addLayout(spatialRow, 4);

    // 右栏：RS-485/CAN 工业总线报文监视器 + INMP441/MAX98357A 声学交互卡片
    auto* rightColumn = new QWidget(horizontalSplitter);
    auto* rightLayout = new QVBoxLayout(rightColumn);
    rightLayout->setContentsMargins(4, 0, 0, 0);
    rightLayout->setSpacing(10);

    busMonitor_ = new BusMonitorWidget(rightColumn);
    audioWidget_ = new AudioInteractionWidget(rightColumn);
    rightLayout->addWidget(busMonitor_, 6);
    rightLayout->addWidget(audioWidget_, 3);

    horizontalSplitter->addWidget(leftColumn);
    horizontalSplitter->addWidget(rightColumn);
    horizontalSplitter->setStretchFactor(0, 48);
    horizontalSplitter->setStretchFactor(1, 52);

    workspaceLayout->addWidget(horizontalSplitter);

    // 底部系统事件与控制日志区
    auto* logContainer = new QWidget(verticalSplitter);
    auto* logLayout = new QVBoxLayout(logContainer);
    logLayout->setContentsMargins(10, 4, 10, 8);
    logLayout->setSpacing(0);
    logWidget_ = new SystemLogWidget(logContainer);
    logWidget_->setMinimumHeight(130);
    logLayout->addWidget(logWidget_);

    verticalSplitter->addWidget(workspaceContainer);
    verticalSplitter->addWidget(logContainer);
    verticalSplitter->setStretchFactor(0, 78);
    verticalSplitter->setStretchFactor(1, 22);
    verticalSplitter->setSizes({660, 170});

    rootLayout->addWidget(verticalSplitter, 1);
    setCentralWidget(central);

    // 绑定界面控制事件（连接/断开、数据源切换、音频下行控制）
    connect(topBar_, &TopControlBar::connectRequested, this, &MainWindow::onConnectRequested);
    connect(topBar_, &TopControlBar::disconnectRequested, this, &MainWindow::onDisconnectRequested);
    connect(topBar_, &TopControlBar::modeChanged, this, &MainWindow::onModeChanged);
    connect(audioWidget_, &AudioInteractionWidget::audioCommandRequested, this, &MainWindow::onAudioCommandRequested);
}

void MainWindow::buildStatusBar() {
    auto* bar = statusBar();
    bar->setSizeGripEnabled(true);

    modeStatusLabel_ = new QLabel(QStringLiteral("模式: 仿真模式 (Mock)"), this);
    connectionStatusLabel_ = new QLabel(QStringLiteral("链路: 未连接"), this);
    totalFramesLabel_ = new QLabel(QStringLiteral("累计收帧: 0"), this);
    uiRefreshLabel_ = new QLabel(QStringLiteral("UI 刷新率: --.- FPS"), this);

    for (auto* lbl : {modeStatusLabel_, connectionStatusLabel_, totalFramesLabel_, uiRefreshLabel_}) {
        lbl->setContentsMargins(8, 0, 8, 0);
    }

    bar->addWidget(modeStatusLabel_);
    bar->addWidget(connectionStatusLabel_, 1);
    bar->addPermanentWidget(totalFramesLabel_);
    bar->addPermanentWidget(uiRefreshLabel_);
}

// 解绑旧数据源并重新绑定新数据源的所有遥测与状态信号
void MainWindow::attachDataSource(datasource::IDataSource* source) {
    if (activeSource_ != nullptr) {
        disconnect(activeSource_, nullptr, this, nullptr);
        disconnect(activeSource_, nullptr, topBar_, nullptr);
        disconnect(activeSource_, nullptr, videoCard_, nullptr);
        disconnect(activeSource_, nullptr, attitudeCard_, nullptr);
        disconnect(activeSource_, nullptr, ultrasonicCard_, nullptr);
        disconnect(activeSource_, nullptr, busMonitor_, nullptr);
        disconnect(activeSource_, nullptr, audioWidget_, nullptr);
        disconnect(activeSource_, nullptr, logWidget_, nullptr);
    }

    activeSource_ = source;
    if (activeSource_ == nullptr) {
        return;
    }

    connect(activeSource_, &datasource::IDataSource::connectionStateChanged,
            this, &MainWindow::onConnectionStateChanged);
    connect(activeSource_, &datasource::IDataSource::logGenerated,
            logWidget_, &SystemLogWidget::appendLog);

    connect(activeSource_, &datasource::IDataSource::heartbeatReceived,
            this, [this](const core::NodeHeartbeatData& hb) {
                topBar_->updateNodeHeartbeat(hb);
                recordTelemetryFrame();
            });
    connect(activeSource_, &datasource::IDataSource::imuAttitudeReceived,
            this, [this](const core::ImuAttitudeData& imu) {
                attitudeCard_->updateAttitude(imu);
                recordTelemetryFrame();
            });
    connect(activeSource_, &datasource::IDataSource::ultrasonicReceived,
            this, [this](const core::UltrasonicAlertData& alert) {
                ultrasonicCard_->updateUltrasonic(alert);
                recordTelemetryFrame();
            });
    connect(activeSource_, &datasource::IDataSource::busFrameReceived,
            this, [this](const core::IndustrialBusFrameData& frame) {
                busMonitor_->onBusFrameReceived(frame);
                recordTelemetryFrame();
            });
    connect(activeSource_, &datasource::IDataSource::audioStatusReceived,
            this, [this](const core::AudioStatusData& status) {
                audioWidget_->updateAudioStatus(status);
                recordTelemetryFrame();
            });
    connect(activeSource_, &datasource::IDataSource::cameraFrameReceived,
            this, [this](const QImage& frame, const core::CameraFrameMetaData& meta) {
                videoCard_->onCameraFrame(frame, meta);
                recordTelemetryFrame();
            });
}

// 切换数据源前先断开当前链路并重置各面板的实时显示状态
void MainWindow::switchDataSource(core::DataSourceMode mode) {
    if (activeSource_ != nullptr && activeSource_->isConnected()) {
        activeSource_->disconnectFromEndpoint();
    }

    topBar_->resetAllNodesOffline();
    videoCard_->clearStream();
    audioWidget_->resetDisplay();

    if (mode == core::DataSourceMode::LiveGateway) {
        attachDataSource(gatewaySource_);
        topBar_->setSelectedMode(core::DataSourceMode::LiveGateway);
        videoCard_->setSourceLabel(QStringLiteral("LIVE"));
        modeStatusLabel_->setText(QStringLiteral("模式: 实机网关 (Live)"));
        logWidget_->appendLog(
            core::LogLevel::Info,
            QStringLiteral("SYSTEM"),
            QStringLiteral("已切换至实机网关数据源 (GatewayDataSource)，请点击「连接」接入 Go 网关"));
    } else {
        attachDataSource(mockSource_);
        topBar_->setSelectedMode(core::DataSourceMode::Mock);
        videoCard_->setSourceLabel(QStringLiteral("MOCK"));
        modeStatusLabel_->setText(QStringLiteral("模式: 仿真模式 (Mock)"));
        logWidget_->appendLog(
            core::LogLevel::Info,
            QStringLiteral("SYSTEM"),
            QStringLiteral("已切换至仿真数据源 (MockDataSource)"));
    }

    topBar_->setConnectedState(activeSource_ != nullptr && activeSource_->isConnected());
}

void MainWindow::recordTelemetryFrame() {
    ++totalFramesReceived_;
}

// 拦截视频画布重绘事件，用于按时间窗估算界面刷新帧率
bool MainWindow::eventFilter(QObject* watched, QEvent* event) {
    if (watched == videoCard_->canvas() && event->type() == QEvent::Paint) {
        ++paintTicksInWindow_;
    }
    return QMainWindow::eventFilter(watched, event);
}

void MainWindow::onConnectRequested(const QString& host, quint16 port) {
    if (activeSource_ != nullptr) {
        activeSource_->connectToEndpoint(host, port);
    }
}

void MainWindow::onDisconnectRequested() {
    if (activeSource_ != nullptr) {
        activeSource_->disconnectFromEndpoint();
    }
    videoCard_->clearStream();
    audioWidget_->resetDisplay();
}

void MainWindow::onModeChanged(core::DataSourceMode mode) {
    switchDataSource(mode);
    if (mode == core::DataSourceMode::Mock) {
        onConnectRequested(topBar_->gatewayHost(), topBar_->gatewayPort());
    }
}

void MainWindow::onConnectionStateChanged(bool connected, const QString& detail) {
    topBar_->setConnectedState(connected);
    connectionStatusLabel_->setText(QStringLiteral("链路: %1").arg(detail));
    if (!connected) {
        topBar_->resetAllNodesOffline();
    }
}

void MainWindow::onAudioCommandRequested(const core::AudioControlCommandData& command) {
    if (activeSource_ != nullptr) {
        activeSource_->sendAudioCommand(command);
    }
}

void MainWindow::onStatusBarRefreshTick() {
    const qint64 elapsedMs = uiFpsClock_.elapsed();
    if (elapsedMs >= 500) {
        uiRefreshHz_ = static_cast<double>(paintTicksInWindow_) * 1000.0 / static_cast<double>(elapsedMs);
        paintTicksInWindow_ = 0;
        uiFpsClock_.restart();
    }

    const QLocale locale(QLocale::English);
    totalFramesLabel_->setText(QStringLiteral("累计收帧: %1").arg(locale.toString(totalFramesReceived_)));
    uiRefreshLabel_->setText(QStringLiteral("UI 刷新率: %1 FPS").arg(uiRefreshHz_, 4, 'f', 1));
}

} // namespace ui
