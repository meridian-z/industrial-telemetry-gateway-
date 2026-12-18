#include "TopControlBar.h"

#include <QButtonGroup>
#include <QFont>
#include <QFontMetrics>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPainter>
#include <QPushButton>
#include <QSpinBox>
#include <QStyle>

namespace ui {

NodeStatusBadge::NodeStatusBadge(const QString& label, QWidget* parent)
    : QWidget(parent),
      label_(label) {
    setMinimumHeight(26);
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    setToolTip(QStringLiteral("%1: OFFLINE").arg(label_));
}

void NodeStatusBadge::setNodeStatus(core::NodeStatus status, const QString& tooltip) {
    status_ = status;
    if (!tooltip.isEmpty()) {
        setToolTip(tooltip);
    } else {
        setToolTip(QStringLiteral("%1: %2").arg(label_, core::nodeStatusText(status_)));
    }
    update();
}

QSize NodeStatusBadge::sizeHint() const {
    const QFont badgeFont(QStringLiteral("Consolas"), 9, QFont::Bold);
    const QFontMetrics fm(badgeFont);
    const int textW = fm.horizontalAdvance(label_);
    return QSize(textW + 32, 26);
}

void NodeStatusBadge::paintEvent(QPaintEvent* /*event*/) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    // 按节点健康状态映射圆点与边框配色（默认离线/故障红）
    QColor dotColor(0xFF, 0x4D, 0x4F);
    QColor borderColor(0x45, 0x26, 0x2B);
    QColor bgColor(0x1E, 0x16, 0x1A);

    switch (status_) {
        case core::NodeStatus::Online:
            dotColor = QColor(0x22, 0xC5, 0x5E);
            borderColor = QColor(0x1F, 0x4D, 0x35);
            bgColor = QColor(0x13, 0x22, 0x1C);
            break;
        case core::NodeStatus::Degraded:
            dotColor = QColor(0xFA, 0xAD, 0x14);
            borderColor = QColor(0x5A, 0x44, 0x18);
            bgColor = QColor(0x24, 0x1F, 0x14);
            break;
        case core::NodeStatus::Fault:
        case core::NodeStatus::Offline:
        default:
            break;
    }

    const QRectF frameRect = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    p.setPen(QPen(borderColor, 1.0));
    p.setBrush(bgColor);
    p.drawRoundedRect(frameRect, 4.0, 4.0);

    // 绘制外层柔光光晕与实心状态圆点
    const QPointF dotCenter(12.0, height() * 0.5);
    QColor haloColor = dotColor;
    haloColor.setAlpha(70);
    p.setPen(Qt::NoPen);
    p.setBrush(haloColor);
    p.drawEllipse(dotCenter, 6.0, 6.0);
    p.setBrush(dotColor);
    p.drawEllipse(dotCenter, 3.6, 3.6);

    p.setPen(QColor(0xDC, 0xE6, 0xF5));
    p.setFont(QFont(QStringLiteral("Consolas"), 9, QFont::Bold));
    const QRectF textRect(22.0, 0.0, width() - 26.0, static_cast<double>(height()));
    p.drawText(textRect, Qt::AlignVCenter | Qt::AlignLeft, label_);
}

TopControlBar::TopControlBar(QWidget* parent)
    : QFrame(parent) {
    setObjectName(QStringLiteral("TopBarFrame"));
    setFixedHeight(48);

    auto* layout = new QHBoxLayout(this);
    layout->setContentsMargins(12, 6, 12, 6);
    layout->setSpacing(10);

    // 系统标题
    auto* brandLabel = new QLabel(QStringLiteral("EDGE TELEMETRY HOST"), this);
    brandLabel->setProperty("role", QStringLiteral("cardTitle"));
    layout->addWidget(brandLabel);

    auto* sep1 = new QFrame(this);
    sep1->setFrameShape(QFrame::VLine);
    sep1->setStyleSheet(QStringLiteral("color: #2A3548;"));
    layout->addWidget(sep1);

    // 网关 IP / 端口输入与连接按钮
    auto* gwLabel = new QLabel(QStringLiteral("网关:"), this);
    gwLabel->setProperty("role", QStringLiteral("subtitle"));
    layout->addWidget(gwLabel);

    hostEdit_ = new QLineEdit(QStringLiteral("127.0.0.1"), this);
    hostEdit_->setPlaceholderText(QStringLiteral("Gateway IP"));
    hostEdit_->setFixedWidth(120);
    layout->addWidget(hostEdit_);

    auto* colonLabel = new QLabel(QStringLiteral(":"), this);
    colonLabel->setProperty("role", QStringLiteral("subtitle"));
    layout->addWidget(colonLabel);

    portSpin_ = new QSpinBox(this);
    portSpin_->setRange(1, 65535);
    portSpin_->setValue(9000);
    portSpin_->setFixedWidth(74);
    layout->addWidget(portSpin_);

    connectBtn_ = new QPushButton(QStringLiteral("连接"), this);
    connectBtn_->setProperty("role", QStringLiteral("primary"));
    connectBtn_->setFixedWidth(72);
    layout->addWidget(connectBtn_);

    auto* sep2 = new QFrame(this);
    sep2->setFrameShape(QFrame::VLine);
    sep2->setStyleSheet(QStringLiteral("color: #2A3548;"));
    layout->addWidget(sep2);

    // 数据源模式切换（互斥胶囊按钮组：仿真 Mock / 实机 Live）
    auto* modeLabel = new QLabel(QStringLiteral("数据源:"), this);
    modeLabel->setProperty("role", QStringLiteral("subtitle"));
    layout->addWidget(modeLabel);

    mockModeBtn_ = new QPushButton(QStringLiteral("仿真模式 Mock"), this);
    mockModeBtn_->setCheckable(true);
    mockModeBtn_->setChecked(true);
    mockModeBtn_->setProperty("pill", true);

    liveModeBtn_ = new QPushButton(QStringLiteral("实机网关 Live"), this);
    liveModeBtn_->setCheckable(true);
    liveModeBtn_->setProperty("pill", true);

    modeGroup_ = new QButtonGroup(this);
    modeGroup_->setExclusive(true);
    modeGroup_->addButton(mockModeBtn_, static_cast<int>(core::DataSourceMode::Mock));
    modeGroup_->addButton(liveModeBtn_, static_cast<int>(core::DataSourceMode::LiveGateway));

    layout->addWidget(mockModeBtn_);
    layout->addWidget(liveModeBtn_);

    layout->addStretch(1);

    // 右侧三个硬件节点的在线状态徽章
    auto* camBadge = new NodeStatusBadge(QStringLiteral("ESP32-CAM"), this);
    auto* sensorBadge = new NodeStatusBadge(QStringLiteral("ESP32-Sensor"), this);
    auto* busBadge = new NodeStatusBadge(QStringLiteral("STM32-Bus"), this);

    nodeBadges_.insert(core::NodeKind::Cam, camBadge);
    nodeBadges_.insert(core::NodeKind::SensorAudio, sensorBadge);
    nodeBadges_.insert(core::NodeKind::Bus, busBadge);

    layout->addWidget(camBadge);
    layout->addWidget(sensorBadge);
    layout->addWidget(busBadge);

    connect(connectBtn_, &QPushButton::clicked, this, [this]() {
        if (connected_) {
            emit disconnectRequested();
        } else {
            emit connectRequested(gatewayHost(), gatewayPort());
        }
    });

    connect(modeGroup_, &QButtonGroup::idClicked, this, [this](int id) {
        emit modeChanged(static_cast<core::DataSourceMode>(id));
    });
}

QString TopControlBar::gatewayHost() const {
    return hostEdit_->text().trimmed();
}

quint16 TopControlBar::gatewayPort() const {
    return static_cast<quint16>(portSpin_->value());
}

core::DataSourceMode TopControlBar::selectedMode() const {
    return liveModeBtn_->isChecked() ? core::DataSourceMode::LiveGateway : core::DataSourceMode::Mock;
}

void TopControlBar::setConnectedState(bool connected) {
    connected_ = connected;
    connectBtn_->setText(connected_ ? QStringLiteral("断开") : QStringLiteral("连接"));
    // 动态切换 QSS role 属性后需 unpolish/polish 强制刷新按钮样式
    connectBtn_->setProperty("role", connected_ ? QStringLiteral("danger") : QStringLiteral("primary"));
    connectBtn_->style()->unpolish(connectBtn_);
    connectBtn_->style()->polish(connectBtn_);

    // 已连接状态下锁定地址与端口输入，防止误改
    hostEdit_->setEnabled(!connected_);
    portSpin_->setEnabled(!connected_);
}

void TopControlBar::setSelectedMode(core::DataSourceMode mode) {
    if (mode == core::DataSourceMode::LiveGateway) {
        liveModeBtn_->setChecked(true);
    } else {
        mockModeBtn_->setChecked(true);
    }
}

void TopControlBar::updateNodeHeartbeat(const core::NodeHeartbeatData& heartbeat) {
    auto it = nodeBadges_.find(heartbeat.kind);
    if (it == nodeBadges_.end() || it.value() == nullptr) {
        return;
    }

    // 约定 rssiDbm == -127 表示有线串口/USB-CDC 链路（无 Wi-Fi 信号强度）
    const QString linkInfo = (heartbeat.rssiDbm == -127)
        ? QStringLiteral("UART/USB-CDC 有线链路")
        : QStringLiteral("Wi-Fi RSSI: %1 dBm").arg(heartbeat.rssiDbm);

    const QString tip = QStringLiteral("状态: %1\n%2\n运行时间: %3 s\n可用堆: %4 KB\n芯片温度: %5 °C\n固件: %6")
                            .arg(core::nodeStatusText(heartbeat.status))
                            .arg(linkInfo)
                            .arg(heartbeat.uptimeSec)
                            .arg(heartbeat.freeHeapBytes / 1024U)
                            .arg(heartbeat.cpuTempC, 0, 'f', 1)
                            .arg(heartbeat.fwVersion.isEmpty() ? QStringLiteral("-") : heartbeat.fwVersion);
    it.value()->setNodeStatus(heartbeat.status, tip);
}

void TopControlBar::resetAllNodesOffline() {
    for (auto* badge : std::as_const(nodeBadges_)) {
        if (badge != nullptr) {
            badge->setNodeStatus(core::NodeStatus::Offline);
        }
    }
}

} // namespace ui
