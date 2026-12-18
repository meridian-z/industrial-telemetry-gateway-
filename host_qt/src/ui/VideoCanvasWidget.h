#pragma once

#include "TelemetryTypes.h"

#include <QElapsedTimer>
#include <QFrame>
#include <QImage>
#include <QTimer>
#include <QWidget>

namespace ui {

// 视觉监控画布：通过 QPainter 等比渲染视频帧，并叠加工业 HUD 扫描线、准星与元数据角标
class VideoCanvasWidget final : public QWidget {
    Q_OBJECT

public:
    explicit VideoCanvasWidget(QWidget* parent = nullptr);
    ~VideoCanvasWidget() override = default;

    [[nodiscard]] QSize minimumSizeHint() const override;
    [[nodiscard]] QSize sizeHint() const override;

public slots:
    void updateFrame(const QImage& frame);
    void updateFrameMeta(const core::CameraFrameMetaData& meta);
    void setSourceLabel(const QString& label);
    void clearStream();

protected:
    void paintEvent(QPaintEvent* event) override;

private slots:
    void onHudAnimationTick();

private:
    QImage currentFrame_;
    core::CameraFrameMetaData meta_;
    QString sourceLabel_{QStringLiteral("MOCK")};

    QTimer scanTimer_;
    double scanPhase_{0.0};

    QElapsedTimer fpsClock_;
    int framesInWindow_{0};
    double measuredFps_{0.0};
};

// 视觉监控卡片容器：组合标题栏与 VideoCanvasWidget
class VideoMonitorCard final : public QFrame {
    Q_OBJECT

public:
    explicit VideoMonitorCard(QWidget* parent = nullptr);
    ~VideoMonitorCard() override = default;

    [[nodiscard]] VideoCanvasWidget* canvas() const;

public slots:
    void onCameraFrame(const QImage& frame, const core::CameraFrameMetaData& meta);
    void setSourceLabel(const QString& label);
    void clearStream();

private:
    VideoCanvasWidget* canvas_{nullptr};
};

} // namespace ui
