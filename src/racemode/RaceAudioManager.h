#pragma once

#include <QObject>

namespace race {

class RaceAudioManager : public QObject {
    Q_OBJECT

public:
    explicit RaceAudioManager(QObject *parent = nullptr);
    ~RaceAudioManager() override;

    void setEnabled(bool enabled);
    bool isEnabled() const { return m_enabled; }

    void playCountdownBeep(bool isGo);
    void playCollisionHit(float intensity01);
    void playNitroBurst();
    void playCoinPickup();
    void playPurchaseSuccess();
    void playEmpPulse();
    void playEmpCounter();
    void playInsufficientCoins();
    void playFinishFanfare();
    void updateEngineFeedback(float p1Rpm, float p2Rpm, bool p1Nitro, bool p2Nitro);
    void stopAll();

private:
    void playTone(float freqHz, int durationMs, float amplitude);

    bool m_enabled = true;
    struct Impl;
    Impl *m_impl = nullptr;
};

} // namespace race
