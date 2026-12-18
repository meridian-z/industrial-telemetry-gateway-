#include "BusFrameTableModel.h"

#include <QColor>
#include <QDateTime>
#include <algorithm>

namespace models {

BusFrameTableModel::BusFrameTableModel(std::size_t maxCapacity, QObject* parent)
    : QAbstractTableModel(parent),
      capacity_(std::max<std::size_t>(1, maxCapacity)) {
    ringBuffer_.resize(capacity_);
}

int BusFrameTableModel::rowCount(const QModelIndex& parent) const {
    if (parent.isValid()) {
        return 0;
    }
    return static_cast<int>(count_);
}

int BusFrameTableModel::columnCount(const QModelIndex& parent) const {
    if (parent.isValid()) {
        return 0;
    }
    return ColumnCount;
}

QVariant BusFrameTableModel::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() < 0 || index.row() >= static_cast<int>(count_)) {
        return {};
    }

    const core::IndustrialBusFrameData& frame = frameAtVisualRow(index.row());

    if (role == ProtocolRole) {
        return static_cast<int>(frame.protocol);
    }
    if (role == DirectionRole) {
        return static_cast<int>(frame.direction);
    }

    if (role == Qt::TextAlignmentRole) {
        if (index.column() == ColHexPayload) {
            return static_cast<int>(Qt::AlignVCenter | Qt::AlignLeft);
        }
        return static_cast<int>(Qt::AlignVCenter | Qt::AlignHCenter);
    }

    if (role == Qt::ForegroundRole) {
        if (index.column() == ColProtocol) {
            return (frame.protocol == core::BusProtocol::Rs485ModbusRtu)
                ? QColor(0x00, 0xD1, 0xFF)
                : QColor(0x38, 0xE8, 0xA8);
        }
        if (index.column() == ColDirection) {
            return (frame.direction == core::BusDirection::Tx)
                ? QColor(0xFA, 0xAD, 0x14)
                : QColor(0x8F, 0xB8, 0xE8);
        }
        if (index.column() == ColTimestamp) {
            return QColor(0x8F, 0xA3, 0xBF);
        }
        if (index.column() == ColHexPayload) {
            return QColor(0xE6, 0xED, 0xF7);
        }
        return {};
    }

    if (role == Qt::DisplayRole) {
        switch (index.column()) {
            case ColTimestamp:
                return QDateTime::fromMSecsSinceEpoch(static_cast<qint64>(frame.timestampMs))
                    .toString(QStringLiteral("HH:mm:ss.zzz"));

            case ColProtocol:
                return core::busProtocolShortName(frame.protocol);

            case ColDirection:
                return (frame.direction == core::BusDirection::Tx)
                    ? QStringLiteral("TX")
                    : QStringLiteral("RX");

            case ColAddressOrId:
                if (frame.protocol == core::BusProtocol::Rs485ModbusRtu) {
                    return QStringLiteral("S%1 FC:0x%2")
                        .arg(frame.addrOrCanId, 2, 10, QLatin1Char('0'))
                        .arg(frame.funcCodeOrDlc, 2, 16, QLatin1Char('0'))
                        .toUpper();
                }
                if (frame.isExtended) {
                    return QStringLiteral("0x%1")
                        .arg(frame.addrOrCanId, 8, 16, QLatin1Char('0'))
                        .toUpper();
                }
                return QStringLiteral("0x%1")
                    .arg(frame.addrOrCanId, 3, 16, QLatin1Char('0'))
                    .toUpper();

            case ColLength:
                return QStringLiteral("%1 B").arg(frame.payloadLength);

            case ColHexPayload:
                return frame.payloadHex;

            default:
                return {};
        }
    }

    return {};
}

QVariant BusFrameTableModel::headerData(int section, Qt::Orientation orientation, int role) const {
    if (orientation != Qt::Horizontal || role != Qt::DisplayRole) {
        return {};
    }

    switch (section) {
        case ColTimestamp:
            return QStringLiteral("时间戳");
        case ColProtocol:
            return QStringLiteral("总线类型");
        case ColDirection:
            return QStringLiteral("方向");
        case ColAddressOrId:
            return QStringLiteral("地址 / 帧ID");
        case ColLength:
            return QStringLiteral("长度");
        case ColHexPayload:
            return QStringLiteral("HEX 原始报文");
        default:
            return {};
    }
}

bool BusFrameTableModel::isPaused() const {
    return paused_;
}

std::size_t BusFrameTableModel::capacity() const {
    return capacity_;
}

std::uint64_t BusFrameTableModel::totalReceivedCount() const {
    return totalReceived_;
}

void BusFrameTableModel::appendFrame(const core::IndustrialBusFrameData& frame) {
    ++totalReceived_;
    if (paused_) {
        return;
    }

    // 满容时先弹出最旧帧（对应视觉最末行），再在视觉第 0 行头插最新帧
    if (count_ == capacity_) {
        const int lastRow = static_cast<int>(count_ - 1);
        beginRemoveRows(QModelIndex(), lastRow, lastRow);
        head_ = (head_ + 1) % capacity_;
        --count_;
        endRemoveRows();
    }

    beginInsertRows(QModelIndex(), 0, 0);
    const std::size_t tail = (head_ + count_) % capacity_;
    ringBuffer_[tail] = frame;
    ++count_;
    endInsertRows();
}

void BusFrameTableModel::setPaused(bool paused) {
    paused_ = paused;
}

void BusFrameTableModel::clear() {
    beginResetModel();
    head_ = 0;
    count_ = 0;
    endResetModel();
}

// 将视觉行号（0 为最新帧）映射为环形缓冲区内的物理下标
const core::IndustrialBusFrameData& BusFrameTableModel::frameAtVisualRow(int row) const {
    const std::size_t offsetFromHead = (count_ - 1) - static_cast<std::size_t>(row);
    const std::size_t physicalIdx = (head_ + offsetFromHead) % capacity_;
    return ringBuffer_[physicalIdx];
}

} // namespace models
