#include "SystemLogWidget.h"

#include <QDateTime>
#include <QHBoxLayout>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollBar>
#include <QTextCharFormat>
#include <QTextCursor>
#include <QVBoxLayout>

namespace ui {

SystemLogWidget::SystemLogWidget(QWidget* parent)
    : QFrame(parent) {
    setProperty("card", true);

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(10, 6, 10, 8);
    root->setSpacing(6);

    auto* header = new QHBoxLayout();
    auto* title = new QLabel(QStringLiteral("系统事件与控制日志"), this);
    title->setProperty("role", QStringLiteral("cardTitle"));

    countLabel_ = new QLabel(QStringLiteral("0 条"), this);
    countLabel_->setProperty("role", QStringLiteral("metricChip"));

    clearBtn_ = new QPushButton(QStringLiteral("清空日志"), this);

    header->addWidget(title);
    header->addWidget(countLabel_);
    header->addStretch(1);
    header->addWidget(clearBtn_);
    root->addLayout(header);

    logEdit_ = new QPlainTextEdit(this);
    logEdit_->setObjectName(QStringLiteral("SystemLogEdit"));
    logEdit_->setReadOnly(true);
    logEdit_->setMaximumBlockCount(1000); // 仅保留最近 1000 条，避免长时间运行卡顿
    logEdit_->setLineWrapMode(QPlainTextEdit::NoWrap);
    root->addWidget(logEdit_, 1);

    connect(clearBtn_, &QPushButton::clicked, this, &SystemLogWidget::clearLogs);
}

void SystemLogWidget::appendLog(core::LogLevel level, const QString& source, const QString& message) {
    QString levelTag = QStringLiteral("INFO ");
    QColor levelColor(0x00, 0xD1, 0xFF);
    QColor msgColor(0xC7, 0xD4, 0xE8);

    switch (level) {
        case core::LogLevel::Warn:
            levelTag = QStringLiteral("WARN ");
            levelColor = QColor(0xFA, 0xAD, 0x14);
            msgColor = QColor(0xF5, 0xD7, 0x99);
            break;
        case core::LogLevel::Error:
            levelTag = QStringLiteral("ERROR");
            levelColor = QColor(0xFF, 0x4D, 0x4F);
            msgColor = QColor(0xFF, 0xA8, 0xAA);
            break;
        case core::LogLevel::Info:
        default:
            break;
    }

    const QString ts = QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss.zzz"));

    // 通过 QTextCursor 分段插入带颜色的 [时间] [级别] [来源] 正文
    QTextCursor cursor = logEdit_->textCursor();
    cursor.movePosition(QTextCursor::End);
    if (!logEdit_->document()->isEmpty()) {
        cursor.insertBlock();
    }

    QTextCharFormat tsFmt;
    tsFmt.setForeground(QColor(0x6E, 0x82, 0x9E));
    cursor.insertText(QStringLiteral("[%1] ").arg(ts), tsFmt);

    QTextCharFormat lvlFmt;
    lvlFmt.setForeground(levelColor);
    lvlFmt.setFontWeight(QFont::Bold);
    cursor.insertText(QStringLiteral("[%1] ").arg(levelTag), lvlFmt);

    QTextCharFormat srcFmt;
    srcFmt.setForeground(QColor(0x7E, 0xC8, 0xE3));
    cursor.insertText(QStringLiteral("[%1] ").arg(source), srcFmt);

    QTextCharFormat msgFmt;
    msgFmt.setForeground(msgColor);
    cursor.insertText(message, msgFmt);

    // 自动滚动到底部以保持最新日志可见
    auto* vbar = logEdit_->verticalScrollBar();
    vbar->setValue(vbar->maximum());

    ++entryCount_;
    countLabel_->setText(QStringLiteral("%1 条").arg(entryCount_));
}

void SystemLogWidget::clearLogs() {
    logEdit_->clear();
    entryCount_ = 0;
    countLabel_->setText(QStringLiteral("0 条"));
}

} // namespace ui
