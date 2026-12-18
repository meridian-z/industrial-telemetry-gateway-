#pragma once

#include <QSortFilterProxyModel>

namespace models {

enum class BusFilterMode : int {
    All = 0,
    Rs485Only = 1,
    CanOnly = 2
};

// 总线报文协议过滤代理模型：在不改动底层环形缓冲的前提下按全部/RS-485/CAN 筛选可见行
class BusFrameFilterProxyModel final : public QSortFilterProxyModel {
    Q_OBJECT

public:
    explicit BusFrameFilterProxyModel(QObject* parent = nullptr);
    ~BusFrameFilterProxyModel() override = default;

    [[nodiscard]] BusFilterMode filterMode() const;

public slots:
    void setFilterMode(BusFilterMode mode);

protected:
    [[nodiscard]] bool filterAcceptsRow(int sourceRow, const QModelIndex& sourceParent) const override;

private:
    BusFilterMode filterMode_{BusFilterMode::All};
};

} // namespace models
