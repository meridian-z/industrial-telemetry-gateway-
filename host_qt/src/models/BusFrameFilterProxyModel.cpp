#include "BusFrameFilterProxyModel.h"

#include "BusFrameTableModel.h"
#include "TelemetryTypes.h"

namespace models {

BusFrameFilterProxyModel::BusFrameFilterProxyModel(QObject* parent)
    : QSortFilterProxyModel(parent) {}

BusFilterMode BusFrameFilterProxyModel::filterMode() const {
    return filterMode_;
}

void BusFrameFilterProxyModel::setFilterMode(BusFilterMode mode) {
    if (filterMode_ == mode) {
        return;
    }
    filterMode_ = mode;
    invalidateFilter();
}

bool BusFrameFilterProxyModel::filterAcceptsRow(int sourceRow, const QModelIndex& sourceParent) const {
    if (filterMode_ == BusFilterMode::All) {
        return true;
    }

    // 通过自定义 ProtocolRole 读取原始协议枚举，避免依赖显示文本做字符串匹配
    const QModelIndex idx = sourceModel()->index(sourceRow, BusFrameTableModel::ColProtocol, sourceParent);
    const auto proto = static_cast<core::BusProtocol>(idx.data(BusFrameTableModel::ProtocolRole).toInt());

    if (filterMode_ == BusFilterMode::Rs485Only) {
        return proto == core::BusProtocol::Rs485ModbusRtu;
    }
    if (filterMode_ == BusFilterMode::CanOnly) {
        return proto == core::BusProtocol::CanStd20A || proto == core::BusProtocol::CanExt20B;
    }
    return true;
}

} // namespace models
