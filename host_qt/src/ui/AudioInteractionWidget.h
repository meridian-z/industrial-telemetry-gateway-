#pragma once

#include "TelemetryTypes.h"

#include <QFrame>
#include <QWidget>
#include <deque>

class QLabel;
class QPushButton;
class QSlider;

namespace ui {

// 声学电平与波形仪表：上部为分段 LED 音量条（带峰值保持），下部为镜像滚动声学包络波形
class AudioWaveformMeter final : public QWidget {
    Q_OBJECT

public:
    explicit AudioWaveformMeter(QWidget* parent = nullptr);
    ~AudioWaveformMeter() override = default;

    [[nodiscard]] QSize minimumSizeHint() const override;
    [[nodiscard]] QSize sizeHint() const override;

    void pushSample(float rmsLevel, float peakLevel, float dbSpl, bool vadActive, bool noiseAlarm);
    void clearSamples();

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    static constexpr std::size_t kHistoryLength = 96;
    std::deque<float> rmsHistory_;
    float currentRms_{0.0f};
    float currentPeak_{0.0f};
    float heldPeak_{0.0f};
    float currentDbSpl_{38.0f};
    bool vadActive_{false};
    bool noiseAlarm_{false};
};

// 声学双向交互卡片：展示上行麦克风状态与波形，并提供功放音量及告警音下行控制
class AudioInteractionWidget final : public QFrame {
    Q_OBJECT

public:
    explicit AudioInteractionWidget(QWidget* parent = nullptr);
    ~AudioInteractionWidget() override = default;

public slots:
    void updateAudioStatus(const core::AudioStatusData& status);
    void resetDisplay();

signals:
    void audioCommandRequested(const core::AudioControlCommandData& command);

private:
    AudioWaveformMeter* meter_{nullptr};
    QLabel* dbLabel_{nullptr};
    QLabel* vadBadge_{nullptr};
    QLabel* speakerStateLabel_{nullptr};
    QSlider* volumeSlider_{nullptr};
    QLabel* volumeValueLabel_{nullptr};
    QPushButton* alarmToneBtn_{nullptr};
    QPushButton* beepTestBtn_{nullptr};
    QPushButton* muteBtn_{nullptr};
    bool muted_{false};
};

} // namespace ui
