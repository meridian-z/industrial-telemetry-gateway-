#include "BusMonitorWidget.h"

#include <QButtonGroup>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QTableView>
#include <QVBoxLayout>

namespace ui {

BusMonitorWidget::BusMonitorWidget(QWidget* parent)
    : QFrame(parent) {
    setProperty("card", true);

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(10, 8, 10, 10);
    root->setSpacing(6);

    // 顶部标题、计数徽标以及协议筛选/暂停/清空工具栏
    auto* topRow = new QHBoxLayout();
    topRow->setSpacing(6);

    auto* title = new QLabel(QStringLiteral("工业总线监视器 · STM32 RS-485 / CAN"), this);
    title->setProperty("role", QStringLiteral("cardTitle"));
    topRow->addWidget(title);

    counterLabel_ = new QLabel(QStringLiteral("缓冲 0/500"), this);
    counterLabel_->setProperty("role", QStringLiteral("metricChip"));
    topRow->addWidget(counterLabel_);

    topRow->addStretch(1);

    auto* allBtn = new QPushButton(QStringLiteral("全部"), this);
    auto* rs485Btn = new QPushButton(QStringLiteral("RS485"), this);
    auto* canBtn = new QPushButton(QStringLiteral("CAN"), this);
    for (auto* btn : {allBtn, rs485Btn, canBtn}) {
        btn->setCheckable(true);
        btn->setProperty("pill", true);
    }
    allBtn->setChecked(true);

    filterGroup_ = new QButtonGroup(this);
    filterGroup_->setExclusive(true);
    filterGroup_->addButton(allBtn, static_cast<int>(models::BusFilterMode::All));
    filterGroup_->addButton(rs485Btn, static_cast<int>(models::BusFilterMode::Rs485Only));
    filterGroup_->addButton(canBtn, static_cast<int>(models::BusFilterMode::CanOnly));

    pauseBtn_ = new QPushButton(QStringLiteral("暂停"), this);
    pauseBtn_->setCheckable(true);
    pauseBtn_->setProperty("pill", true);

    auto* clearBtn = new QPushButton(QStringLiteral("清空"), this);

    topRow->addWidget(allBtn);
    topRow->addWidget(rs485Btn);
    topRow->addWidget(canBtn);
    topRow->addSpacing(6);
    topRow->addWidget(pauseBtn_);
    topRow->addWidget(clearBtn);
    root->addLayout(topRow);

    // 绑定环形缓冲表格模型（最多保留 500 帧）与协议过滤代理模型
    model_ = new models::BusFrameTableModel(500, this);
    proxyModel_ = new models::BusFrameFilterProxyModel(this);
    proxyModel_->setSourceModel(model_);

    tableView_ = new QTableView(this);
    tableView_->setModel(proxyModel_);
    tableView_->setAlternatingRowColors(true);
    tableView_->setSelectionBehavior(QAbstractItemView::SelectRows);
    tableView_->setSelectionMode(QAbstractItemView::SingleSelection);
    tableView_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    tableView_->setShowGrid(true);
    tableView_->setWordWrap(false);
    tableView_->verticalHeader()->setVisible(false);
    tableView_->verticalHeader()->setDefaultSectionSize(23);

    // 固定元信息列宽，将剩余空间自适应分配给 HEX 报文列
    auto* header = tableView_->horizontalHeader();
    header->setStretchLastSection(true);
    header->setHighlightSections(false);
    header->setSectionResizeMode(models::BusFrameTableModel::ColTimestamp, QHeaderView::Fixed);
    header->setSectionResizeMode(models::BusFrameTableModel::ColProtocol, QHeaderView::Fixed);
    header->setSectionResizeMode(models::BusFrameTableModel::ColDirection, QHeaderView::Fixed);
    header->setSectionResizeMode(models::BusFrameTableModel::ColAddressOrId, QHeaderView::Interactive);
    header->setSectionResizeMode(models::BusFrameTableModel::ColLength, QHeaderView::Fixed);
    header->setSectionResizeMode(models::BusFrameTableModel::ColHexPayload, QHeaderView::Stretch);

    tableView_->setColumnWidth(models::BusFrameTableModel::ColTimestamp, 96);
    tableView_->setColumnWidth(models::BusFrameTableModel::ColProtocol, 74);
    tableView_->setColumnWidth(models::BusFrameTableModel::ColDirection, 44);
    tableView_->setColumnWidth(models::BusFrameTableModel::ColAddressOrId, 108);
    tableView_->setColumnWidth(models::BusFrameTableModel::ColLength, 50);

    root->addWidget(tableView_, 1);

    connect(filterGroup_, &QButtonGroup::idClicked, this, [this](int id) {
        proxyModel_->setFilterMode(static_cast<models::BusFilterMode>(id));
        updateCounterBadge();
    });

    connect(pauseBtn_, &QPushButton::toggled, this, [this](bool paused) {
        model_->setPaused(paused);
        pauseBtn_->setText(paused ? QStringLiteral("继续") : QStringLiteral("暂停"));
    });

    connect(clearBtn, &QPushButton::clicked, this, &BusMonitorWidget::clearFrames);
}

models::BusFrameTableModel* BusMonitorWidget::tableModel() const {
    return model_;
}

void BusMonitorWidget::onBusFrameReceived(const core::IndustrialBusFrameData& frame) {
    model_->appendFrame(frame);
    updateCounterBadge();
}

void BusMonitorWidget::clearFrames() {
    model_->clear();
    updateCounterBadge();
}

void BusMonitorWidget::updateCounterBadge() {
    counterLabel_->setText(
        QStringLiteral("显示 %1 | 缓冲 %2/%3")
            .arg(proxyModel_->rowCount())
            .arg(model_->rowCount())
            .arg(model_->capacity()));
}

} // namespace ui
