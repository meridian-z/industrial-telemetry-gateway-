#pragma once

#include "TelemetryTypes.h"

#include <QFrame>
#include <QWidget>

class QLabel;

namespace ui {

// 人工地平仪自定义控件：基于 Roll/Pitch/Yaw 绘制旋转天地背景、俯仰刻度尺与航向读数
class AttitudeIndicatorWidget final : public QWidget {
    Q_OBJECT

public:
    explicit AttitudeIndicatorWidget(QWidget* parent = nullptr);
    ~AttitudeIndicatorWidget() override = default;

    [[nodiscard]] QSize minimumSizeHint() const override;
    [[nodiscard]] QSize sizeHint() const override;

public slots:
    void setAttitude(float rollDeg, float pitchDeg, float yawDeg);

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    float rollDeg_{0.0f};
    float pitchDeg_{0.0f};
    float yawDeg_{0.0f};
};

// 六轴姿态监控卡片：左侧为人工地平仪，右侧为欧拉角与三轴加计/陀螺仪数值面板
class AttitudeMonitorCard final : public QFrame {
    Q_OBJECT

public:
    explicit AttitudeMonitorCard(QWidget* parent = nullptr);
    ~AttitudeMonitorCard() override = default;

public slots:
    void updateAttitude(const core::ImuAttitudeData& attitude);

private:
    AttitudeIndicatorWidget* indicator_{nullptr};
    QLabel* rollValue_{nullptr};
    QLabel* pitchValue_{nullptr};
    QLabel* yawValue_{nullptr};
    QLabel* accelLabel_{nullptr};
    QLabel* gyroLabel_{nullptr};
};

} // namespace ui
