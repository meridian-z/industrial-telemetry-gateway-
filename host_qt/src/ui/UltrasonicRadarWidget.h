#pragma once

#include "TelemetryTypes.h"

#include <QFrame>
#include <QTimer>
#include <QWidget>

class QLabel;
class QSpinBox;

namespace ui {

// 超声扇形雷达画布：绘制探头波束扇区、危险禁区、声波脉冲扩散及底部距离进度条
class UltrasonicRadarCanvas final : public QWidget {
    Q_OBJECT

public:
    explicit UltrasonicRadarCanvas(QWidget* parent = nullptr);
    ~UltrasonicRadarCanvas() override = default;

    [[nodiscard]] QSize minimumSizeHint() const override;
    [[nodiscard]] QSize sizeHint() const override;

    void setReading(float distanceCm, float warnThresholdCm, float critThresholdCm, core::AlarmLevel level);

protected:
    void paintEvent(QPaintEvent* event) override;

private slots:
    void onPulseTick();

private:
    float distanceCm_{100.0f};
    float warnThresholdCm_{60.0f};
    float critThresholdCm_{30.0f};
    core::AlarmLevel alarmLevel_{core::AlarmLevel::Normal};

    QTimer pulseTimer_;
    double pulsePhase_{0.0};
};

// 超声测距监控卡片：结合实时雷达图、距离读数与本地可调告警阈值，支持整卡告警联动变色
class UltrasonicMonitorCard final : public QFrame {
    Q_OBJECT

public:
    explicit UltrasonicMonitorCard(QWidget* parent = nullptr);
    ~UltrasonicMonitorCard() override = default;

    [[nodiscard]] float criticalThresholdCm() const;

public slots:
    void updateUltrasonic(const core::UltrasonicAlertData& alert);

private:
    void applyAlertVisualState(core::AlarmLevel level);

    UltrasonicRadarCanvas* radar_{nullptr};
    QLabel* distanceValue_{nullptr};
    QLabel* alarmBadge_{nullptr};
    QSpinBox* thresholdSpin_{nullptr};
    QString currentAlertProp_{QStringLiteral("normal")};
};

} // namespace ui
