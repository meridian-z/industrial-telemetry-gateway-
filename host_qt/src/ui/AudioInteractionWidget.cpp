#include "AudioInteractionWidget.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QPushButton>
#include <QSlider>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>

namespace ui {

AudioWaveformMeter::AudioWaveformMeter(QWidget* parent)
    : QWidget(parent) {
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    rmsHistory_.assign(kHistoryLength, 0.04f);
}

QSize AudioWaveformMeter::minimumSizeHint() const {
    return QSize(240, 86);
}

QSize AudioWaveformMeter::sizeHint() const {
    return QSize(360, 102);
}

void AudioWaveformMeter::pushSample(
    float rmsLevel,
    float peakLevel,
    float dbSpl,
    bool vadActive,
    bool noiseAlarm) {
    currentRms_ = std::clamp(rmsLevel, 0.0f, 1.0f);
    currentPeak_ = std::clamp(peakLevel, 0.0f, 1.0f);
    // 峰值保持带 0.94 指数衰减，便于观察瞬态尖峰
    heldPeak_ = std::max(currentPeak_, heldPeak_ * 0.94f);
    currentDbSpl_ = dbSpl;
    vadActive_ = vadActive;
    noiseAlarm_ = noiseAlarm;

    if (rmsHistory_.size() >= kHistoryLength) {
        rmsHistory_.pop_front();
    }
    rmsHistory_.push_back(currentRms_);
    update();
}

void AudioWaveformMeter::clearSamples() {
    rmsHistory_.assign(kHistoryLength, 0.02f);
    currentRms_ = 0.0f;
    currentPeak_ = 0.0f;
    heldPeak_ = 0.0f;
    currentDbSpl_ = 35.0f;
    vadActive_ = false;
    noiseAlarm_ = false;
    update();
}

void AudioWaveformMeter::paintEvent(QPaintEvent* /*event*/) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    const QRectF frameRect = QRectF(rect()).adjusted(1.0, 1.0, -1.0, -1.0);
    p.setPen(QPen(QColor(0x28, 0x33, 0x47), 1.0));
    p.setBrush(QColor(0x0E, 0x13, 0x1C));
    p.drawRoundedRect(frameRect, 4.0, 4.0);

    // 1. 上半部：28 段 LED 风格分贝电平条（绿 -> 黄 -> 红，含峰值保持灯珠）
    const QRectF meterRect(frameRect.left() + 8.0, frameRect.top() + 8.0, frameRect.width() - 16.0, 14.0);
    constexpr int kSegments = 28;
    const double gap = 2.0;
    const double segW = (meterRect.width() - gap * (kSegments - 1)) / static_cast<double>(kSegments);
    const int litCount = static_cast<int>(std::round(currentRms_ * kSegments));
    const int peakSeg = std::clamp(static_cast<int>(std::round(heldPeak_ * (kSegments - 1))), 0, kSegments - 1);

    for (int i = 0; i < kSegments; ++i) {
        const double x = meterRect.left() + static_cast<double>(i) * (segW + gap);
        const QRectF segRect(x, meterRect.top(), segW, meterRect.height());

        QColor segColor(0x22, 0xC5, 0x5E);
        if (i >= static_cast<int>(kSegments * 0.80)) {
            segColor = QColor(0xFF, 0x4D, 0x4F);
        } else if (i >= static_cast<int>(kSegments * 0.58)) {
            segColor = QColor(0xFA, 0xAD, 0x14);
        }

        if (i < litCount || i == peakSeg) {
            p.setBrush(segColor);
        } else {
            segColor.setAlpha(35);
            p.setBrush(segColor);
        }
        p.setPen(Qt::NoPen);
        p.drawRoundedRect(segRect, 1.5, 1.5);
    }

    // 2. 下半部：上下对称的实时滚动声学包络波形
    const QRectF waveRect(
        frameRect.left() + 8.0,
        meterRect.bottom() + 8.0,
        frameRect.width() - 16.0,
        frameRect.bottom() - meterRect.bottom() - 14.0);
    if (waveRect.height() < 16.0 || rmsHistory_.empty()) {
        return;
    }

    const double midY = waveRect.center().y();
    p.setPen(QPen(QColor(0x24, 0x31, 0x45), 1.0, Qt::DashLine));
    p.drawLine(QPointF(waveRect.left(), midY), QPointF(waveRect.right(), midY));

    const double stepX = waveRect.width() / static_cast<double>(std::max<std::size_t>(1, rmsHistory_.size() - 1));
    const double maxAmp = waveRect.height() * 0.45;

    QPainterPath upperPath;
    QPainterPath mirrorFill;
    for (std::size_t i = 0; i < rmsHistory_.size(); ++i) {
        const double x = waveRect.left() + static_cast<double>(i) * stepX;
        const double env = static_cast<double>(rmsHistory_[i]);
        // 叠加轻微正弦载波调制，使 RMS 包络呈现更接近真实声波的纹理
        const double carrier = 0.65 + 0.35 * std::sin(static_cast<double>(i) * 0.85);
        const double amp = env * carrier * maxAmp;
        const double yTop = midY - amp;
        if (i == 0) {
            upperPath.moveTo(x, yTop);
            mirrorFill.moveTo(x, yTop);
        } else {
            upperPath.lineTo(x, yTop);
            mirrorFill.lineTo(x, yTop);
        }
    }
    for (std::size_t idx = rmsHistory_.size(); idx > 0; --idx) {
        const std::size_t i = idx - 1;
        const double x = waveRect.left() + static_cast<double>(i) * stepX;
        const double env = static_cast<double>(rmsHistory_[i]);
        const double carrier = 0.65 + 0.35 * std::sin(static_cast<double>(i) * 0.85);
        const double amp = env * carrier * maxAmp;
        mirrorFill.lineTo(x, midY + amp);
    }
    mirrorFill.closeSubpath();

    QColor waveColor = noiseAlarm_ ? QColor(0xFF, 0x4D, 0x4F) : QColor(0x00, 0xD1, 0xFF);
    QColor fillColor = waveColor;
    fillColor.setAlpha(55);
    p.setPen(Qt::NoPen);
    p.setBrush(fillColor);
    p.drawPath(mirrorFill);

    p.setPen(QPen(waveColor, 1.5));
    p.setBrush(Qt::NoBrush);
    p.drawPath(upperPath);
}

AudioInteractionWidget::AudioInteractionWidget(QWidget* parent)
    : QFrame(parent) {
    setProperty("card", true);

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(10, 8, 10, 10);
    root->setSpacing(8);

    // 标题与声压/VAD/功放状态徽标栏
    auto* header = new QHBoxLayout();
    auto* title = new QLabel(QStringLiteral("声学双向交互 · INMP441 麦克风 / MAX98357A 功放"), this);
    title->setProperty("role", QStringLiteral("cardTitle"));

    dbLabel_ = new QLabel(QStringLiteral("--.- dB SPL"), this);
    dbLabel_->setProperty("role", QStringLiteral("metricChip"));

    vadBadge_ = new QLabel(QStringLiteral("VAD IDLE"), this);
    vadBadge_->setProperty("role", QStringLiteral("metricChip"));

    speakerStateLabel_ = new QLabel(QStringLiteral("SPK: IDLE"), this);
    speakerStateLabel_->setProperty("role", QStringLiteral("metricChip"));

    header->addWidget(title);
    header->addStretch(1);
    header->addWidget(dbLabel_);
    header->addWidget(vadBadge_);
    header->addWidget(speakerStateLabel_);
    root->addLayout(header);

    // 实时 QPainter 麦克风电平条与滚动波形
    meter_ = new AudioWaveformMeter(this);
    root->addWidget(meter_, 1);

    // 底部下行控制栏（音量滑块 + 告警音/蜂鸣测试/静音按钮）
    auto* ctrlRow = new QHBoxLayout();
    ctrlRow->setSpacing(8);

    auto* volTitle = new QLabel(QStringLiteral("喇叭音量:"), this);
    volTitle->setProperty("role", QStringLiteral("subtitle"));

    volumeSlider_ = new QSlider(Qt::Horizontal, this);
    volumeSlider_->setRange(0, 100);
    volumeSlider_->setValue(72);
    volumeSlider_->setMinimumWidth(110);

    volumeValueLabel_ = new QLabel(QStringLiteral("72%"), this);
    volumeValueLabel_->setProperty("role", QStringLiteral("metricChip"));
    volumeValueLabel_->setFixedWidth(44);
    volumeValueLabel_->setAlignment(Qt::AlignCenter);

    alarmToneBtn_ = new QPushButton(QStringLiteral("播放告警音"), this);
    alarmToneBtn_->setProperty("role", QStringLiteral("danger"));

    beepTestBtn_ = new QPushButton(QStringLiteral("蜂鸣测试"), this);
    beepTestBtn_->setProperty("role", QStringLiteral("primary"));

    muteBtn_ = new QPushButton(QStringLiteral("静音"), this);
    muteBtn_->setCheckable(true);
    muteBtn_->setProperty("role", QStringLiteral("warning"));

    ctrlRow->addWidget(volTitle);
    ctrlRow->addWidget(volumeSlider_, 1);
    ctrlRow->addWidget(volumeValueLabel_);
    ctrlRow->addSpacing(6);
    ctrlRow->addWidget(alarmToneBtn_);
    ctrlRow->addWidget(beepTestBtn_);
    ctrlRow->addWidget(muteBtn_);
    root->addLayout(ctrlRow);

    // 拖动过程仅更新百分比显示，松手时再下发音量控制指令，避免指令风暴
    connect(volumeSlider_, &QSlider::valueChanged, this, [this](int val) {
        volumeValueLabel_->setText(QStringLiteral("%1%").arg(val));
    });

    connect(volumeSlider_, &QSlider::sliderReleased, this, [this]() {
        core::AudioControlCommandData cmd;
        cmd.action = core::AudioAction::SetVolume;
        cmd.volumePct = static_cast<std::uint8_t>(volumeSlider_->value());
        cmd.durationMs = 0;
        cmd.toneFreqHz = 0;
        emit audioCommandRequested(cmd);
    });

    connect(alarmToneBtn_, &QPushButton::clicked, this, [this]() {
        core::AudioControlCommandData cmd;
        cmd.action = core::AudioAction::PlayAlarmTone;
        cmd.toneFreqHz = 1800;
        cmd.durationMs = 3000;
        cmd.volumePct = static_cast<std::uint8_t>(volumeSlider_->value());
        cmd.highInterrupt = true;
        emit audioCommandRequested(cmd);
    });

    connect(beepTestBtn_, &QPushButton::clicked, this, [this]() {
        core::AudioControlCommandData cmd;
        cmd.action = core::AudioAction::PlayAlarmTone;
        cmd.toneFreqHz = 1000;
        cmd.durationMs = 450;
        cmd.volumePct = static_cast<std::uint8_t>(volumeSlider_->value());
        cmd.highInterrupt = false;
        emit audioCommandRequested(cmd);
    });

    connect(muteBtn_, &QPushButton::toggled, this, [this](bool checked) {
        muted_ = checked;
        muteBtn_->setText(checked ? QStringLiteral("取消静音") : QStringLiteral("静音"));

        core::AudioControlCommandData cmd;
        cmd.action = checked ? core::AudioAction::Mute : core::AudioAction::Unmute;
        cmd.volumePct = static_cast<std::uint8_t>(volumeSlider_->value());
        cmd.durationMs = 0;
        cmd.toneFreqHz = 0;
        emit audioCommandRequested(cmd);
    });
}

void AudioInteractionWidget::updateAudioStatus(const core::AudioStatusData& status) {
    meter_->pushSample(status.rmsLevel, status.peakLevel, status.micDbSpl, status.vadActive, status.noiseAlarm);

    dbLabel_->setText(QStringLiteral("%1 dB SPL (%2 dBFS)")
                          .arg(status.micDbSpl, 4, 'f', 1)
                          .arg(status.micDbfs, 5, 'f', 1));

    if (status.noiseAlarm) {
        vadBadge_->setText(QStringLiteral("NOISE ALARM"));
        vadBadge_->setStyleSheet(QStringLiteral("color: #FF4D4F; border-color: #FF4D4F;"));
    } else if (status.vadActive) {
        vadBadge_->setText(QStringLiteral("VAD ACTIVE"));
        vadBadge_->setStyleSheet(QStringLiteral("color: #22C55E; border-color: #22C55E;"));
    } else {
        vadBadge_->setText(QStringLiteral("VAD IDLE"));
        vadBadge_->setStyleSheet(QString());
    }

    speakerStateLabel_->setText(QStringLiteral("SPK: %1").arg(core::speakerStateName(status.speakerState)));
    if (status.speakerState == core::SpeakerState::PlayingTone) {
        speakerStateLabel_->setStyleSheet(QStringLiteral("color: #FAAD14; border-color: #FAAD14;"));
    } else if (status.speakerState == core::SpeakerState::Muted) {
        speakerStateLabel_->setStyleSheet(QStringLiteral("color: #FF4D4F; border-color: #FF4D4F;"));
    } else {
        speakerStateLabel_->setStyleSheet(QString());
    }
}

void AudioInteractionWidget::resetDisplay() {
    meter_->clearSamples();
    dbLabel_->setText(QStringLiteral("--.- dB SPL"));
    vadBadge_->setText(QStringLiteral("VAD IDLE"));
    vadBadge_->setStyleSheet(QString());
    speakerStateLabel_->setText(QStringLiteral("SPK: IDLE"));
    speakerStateLabel_->setStyleSheet(QString());
}

} // namespace ui
