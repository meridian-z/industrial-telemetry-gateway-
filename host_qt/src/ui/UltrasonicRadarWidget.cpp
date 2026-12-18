#include "UltrasonicRadarWidget.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QSpinBox>
#include <QStyle>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>

namespace ui {

namespace {
constexpr float kMaxRangeCm = 160.0f; // 雷达视图满量程（cm）
}

UltrasonicRadarCanvas::UltrasonicRadarCanvas(QWidget* parent)
    : QWidget(parent) {
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);

    pulseTimer_.setInterval(45);
    connect(&pulseTimer_, &QTimer::timeout, this, &UltrasonicRadarCanvas::onPulseTick);
    pulseTimer_.start();
}

QSize UltrasonicRadarCanvas::minimumSizeHint() const {
    return QSize(180, 125);
}

QSize UltrasonicRadarCanvas::sizeHint() const {
    return QSize(230, 150);
}

void UltrasonicRadarCanvas::setReading(
    float distanceCm,
    float warnThresholdCm,
    float critThresholdCm,
    core::AlarmLevel level) {
    distanceCm_ = distanceCm;
    warnThresholdCm_ = warnThresholdCm;
    critThresholdCm_ = critThresholdCm;
    alarmLevel_ = level;
    update();
}

void UltrasonicRadarCanvas::onPulseTick() {
    pulsePhase_ = std::fmod(pulsePhase_ + 0.03, 1.0);
    update();
}

void UltrasonicRadarCanvas::paintEvent(QPaintEvent* /*event*/) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    const QRectF bounds = QRectF(rect()).adjusted(4.0, 4.0, -4.0, -4.0);
    p.setPen(QPen(QColor(0x28, 0x33, 0x47), 1.0));
    p.setBrush(QColor(0x10, 0x15, 0x1F));
    p.drawRoundedRect(bounds, 5.0, 5.0);

    // 底部预留 18px 绘制水平距离进度条，上方区域用于绘制扇形雷达
    const double gaugeH = 18.0;
    const QRectF sectorArea(bounds.left() + 6.0, bounds.top() + 6.0, bounds.width() - 12.0, bounds.height() - gaugeH - 16.0);
    const QPointF origin(sectorArea.center().x(), sectorArea.bottom() - 4.0);
    const double maxR = std::min(sectorArea.height() - 6.0, sectorArea.width() * 0.60);
    if (maxR <= 16.0) {
        return;
    }

    constexpr int kStartDeg = 55;
    constexpr int kSpanDeg = 70; // 55°~125° 对应探头正前方 ±35° 超声波束角

    // 根据告警级别选择主强调色（正常青 / 预警黄 / 危险红）
    QColor accentColor(0x00, 0xD1, 0xFF);
    if (alarmLevel_ == core::AlarmLevel::Critical) {
        accentColor = QColor(0xFF, 0x4D, 0x4F);
    } else if (alarmLevel_ == core::AlarmLevel::Warning) {
        accentColor = QColor(0xFA, 0xAD, 0x14);
    }

    // 1. 扇形探测区域底色
    QPainterPath conePath;
    conePath.moveTo(origin);
    conePath.arcTo(QRectF(origin.x() - maxR, origin.y() - maxR, maxR * 2.0, maxR * 2.0), kStartDeg, kSpanDeg);
    conePath.closeSubpath();

    QColor coneFill = accentColor;
    coneFill.setAlpha(24);
    p.setPen(QPen(QColor(0x2F, 0x41, 0x5C), 1.0));
    p.setBrush(coneFill);
    p.drawPath(conePath);

    // 2. 四档等距虚线参考弧（40 / 80 / 120 / 160 cm）
    p.setBrush(Qt::NoBrush);
    for (int step = 1; step <= 4; ++step) {
        const double r = maxR * (static_cast<double>(step) / 4.0);
        p.setPen(QPen(QColor(0x30, 0x43, 0x5E, 140), 1.0, Qt::DashLine));
        p.drawArc(QRectF(origin.x() - r, origin.y() - r, r * 2.0, r * 2.0), kStartDeg * 16, kSpanDeg * 16);
    }

    // 3. 近距危险阈值红色扇形区
    const double critFrac = std::clamp(static_cast<double>(critThresholdCm_) / kMaxRangeCm, 0.05, 1.0);
    const double critR = maxR * critFrac;
    QPainterPath critZone;
    critZone.moveTo(origin);
    critZone.arcTo(QRectF(origin.x() - critR, origin.y() - critR, critR * 2.0, critR * 2.0), kStartDeg, kSpanDeg);
    critZone.closeSubpath();
    p.setPen(QPen(QColor(0xFF, 0x4D, 0x4F, 180), 1.2));
    p.setBrush(QColor(0xFF, 0x4D, 0x4F, 45));
    p.drawPath(critZone);

    // 4. 由原点向外扩散衰减的声呐脉冲动画弧
    const double pingR = maxR * pulsePhase_;
    QColor pingColor = accentColor;
    pingColor.setAlpha(static_cast<int>((1.0 - pulsePhase_) * 130.0));
    p.setPen(QPen(pingColor, 1.4));
    p.setBrush(Qt::NoBrush);
    p.drawArc(QRectF(origin.x() - pingR, origin.y() - pingR, pingR * 2.0, pingR * 2.0), kStartDeg * 16, kSpanDeg * 16);

    // 5. 当前障碍物实测距离回波弧
    const double distFrac = std::clamp(static_cast<double>(distanceCm_) / kMaxRangeCm, 0.04, 1.0);
    const double distR = maxR * distFrac;
    p.setPen(QPen(accentColor, 3.2, Qt::SolidLine, Qt::RoundCap));
    p.drawArc(QRectF(origin.x() - distR, origin.y() - distR, distR * 2.0, distR * 2.0), (kStartDeg + 8) * 16, (kSpanDeg - 16) * 16);

    // 探头原点标记
    p.setPen(Qt::NoPen);
    p.setBrush(accentColor);
    p.drawEllipse(origin, 3.5, 3.5);

    // 6. 底部水平距离条与红色危险阈值标线
    const QRectF barRect(bounds.left() + 10.0, bounds.bottom() - gaugeH - 4.0, bounds.width() - 20.0, 12.0);
    p.setPen(QPen(QColor(0x2D, 0x3A, 0x4F), 1.0));
    p.setBrush(QColor(0x16, 0x1D, 0x29));
    p.drawRoundedRect(barRect, 3.0, 3.0);

    const double fillW = barRect.width() * distFrac;
    p.setPen(Qt::NoPen);
    p.setBrush(accentColor);
    p.drawRoundedRect(QRectF(barRect.left(), barRect.top(), std::max(4.0, fillW), barRect.height()), 3.0, 3.0);

    // 危险阈值刻度竖线
    const double critX = barRect.left() + barRect.width() * critFrac;
    p.setPen(QPen(QColor(0xFF, 0x4D, 0x4F), 1.8));
    p.drawLine(QPointF(critX, barRect.top() - 2.0), QPointF(critX, barRect.bottom() + 2.0));
}

UltrasonicMonitorCard::UltrasonicMonitorCard(QWidget* parent)
    : QFrame(parent) {
    setProperty("card", true);
    setProperty("alert", QStringLiteral("normal"));

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(10, 8, 10, 10);
    root->setSpacing(6);

    auto* header = new QHBoxLayout();
    auto* title = new QLabel(QStringLiteral("超声测距 · RCWL-1605"), this);
    title->setProperty("role", QStringLiteral("cardTitle"));

    alarmBadge_ = new QLabel(QStringLiteral("NORMAL"), this);
    alarmBadge_->setProperty("role", QStringLiteral("alarmBadge"));
    alarmBadge_->setProperty("alert", QStringLiteral("normal"));

    header->addWidget(title);
    header->addStretch(1);
    header->addWidget(alarmBadge_);
    root->addLayout(header);

    radar_ = new UltrasonicRadarCanvas(this);
    root->addWidget(radar_, 1);

    auto* footer = new QHBoxLayout();
    footer->setSpacing(8);

    distanceValue_ = new QLabel(QStringLiteral("--.- cm"), this);
    distanceValue_->setProperty("role", QStringLiteral("monoHero"));
    distanceValue_->setProperty("alert", QStringLiteral("normal"));
    footer->addWidget(distanceValue_);

    footer->addStretch(1);

    auto* threshLabel = new QLabel(QStringLiteral("告警阈值:"), this);
    threshLabel->setProperty("role", QStringLiteral("subtitle"));
    thresholdSpin_ = new QSpinBox(this);
    thresholdSpin_->setRange(10, 120);
    thresholdSpin_->setValue(30);
    thresholdSpin_->setSuffix(QStringLiteral(" cm"));
    thresholdSpin_->setFixedWidth(78);

    footer->addWidget(threshLabel);
    footer->addWidget(thresholdSpin_);
    root->addLayout(footer);
}

float UltrasonicMonitorCard::criticalThresholdCm() const {
    return static_cast<float>(thresholdSpin_->value());
}

void UltrasonicMonitorCard::updateUltrasonic(const core::UltrasonicAlertData& alert) {
    // 结合用户界面设定的危险阈值重新计算本地生效告警级别
    const float critCm = criticalThresholdCm();
    const float warnCm = std::max(alert.thresholdWarnCm, critCm + 25.0f);

    core::AlarmLevel effectiveLevel = core::AlarmLevel::Normal;
    if (!alert.valid) {
        effectiveLevel = core::AlarmLevel::Warning;
    } else if (alert.distanceCm < critCm) {
        effectiveLevel = core::AlarmLevel::Critical;
    } else if (alert.distanceCm < warnCm) {
        effectiveLevel = core::AlarmLevel::Warning;
    }

    radar_->setReading(alert.distanceCm, warnCm, critCm, effectiveLevel);

    if (alert.valid) {
        distanceValue_->setText(QStringLiteral("%1 cm").arg(alert.distanceCm, 5, 'f', 1));
    } else {
        distanceValue_->setText(QStringLiteral("ERR cm"));
    }

    if (effectiveLevel == core::AlarmLevel::Critical) {
        alarmBadge_->setText(QStringLiteral("⚠ 近距告警"));
    } else if (effectiveLevel == core::AlarmLevel::Warning) {
        alarmBadge_->setText(QStringLiteral("接近预警"));
    } else {
        alarmBadge_->setText(QStringLiteral("安全 NORMAL"));
    }

    applyAlertVisualState(effectiveLevel);
}

// 仅在告警状态变化时更新 QSS 动态属性并触发 repolish，避免高频重复刷新样式
void UltrasonicMonitorCard::applyAlertVisualState(core::AlarmLevel level) {
    QString propVal = QStringLiteral("normal");
    if (level == core::AlarmLevel::Critical) {
        propVal = QStringLiteral("critical");
    } else if (level == core::AlarmLevel::Warning) {
        propVal = QStringLiteral("warning");
    }

    if (propVal == currentAlertProp_) {
        return;
    }
    currentAlertProp_ = propVal;

    const auto repolish = [&propVal](QWidget* w) {
        w->setProperty("alert", propVal);
        w->style()->unpolish(w);
        w->style()->polish(w);
        w->update();
    };

    repolish(this);
    repolish(distanceValue_);
    repolish(alarmBadge_);
}

} // namespace ui
