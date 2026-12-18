#include "VideoCanvasWidget.h"

#include <QDateTime>
#include <QHBoxLayout>
#include <QLabel>
#include <QLinearGradient>
#include <QPainter>
#include <QPen>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>

namespace ui {

VideoCanvasWidget::VideoCanvasWidget(QWidget* parent)
    : QWidget(parent) {
    // 画布每次重绘都会铺满背景，开启 WA_OpaquePaintEvent 跳过系统默认擦除减少闪烁
    setAttribute(Qt::WA_OpaquePaintEvent, true);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);

    fpsClock_.start();
    scanTimer_.setInterval(40); // 25 Hz 驱动 HUD 扫描线动画
    connect(&scanTimer_, &QTimer::timeout, this, &VideoCanvasWidget::onHudAnimationTick);
    scanTimer_.start();
}

QSize VideoCanvasWidget::minimumSizeHint() const {
    return QSize(360, 210);
}

QSize VideoCanvasWidget::sizeHint() const {
    return QSize(560, 315);
}

void VideoCanvasWidget::updateFrame(const QImage& frame) {
    currentFrame_ = frame;
    ++framesInWindow_;

    // 每 500ms 滑动窗口计算一次实测视频帧率
    const qint64 elapsedMs = fpsClock_.elapsed();
    if (elapsedMs >= 500) {
        measuredFps_ = static_cast<double>(framesInWindow_) * 1000.0 / static_cast<double>(elapsedMs);
        framesInWindow_ = 0;
        fpsClock_.restart();
    }
    update();
}

void VideoCanvasWidget::updateFrameMeta(const core::CameraFrameMetaData& meta) {
    meta_ = meta;
}

void VideoCanvasWidget::setSourceLabel(const QString& label) {
    sourceLabel_ = label;
    update();
}

void VideoCanvasWidget::clearStream() {
    currentFrame_ = QImage();
    measuredFps_ = 0.0;
    framesInWindow_ = 0;
    meta_ = core::CameraFrameMetaData{};
    update();
}

void VideoCanvasWidget::onHudAnimationTick() {
    scanPhase_ = std::fmod(scanPhase_ + 0.015, 1.0);
    update();
}

void VideoCanvasWidget::paintEvent(QPaintEvent* /*event*/) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);

    const QRect canvasRect = rect();
    p.fillRect(canvasRect, QColor(0x0B, 0x0F, 0x16));

    // 有帧数据时保持原始宽高比居中绘制；无信号时渲染暗色网格待机画面
    QRect targetRect = canvasRect.adjusted(2, 2, -2, -2);
    if (!currentFrame_.isNull()) {
        const QSize scaled = currentFrame_.size().scaled(targetRect.size(), Qt::KeepAspectRatio);
        targetRect = QRect(
            canvasRect.center().x() - scaled.width() / 2,
            canvasRect.center().y() - scaled.height() / 2,
            scaled.width(),
            scaled.height());
        p.drawImage(targetRect, currentFrame_);
    } else {
        p.setPen(QPen(QColor(0x25, 0x33, 0x47), 1));
        for (int x = targetRect.left(); x < targetRect.right(); x += 32) {
            p.drawLine(x, targetRect.top(), x, targetRect.bottom());
        }
        for (int y = targetRect.top(); y < targetRect.bottom(); y += 32) {
            p.drawLine(targetRect.left(), y, targetRect.right(), y);
        }
        p.setPen(QColor(0x74, 0x89, 0xA6));
        p.setFont(QFont(QStringLiteral("Consolas"), 11, QFont::Bold));
        p.drawText(targetRect, Qt::AlignCenter, QStringLiteral("NO VIDEO SIGNAL // STANDBY"));
    }

    // 叠加 HUD 水平扫描渐变带
    const int scanY = targetRect.top() + static_cast<int>(scanPhase_ * targetRect.height());
    QLinearGradient scanGrad(0, scanY - 18, 0, scanY + 2);
    scanGrad.setColorAt(0.0, QColor(0, 209, 255, 0));
    scanGrad.setColorAt(0.85, QColor(0, 209, 255, 42));
    scanGrad.setColorAt(1.0, QColor(0, 209, 255, 130));
    p.fillRect(QRect(targetRect.left(), std::max(targetRect.top(), scanY - 18), targetRect.width(), 20), scanGrad);

    // 绘制四角工业取景框线
    const int brLen = 16;
    p.setPen(QPen(QColor(0x00, 0xD1, 0xFF, 200), 1.6));
    const int l = targetRect.left() + 8;
    const int r = targetRect.right() - 8;
    const int t = targetRect.top() + 8;
    const int b = targetRect.bottom() - 8;
    p.drawLine(l, t, l + brLen, t);
    p.drawLine(l, t, l, t + brLen);
    p.drawLine(r, t, r - brLen, t);
    p.drawLine(r, t, r, t + brLen);
    p.drawLine(l, b, l + brLen, b);
    p.drawLine(l, b, l, b - brLen);
    p.drawLine(r, b, r - brLen, b);
    p.drawLine(r, b, r, b - brLen);

    // 绘制画面中心十字准星
    const QPoint c = targetRect.center();
    p.setPen(QPen(QColor(0x00, 0xD1, 0xFF, 150), 1.2));
    p.drawLine(c.x() - 22, c.y(), c.x() - 6, c.y());
    p.drawLine(c.x() + 6, c.y(), c.x() + 22, c.y());
    p.drawLine(c.x(), c.y() - 22, c.x(), c.y() - 6);
    p.drawLine(c.x(), c.y() + 6, c.x(), c.y() + 22);
    p.setBrush(Qt::NoBrush);
    p.drawEllipse(c, 12, 12);

    // HUD 半透明角标绘制辅助（左上通道、右上分辨率/FPS、左下时间戳、右下帧号与大小）
    const QFont hudFont(QStringLiteral("Consolas"), 9, QFont::Bold);
    p.setFont(hudFont);
    const auto drawTag = [&p](const QRect& box, const QString& text, const QColor& textColor) {
        p.setPen(QPen(QColor(0x2A, 0x3B, 0x52, 200), 1));
        p.setBrush(QColor(0x0C, 0x12, 0x1B, 195));
        p.drawRoundedRect(box, 3, 3);
        p.setPen(textColor);
        p.drawText(box, Qt::AlignCenter, text);
    };

    // 左上角：通道与数据源标签
    const QString leftTag = QStringLiteral("CAM-A GC2640 [%1]").arg(sourceLabel_);
    drawTag(QRect(l + 6, t + 6, 178, 20), leftTag, QColor(0x00, 0xD1, 0xFF));

    // 右上角：分辨率与实测帧率（实测帧率未就绪时回退使用元数据声明的 fps）
    const double displayFps = (measuredFps_ > 0.1) ? measuredFps_ : static_cast<double>(meta_.fps);
    const int resW = currentFrame_.isNull() ? meta_.width : currentFrame_.width();
    const int resH = currentFrame_.isNull() ? meta_.height : currentFrame_.height();
    const QString rightTag = QStringLiteral("%1x%2 | %3 FPS")
                                 .arg(resW)
                                 .arg(resH)
                                 .arg(displayFps, 0, 'f', 1);
    drawTag(QRect(r - 156, t + 6, 150, 20), rightTag, QColor(0x22, 0xC5, 0x5E));

    // 左下角：本机实时时间戳
    const QString tsText = QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss.zzz"));
    drawTag(QRect(l + 6, b - 26, 186, 20), tsText, QColor(0xD8, 0xE4, 0xF5));

    // 右下角：帧序号与字节数
    const QString metaText = QStringLiteral("F#%1 | %2 KB")
                                 .arg(meta_.frameId)
                                 .arg(static_cast<double>(meta_.frameSizeBytes) / 1024.0, 0, 'f', 1);
    drawTag(QRect(r - 146, b - 26, 140, 20), metaText, QColor(0x9A, 0xB0, 0xCC));

    // 画布外框线
    p.setPen(QPen(QColor(0x2A, 0x35, 0x48), 1));
    p.setBrush(Qt::NoBrush);
    p.drawRect(canvasRect.adjusted(0, 0, -1, -1));
}

VideoMonitorCard::VideoMonitorCard(QWidget* parent)
    : QFrame(parent) {
    setProperty("card", true);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(10, 8, 10, 10);
    layout->setSpacing(6);

    auto* headerLayout = new QHBoxLayout();
    auto* title = new QLabel(QStringLiteral("视觉监控 · ESP32-S3 + GC2640"), this);
    title->setProperty("role", QStringLiteral("cardTitle"));
    auto* sub = new QLabel(QStringLiteral("DVP MJPEG 实时流画布"), this);
    sub->setProperty("role", QStringLiteral("subtitle"));

    headerLayout->addWidget(title);
    headerLayout->addStretch(1);
    headerLayout->addWidget(sub);
    layout->addLayout(headerLayout);

    canvas_ = new VideoCanvasWidget(this);
    layout->addWidget(canvas_, 1);
}

VideoCanvasWidget* VideoMonitorCard::canvas() const {
    return canvas_;
}

void VideoMonitorCard::onCameraFrame(const QImage& frame, const core::CameraFrameMetaData& meta) {
    canvas_->updateFrameMeta(meta);
    canvas_->updateFrame(frame);
}

void VideoMonitorCard::setSourceLabel(const QString& label) {
    canvas_->setSourceLabel(label);
}

void VideoMonitorCard::clearStream() {
    canvas_->clearStream();
}

} // namespace ui
