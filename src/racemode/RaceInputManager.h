#pragma once

#include <QObject>
#include <QSet>
#include <QString>

class QEvent;
class QKeyEvent;
class QQuickWindow;

namespace race {

struct PlayerControlState {
    bool throttle = false;
    bool brake = false;
    bool steerLeft = false;
    bool steerRight = false;
    bool handbrake = false;
    bool nitro = false;
    bool buyNitroPressed = false;
    bool empAttackPressed = false;
    bool empCounterPressed = false;
    bool resetPressed = false;
};

struct PlayerKeyBindings {
    int throttleKey = 0;
    int brakeKey = 0;
    int steerLeftKey = 0;
    int steerRightKey = 0;
    int handbrakeKey = 0;
    int handbrakeAltKey = 0;
    int nitroKey = 0;
    bool nitroRequiresKeypad = false;
    int buyNitroKey = 0;
    int empAttackKey = 0;
    int empCounterKey = 0;
    bool empCounterRequiresKeypad = false;
    int resetKey = 0;
    int cameraKey = 0;
};

class RaceInputManager : public QObject {
    Q_OBJECT

    Q_PROPERTY(bool active READ active NOTIFY activeChanged)
    Q_PROPERTY(QString p1ActiveKeysSummary READ p1ActiveKeysSummary NOTIFY stateChanged)
    Q_PROPERTY(QString p2ActiveKeysSummary READ p2ActiveKeysSummary NOTIFY stateChanged)

public:
    explicit RaceInputManager(QObject *parent = nullptr);

    void attachWindow(QQuickWindow *window);
    void setActive(bool active);
    bool active() const { return m_active; }

    void clearAllInputs();

    const PlayerControlState &playerState(int index) const { return m_state[index == 1 ? 1 : 0]; }
    bool consumeBuyNitroRequest(int index);
    bool consumeEmpAttackRequest(int index);
    bool consumeEmpCounterRequest(int index);
    bool consumeResetRequest(int index);
    bool consumeCameraCycleRequest(int index);

    void setBindings(int playerIndex, const PlayerKeyBindings &bindings);
    const PlayerKeyBindings &bindings(int playerIndex) const { return m_bindings[playerIndex == 1 ? 1 : 0]; }
    void applyGamepadInput(int playerIndex, float throttle, float brake, float steer, bool handbrake, bool nitro);

    QString p1ActiveKeysSummary() const;
    QString p2ActiveKeysSummary() const;

signals:
    void activeChanged();
    void stateChanged();
    void pauseRequested();
    void togglePerfOverlayRequested();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    bool handleKeyEvent(QKeyEvent *ke, bool pressed);
    void updatePlayerStateFromKeys();
    bool isNumpad0Event(const QKeyEvent *ke) const;
    bool isNumpad1OrRightAltEvent(const QKeyEvent *ke) const;
    bool isRightShiftEvent(const QKeyEvent *ke) const;
    bool isRightCtrlEvent(const QKeyEvent *ke) const;

    QQuickWindow *m_window = nullptr;
    bool m_active = false;

    PlayerKeyBindings m_bindings[2];
    PlayerControlState m_state[2];
    bool m_pendingCamCycle[2] = {false, false};

    QSet<int> m_pressedKeys;
    bool m_numpad0Held = false;
    bool m_numpad1Held = false;
    bool m_rightShiftHeld = false;
    bool m_rightCtrlHeld = false;
    bool m_rightAltHeld = false;
};

} // namespace race
