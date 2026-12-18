#pragma once

#include "TelemetryTypes.h"

#include <QAbstractTableModel>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace models {

// 工业总线帧环形缓冲表格模型：定长复用内存，按时间倒序（最新帧置顶）向 QTableView 提供数据
class BusFrameTableModel final : public QAbstractTableModel {
    Q_OBJECT

public:
    enum Column : int {
        ColTimestamp = 0,
        ColProtocol = 1,
        ColDirection = 2,
        ColAddressOrId = 3,
        ColLength = 4,
        ColHexPayload = 5,
        ColumnCount = 6
    };

    // 供 QSortFilterProxyModel 按枚举值精准过滤的自定义角色
    enum CustomRole : int {
        ProtocolRole = Qt::UserRole + 1,
        DirectionRole = Qt::UserRole + 2
    };

    explicit BusFrameTableModel(std::size_t maxCapacity = 500, QObject* parent = nullptr);
    ~BusFrameTableModel() override = default;

    [[nodiscard]] int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    [[nodiscard]] int columnCount(const QModelIndex& parent = QModelIndex()) const override;
    [[nodiscard]] QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    [[nodiscard]] QVariant headerData(int section, Qt::Orientation orientation, int role = Qt::DisplayRole) const override;

    [[nodiscard]] bool isPaused() const;
    [[nodiscard]] std::size_t capacity() const;
    [[nodiscard]] std::uint64_t totalReceivedCount() const;

public slots:
    void appendFrame(const core::IndustrialBusFrameData& frame);
    void setPaused(bool paused);
    void clear();

private:
    [[nodiscard]] const core::IndustrialBusFrameData& frameAtVisualRow(int row) const;

    // 定长环形缓冲区：head_ 指向最早有效帧，count_ 为当前有效帧数
    std::vector<core::IndustrialBusFrameData> ringBuffer_;
    std::size_t capacity_{500};
    std::size_t head_{0};
    std::size_t count_{0};
    bool paused_{false};
    std::uint64_t totalReceived_{0};
};

} // namespace models
