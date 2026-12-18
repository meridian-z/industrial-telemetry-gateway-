#pragma once

#include "BusFrameFilterProxyModel.h"
#include "BusFrameTableModel.h"
#include "TelemetryTypes.h"

#include <QFrame>

class QButtonGroup;
class QLabel;
class QPushButton;
class QTableView;

namespace ui {

// 工业总线报文监视卡片：基于 Model/Proxy/TableView 展示并筛选 RS-485 与 CAN 帧
class BusMonitorWidget final : public QFrame {
    Q_OBJECT

public:
    explicit BusMonitorWidget(QWidget* parent = nullptr);
    ~BusMonitorWidget() override = default;

    [[nodiscard]] models::BusFrameTableModel* tableModel() const;

public slots:
    void onBusFrameReceived(const core::IndustrialBusFrameData& frame);
    void clearFrames();

private:
    void updateCounterBadge();

    models::BusFrameTableModel* model_{nullptr};
    models::BusFrameFilterProxyModel* proxyModel_{nullptr};

    QTableView* tableView_{nullptr};
    QButtonGroup* filterGroup_{nullptr};
    QPushButton* pauseBtn_{nullptr};
    QLabel* counterLabel_{nullptr};
};

} // namespace ui
