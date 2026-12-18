#pragma once

#include "TelemetryTypes.h"

#include <QFrame>

class QLabel;
class QPlainTextEdit;
class QPushButton;

namespace ui {

// 系统事件与控制日志面板：按告警级别着色输出，限制最大行数防止内存无限增长
class SystemLogWidget final : public QFrame {
    Q_OBJECT

public:
    explicit SystemLogWidget(QWidget* parent = nullptr);
    ~SystemLogWidget() override = default;

public slots:
    void appendLog(core::LogLevel level, const QString& source, const QString& message);
    void clearLogs();

private:
    QPlainTextEdit* logEdit_{nullptr};
    QLabel* countLabel_{nullptr};
    QPushButton* clearBtn_{nullptr};
    int entryCount_{0};
};

} // namespace ui
