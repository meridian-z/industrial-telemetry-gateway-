#include "AttitudeIndicatorWidget.h"

#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>
#include <qpainter.h>

namespace ui {

AttitudeIndicatorWidget::AttitudeIndicatorWidget(QWidget *parent)
    : QWidget(parent) {
  setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
}

QSize AttitudeIndicatorWidget::minimumSizeHint() const {
  return QSize(148, 148);
}

QSize AttitudeIndicatorWidget::sizeHint() const { return QSize(176, 176); }

void AttitudeIndicatorWidget::setAttitude(float rollDeg, float pitchDeg,
                                          float yawDeg) {
  rollDeg_ = rollDeg;
  pitchDeg_ = pitchDeg;
  yawDeg_ = yawDeg;
  // 触发paintEvent
  update();
}

void AttitudeIndicatorWidget::paintEvent(QPaintEvent * /*event*/) {
  QPainter p(this);
  // 抗锯齿
  p.setRenderHint(QPainter::Antialiasing, true);
  //
  p.setRenderHint(QPainter::TextAntialiasing, true);
  p.setRenderHints(QPainter::SmoothPixmapTransform, true);
  const int side = std::min(width(), height()) - 8;
  if (side <= 20) {
    return;
  }

  const QPointF center(width() * 0.5, height() * 0.5);
  const double radius = side * 0.5;
  const double innerR = radius - 8.0;

  // 1. 仪表外环边框
  p.setPen(QPen(QColor(0x32, 0x42, 0x5C), 2.0));
  p.setBrush(QColor(0x10, 0x16, 0x20));
  p.drawEllipse(center, radius, radius);

  // 2. 在内圆裁剪区内按反向横滚角旋转坐标系，绘制天地背景与俯仰刻度
  p.save();
  QPainterPath clipPath;
  clipPath.addEllipse(center, innerR, innerR);
  p.setClipPath(clipPath);

  p.translate(center);
  p.rotate(-static_cast<double>(rollDeg_));

  // 俯仰偏移限幅在 ±45° 内，避免极端角度导致地平线完全移出视野
  const double clampedPitch =
      std::clamp(static_cast<double>(pitchDeg_), -45.0, 45.0);
  const double pxPerDeg = innerR / 35.0;
  const double pitchOffset = clampedPitch * pxPerDeg;

  // 天空（深蓝灰）与大地（深棕）色块
  const double span = innerR * 3.0;
  p.setPen(Qt::NoPen);
  p.setBrush(QColor(0x14, 0x35, 0x54));
  p.drawRect(QRectF(-span, -span + pitchOffset, span * 2.0, span));
  p.setBrush(QColor(0x2D, 0x23, 0x1B));
  p.drawRect(QRectF(-span, pitchOffset, span * 2.0, span));

  // 地平基准线
  p.setPen(QPen(QColor(0x00, 0xD1, 0xFF), 1.8));
  p.drawLine(QPointF(-span, pitchOffset), QPointF(span, pitchOffset));

  // 俯仰梯形刻度线（-30° ~ +30°，每 10° 一格，每 20° 标数字）
  p.setFont(QFont(QStringLiteral("Consolas"), 7, QFont::Bold));
  for (int deg = -30; deg <= 30; deg += 10) {
    if (deg == 0) {
      continue;
    }
    const double y = pitchOffset - static_cast<double>(deg) * pxPerDeg;
    const double halfW = (deg % 20 == 0) ? innerR * 0.34 : innerR * 0.20;
    p.setPen(QPen(QColor(0xC7, 0xDB, 0xF0, 190), 1.2));
    p.drawLine(QPointF(-halfW, y), QPointF(halfW, y));
    if (deg % 20 == 0) {
      p.setPen(QColor(0xB8, 0xD0, 0xE8));
      p.drawText(QRectF(halfW + 3.0, y - 6.0, 22.0, 12.0),
                 Qt::AlignLeft | Qt::AlignVCenter, QString::number(deg));
    }
  }
  p.restore();

  // 3. 表盘顶部横滚刻度弧（-60° ~ +60°，每 15° 一刻度）
  p.save();
  p.translate(center);
  for (int deg = -60; deg <= 60; deg += 15) {
    p.save();
    p.rotate(deg);
    const bool major = (deg % 30 == 0);
    p.setPen(QPen(major ? QColor(0x00, 0xD1, 0xFF) : QColor(0x7B, 0x91, 0xAD),
                  major ? 1.6 : 1.0));
    p.drawLine(QPointF(0.0, -innerR),
               QPointF(0.0, -innerR + (major ? 7.0 : 4.0)));
    p.restore();
  }

  // 随横滚角旋转的顶部三角指针
  p.save();
  p.rotate(-static_cast<double>(rollDeg_));
  QPolygonF pointer;
  pointer << QPointF(0.0, -innerR + 2.0) << QPointF(-4.5, -innerR + 9.0)
          << QPointF(4.5, -innerR + 9.0);
  p.setPen(Qt::NoPen);
  p.setBrush(QColor(0xFA, 0xAD, 0x14));
  p.drawPolygon(pointer);
  p.restore();

  // 4. 居中固定的机身参考符号
  p.setPen(QPen(QColor(0x00, 0xD1, 0xFF), 2.4, Qt::SolidLine, Qt::RoundCap,
                Qt::RoundJoin));
  p.drawLine(QPointF(-24.0, 0.0), QPointF(-8.0, 0.0));
  p.drawLine(QPointF(-8.0, 0.0), QPointF(-8.0, 5.0));
  p.drawLine(QPointF(8.0, 0.0), QPointF(24.0, 0.0));
  p.drawLine(QPointF(8.0, 0.0), QPointF(8.0, 5.0));
  p.setBrush(QColor(0x00, 0xD1, 0xFF));
  p.drawEllipse(QPointF(0.0, 0.0), 2.8, 2.8);

  // 5. 表盘底部偏航航向角读数框
  const QRectF yawBox(-28.0, innerR - 20.0, 56.0, 15.0);
  p.setPen(QPen(QColor(0x2D, 0x40, 0x58), 1.0));
  p.setBrush(QColor(0x0C, 0x12, 0x1B, 220));
  p.drawRoundedRect(yawBox, 3.0, 3.0);
  p.setPen(QColor(0x00, 0xD1, 0xFF));
  p.setFont(QFont(QStringLiteral("Consolas"), 8, QFont::Bold));
  p.drawText(
      yawBox, Qt::AlignCenter,
      QStringLiteral("HDG %1°").arg(static_cast<int>(std::round(yawDeg_)) % 360,
                                    3, 10, QLatin1Char('0')));
  p.restore();

  // 内圈收边圆环
  p.setPen(QPen(QColor(0x2D, 0x3D, 0x55), 1.4));
  p.setBrush(Qt::NoBrush);
  p.drawEllipse(center, innerR, innerR);
}

AttitudeMonitorCard::AttitudeMonitorCard(QWidget *parent) : QFrame(parent) {
  setProperty("card", true);

  auto *root = new QVBoxLayout(this);
  root->setContentsMargins(10, 8, 10, 10);
  root->setSpacing(6);

  auto *header = new QHBoxLayout();
  auto *title = new QLabel(QStringLiteral("六轴姿态 · MPU6050"), this);
  title->setProperty("role", QStringLiteral("cardTitle"));
  auto *sub = new QLabel(QStringLiteral("30 Hz 姿态解算"), this);
  sub->setProperty("role", QStringLiteral("subtitle"));
  header->addWidget(title);
  header->addStretch(1);
  header->addWidget(sub);
  root->addLayout(header);

  auto *body = new QHBoxLayout();
  body->setSpacing(10);

  indicator_ = new AttitudeIndicatorWidget(this);
  body->addWidget(indicator_, 5);

  auto *metricsCol = new QVBoxLayout();
  metricsCol->setSpacing(6);

  const auto makeMetricBox = [this](const QString &name, QLabel *&valueOut) {
    auto *box = new QFrame(this);
    box->setStyleSheet(
        QStringLiteral("QFrame { background-color: #141A24; border: 1px solid "
                       "#283347; border-radius: 4px; }"));
    auto *l = new QVBoxLayout(box);
    l->setContentsMargins(8, 4, 8, 4);
    l->setSpacing(1);

    auto *k = new QLabel(name, box);
    k->setProperty("role", QStringLiteral("subtitle"));
    valueOut = new QLabel(QStringLiteral("0.0°"), box);
    valueOut->setProperty("role", QStringLiteral("monoValue"));
    l->addWidget(k);
    l->addWidget(valueOut);
    return box;
  };

  metricsCol->addWidget(
      makeMetricBox(QStringLiteral("ROLL (横滚)"), rollValue_));
  metricsCol->addWidget(
      makeMetricBox(QStringLiteral("PITCH (俯仰)"), pitchValue_));
  metricsCol->addWidget(makeMetricBox(QStringLiteral("YAW (偏航)"), yawValue_));

  accelLabel_ = new QLabel(QStringLiteral("ACC:  0.00,  0.00,  1.00 g"), this);
  accelLabel_->setProperty("role", QStringLiteral("metricChip"));
  gyroLabel_ = new QLabel(QStringLiteral("GYR:  0.0,   0.0,   0.0 °/s"), this);
  gyroLabel_->setProperty("role", QStringLiteral("metricChip"));

  metricsCol->addWidget(accelLabel_);
  metricsCol->addWidget(gyroLabel_);
  metricsCol->addStretch(1);

  body->addLayout(metricsCol, 5);
  root->addLayout(body, 1);
}

void AttitudeMonitorCard::updateAttitude(
    const core::ImuAttitudeData &attitude) {
  indicator_->setAttitude(attitude.rollDeg, attitude.pitchDeg, attitude.yawDeg);

  rollValue_->setText(QStringLiteral("%1°").arg(attitude.rollDeg, 0, 'f', 1));
  pitchValue_->setText(QStringLiteral("%1°").arg(attitude.pitchDeg, 0, 'f', 1));
  yawValue_->setText(QStringLiteral("%1°").arg(attitude.yawDeg, 0, 'f', 1));

  accelLabel_->setText(QStringLiteral("ACC: %1, %2, %3 g")
                           .arg(attitude.accelXG, 5, 'f', 2)
                           .arg(attitude.accelYG, 5, 'f', 2)
                           .ar g(attitude.accelZG, 5, 'f', 2));
  gyroLabel_->setText(QStringLiteral("GYR: %1, %2, %3 °/s")
                          .arg(attitude.gyroXDps, 5, 'f', 1)
                          .arg(attitude.gyroYDps, 5, 'f', 1)
                          .arg(attitude.gyroZDps, 5, 'f', 1));
}

} // namespace ui
