#pragma once

#include "TelemetryTypes.h"

#include <QFrame>
#include <QHash>
#include <QWidget>

class QButtonGroup;
class QLineEdit;
class QPushButton;
class QSpinBox;

namespace ui {

// 硬件节点在线状态徽章：通过指示灯颜色与悬浮提示展示节点心跳状态
class NodeStatusBadge final : public QWidget {
    Q_OBJECT

public:
    explicit NodeStatusBadge(const QString& label, QWidget* parent = nullptr);
    ~NodeStatusBadge() override = default;

    void setNodeStatus(core::NodeStatus status, const QString& tooltip = QString());

    [[nodiscard]] QSize sizeHint() const override;

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    QString label_;
    core::NodeStatus status_{core::NodeStatus::Offline};
};

// 顶部控制栏：包含网关地址/端口配置、连接开关、数据源模式切换及节点在线指示
class TopControlBar final : public QFrame {
    Q_OBJECT

public:
    explicit TopControlBar(QWidget* parent = nullptr);
    ~TopControlBar() override = default;

    [[nodiscard]] QString gatewayHost() const;
    [[nodiscard]] quint16 gatewayPort() const;
    [[nodiscard]] core::DataSourceMode selectedMode() const;

public slots:
    void setConnectedState(bool connected);
    void setSelectedMode(core::DataSourceMode mode);
    void updateNodeHeartbeat(const core::NodeHeartbeatData& heartbeat);
    void resetAllNodesOffline();

signals:
    void connectRequested(const QString& host, quint16 port);
    void disconnectRequested();
    void modeChanged(core::DataSourceMode mode);

private:
    QLineEdit* hostEdit_{nullptr};
    QSpinBox* portSpin_{nullptr};
    QPushButton* connectBtn_{nullptr};

    QButtonGroup* modeGroup_{nullptr};
    QPushButton* mockModeBtn_{nullptr};
    QPushButton* liveModeBtn_{nullptr};

    QHash<core::NodeKind, NodeStatusBadge*> nodeBadges_;
    bool connected_{false};
};

} // namespace ui
