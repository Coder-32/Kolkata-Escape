#include "RaceInputManager.h"

#include <QEvent>
#include <QKeyEvent>
#include <QQuickWindow>
#include <QStringList>

namespace race {

RaceInputManager::RaceInputManager(QObject *parent)
    : QObject(parent) {
    // Player 1: WASD + Space (Drift) + E (Nitro) + Q (Buy Nitro) + F (EMP) + G (Counter) + R (Reset)
    m_bindings[0].throttleKey = Qt::Key_W;
    m_bindings[0].brakeKey = Qt::Key_S;
    m_bindings[0].steerLeftKey = Qt::Key_A;
    m_bindings[0].steerRightKey = Qt::Key_D;
    m_bindings[0].handbrakeKey = Qt::Key_Space;
    m_bindings[0].nitroKey = Qt::Key_E;
    m_bindings[0].buyNitroKey = Qt::Key_Q;
    m_bindings[0].empAttackKey = Qt::Key_F;
    m_bindings[0].empCounterKey = Qt::Key_G;
    m_bindings[0].resetKey = Qt::Key_R;
    m_bindings[0].cameraKey = Qt::Key_Tab;

    // Player 2: Arrows + Enter (Drift) + Numpad0 (Nitro) + RShift (Buy Nitro) + RCtrl (EMP) + Numpad1/RAlt (Counter) + Backspace (Reset)
    m_bindings[1].throttleKey = Qt::Key_Up;
    m_bindings[1].brakeKey = Qt::Key_Down;
    m_bindings[1].steerLeftKey = Qt::Key_Left;
    m_bindings[1].steerRightKey = Qt::Key_Right;
    m_bindings[1].handbrakeKey = Qt::Key_Return;
    m_bindings[1].handbrakeAltKey = Qt::Key_Enter;
    m_bindings[1].nitroKey = Qt::Key_0;
    m_bindings[1].nitroRequiresKeypad = true;
    m_bindings[1].buyNitroKey = Qt::Key_Shift;
    m_bindings[1].empAttackKey = Qt::Key_Control;
    m_bindings[1].empCounterKey = Qt::Key_1;
    m_bindings[1].empCounterRequiresKeypad = true;
    m_bindings[1].resetKey = Qt::Key_Backspace;
    m_bindings[1].cameraKey = Qt::Key_Slash;
}

void RaceInputManager::attachWindow(QQuickWindow *window) {
    if (m_window == window) return;
    if (m_window) {
        m_window->removeEventFilter(this);
    }
    m_window = window;
    if (m_window) {
        m_window->installEventFilter(this);
    }
}

void RaceInputManager::setActive(bool active) {
    if (m_active == active) return;
    m_active = active;
    if (!m_active) {
        clearAllInputs();
    }
    emit activeChanged();
}

void RaceInputManager::clearAllInputs() {
    m_pressedKeys.clear();
    m_numpad0Held = false;
    m_numpad1Held = false;
    m_rightShiftHeld = false;
    m_rightCtrlHeld = false;
    m_rightAltHeld = false;
    m_state[0] = PlayerControlState{};
    m_state[1] = PlayerControlState{};
    m_pendingCamCycle[0] = false;
    m_pendingCamCycle[1] = false;
    emit stateChanged();
}

bool RaceInputManager::consumeBuyNitroRequest(int index) {
    const int i = (index == 1) ? 1 : 0;
    const bool b = m_state[i].buyNitroPressed;
    m_state[i].buyNitroPressed = false;
    return b;
}

bool RaceInputManager::consumeEmpAttackRequest(int index) {
    const int i = (index == 1) ? 1 : 0;
    const bool b = m_state[i].empAttackPressed;
    m_state[i].empAttackPressed = false;
    return b;
}

bool RaceInputManager::consumeEmpCounterRequest(int index) {
    const int i = (index == 1) ? 1 : 0;
    const bool b = m_state[i].empCounterPressed;
    m_state[i].empCounterPressed = false;
    return b;
}

bool RaceInputManager::consumeResetRequest(int index) {
    const int i = (index == 1) ? 1 : 0;
    const bool r = m_state[i].resetPressed;
    m_state[i].resetPressed = false;
    return r;
}

bool RaceInputManager::consumeCameraCycleRequest(int index) {
    const int i = (index == 1) ? 1 : 0;
    const bool c = m_pendingCamCycle[i];
    m_pendingCamCycle[i] = false;
    return c;
}

void RaceInputManager::setBindings(int playerIndex, const PlayerKeyBindings &bindings) {
    m_bindings[playerIndex == 1 ? 1 : 0] = bindings;
}

void RaceInputManager::applyGamepadInput(int playerIndex, float throttle, float brake, float steer,
                                           bool handbrake, bool nitro) {
    const int i = (playerIndex == 1) ? 1 : 0;
    m_state[i].throttle = throttle > 0.15f;
    m_state[i].brake = brake > 0.15f;
    m_state[i].steerLeft = steer < -0.15f;
    m_state[i].steerRight = steer > 0.15f;
    m_state[i].handbrake = handbrake;
    m_state[i].nitro = nitro;
    emit stateChanged();
}

bool RaceInputManager::isNumpad0Event(const QKeyEvent *ke) const {
    if (!ke) return false;
    const quint32 vk = ke->nativeVirtualKey();
    const quint32 sc = ke->nativeScanCode();
    const bool keypadMod = (ke->modifiers() & Qt::KeypadModifier) != 0;
    // Windows VK_NUMPAD0 = 0x60 (96); NumLock-off Insert on numpad has sc == 0x52 (82) and vk == 0x2D without E0 flag
    if (vk == 0x60) return true;
    if (ke->key() == Qt::Key_0 && keypadMod) return true;
    if (ke->key() == Qt::Key_Insert && (keypadMod || sc == 0x52)) return true;
    return false;
}

bool RaceInputManager::isNumpad1OrRightAltEvent(const QKeyEvent *ke) const {
    if (!ke) return false;
    const quint32 vk = ke->nativeVirtualKey();
    const quint32 sc = ke->nativeScanCode();
    const bool keypadMod = (ke->modifiers() & Qt::KeypadModifier) != 0;
    // Windows VK_NUMPAD1 = 0x61 (97), NumLock-off End on numpad sc == 0x4F (79), Right Alt VK_RMENU = 0xA5
    if (vk == 0x61 || vk == 0xA5) return true;
    if (ke->key() == Qt::Key_1 && keypadMod) return true;
    if (ke->key() == Qt::Key_End && (keypadMod || sc == 0x4F)) return true;
    return false;
}

bool RaceInputManager::isRightShiftEvent(const QKeyEvent *ke) const {
    if (!ke) return false;
    const quint32 vk = ke->nativeVirtualKey();
    const quint32 sc = ke->nativeScanCode();
    if (vk == 0xA1 || sc == 54) return true;
    if (vk == 0xA0 || sc == 42) return false;
    return false;
}

bool RaceInputManager::isRightCtrlEvent(const QKeyEvent *ke) const {
    if (!ke) return false;
    const quint32 vk = ke->nativeVirtualKey();
    const quint32 sc = ke->nativeScanCode();
    if (vk == 0xA3) return true;
    if (vk == 0xA2) return false;
    if (sc > 0xFF) return true; // Extended scan code 0xE01D
    return false;
}

bool RaceInputManager::eventFilter(QObject *watched, QEvent *event) {
    Q_UNUSED(watched);
    if (!m_active) return false;

    if (event->type() == QEvent::WindowDeactivate || event->type() == QEvent::FocusOut) {
        clearAllInputs();
        return false;
    }

    if (event->type() == QEvent::KeyPress) {
        QKeyEvent *ke = static_cast<QKeyEvent *>(event);
        if (ke->isAutoRepeat()) return true; // Prevent auto-repeat from spamming abilities or purchases
        return handleKeyEvent(ke, true);
    }

    if (event->type() == QEvent::KeyRelease) {
        QKeyEvent *ke = static_cast<QKeyEvent *>(event);
        if (ke->isAutoRepeat()) return true;
        return handleKeyEvent(ke, false);
    }

    return false;
}

bool RaceInputManager::handleKeyEvent(QKeyEvent *ke, bool pressed) {
    const int key = ke->key();

    if (pressed) {
        if (key == Qt::Key_Escape) {
            clearAllInputs();
            emit pauseRequested();
            return true;
        }
        if (key == Qt::Key_F3) {
            emit togglePerfOverlayRequested();
            return true;
        }
    }

    // Track P2 Numpad / Right-side modifiers distinctly from top-row numbers & Left modifiers
    if (isNumpad0Event(ke)) {
        m_numpad0Held = pressed;
    } else if (isNumpad1OrRightAltEvent(ke)) {
        if (ke->nativeVirtualKey() == 0xA5) m_rightAltHeld = pressed;
        else m_numpad1Held = pressed;
        if (pressed) m_state[1].empCounterPressed = true;
    } else if (key == Qt::Key_Shift) {
        if (isRightShiftEvent(ke)) {
            m_rightShiftHeld = pressed;
            if (pressed) m_state[1].buyNitroPressed = true;
        }
    } else if (key == Qt::Key_Control) {
        if (isRightCtrlEvent(ke)) {
            m_rightCtrlHeld = pressed;
            if (pressed) m_state[1].empAttackPressed = true;
        }
    } else {
        // Guard against top-row Key_0 / Key_1 accidentally activating P2 keypad bindings
        if (pressed) m_pressedKeys.insert(key);
        else m_pressedKeys.remove(key);

        if (pressed) {
            // Player 1 one-shot actions (auto-repeat blocked above)
            if (key == m_bindings[0].buyNitroKey) m_state[0].buyNitroPressed = true;
            if (key == m_bindings[0].empAttackKey) m_state[0].empAttackPressed = true;
            if (key == m_bindings[0].empCounterKey) m_state[0].empCounterPressed = true;
            if (key == m_bindings[0].resetKey) m_state[0].resetPressed = true;
            if (key == m_bindings[0].cameraKey || key == Qt::Key_C) m_pendingCamCycle[0] = true;

            // Player 2 non-modifier one-shot actions
            if (key == m_bindings[1].resetKey) m_state[1].resetPressed = true;
            if (key == m_bindings[1].cameraKey || key == Qt::Key_Period || key == Qt::Key_PageDown) m_pendingCamCycle[1] = true;

            // Support custom remaps if user changed P2 nitro/counter to non-keypad keys
            if (!m_bindings[1].nitroRequiresKeypad && key == m_bindings[1].nitroKey) {
                m_numpad0Held = true;
            }
            if (!m_bindings[1].empCounterRequiresKeypad && key == m_bindings[1].empCounterKey) {
                m_state[1].empCounterPressed = true;
            }
        } else {
            if (!m_bindings[1].nitroRequiresKeypad && key == m_bindings[1].nitroKey) {
                m_numpad0Held = false;
            }
        }
    }

    updatePlayerStateFromKeys();
    return true;
}

void RaceInputManager::updatePlayerStateFromKeys() {
    // Player 1
    {
        const auto &b = m_bindings[0];
        m_state[0].throttle = m_pressedKeys.contains(b.throttleKey);
        m_state[0].brake = m_pressedKeys.contains(b.brakeKey);
        m_state[0].steerLeft = m_pressedKeys.contains(b.steerLeftKey);
        m_state[0].steerRight = m_pressedKeys.contains(b.steerRightKey);
        m_state[0].handbrake = m_pressedKeys.contains(b.handbrakeKey) ||
                               (b.handbrakeAltKey != 0 && m_pressedKeys.contains(b.handbrakeAltKey));
        m_state[0].nitro = m_pressedKeys.contains(b.nitroKey);
    }

    // Player 2
    {
        const auto &b = m_bindings[1];
        m_state[1].throttle = m_pressedKeys.contains(b.throttleKey);
        m_state[1].brake = m_pressedKeys.contains(b.brakeKey);
        m_state[1].steerLeft = m_pressedKeys.contains(b.steerLeftKey);
        m_state[1].steerRight = m_pressedKeys.contains(b.steerRightKey);
        m_state[1].handbrake = m_pressedKeys.contains(b.handbrakeKey) ||
                               (b.handbrakeAltKey != 0 && m_pressedKeys.contains(b.handbrakeAltKey));
        m_state[1].nitro = b.nitroRequiresKeypad ? m_numpad0Held : m_pressedKeys.contains(b.nitroKey);
    }

    emit stateChanged();
}

QString RaceInputManager::p1ActiveKeysSummary() const {
    QStringList list;
    if (m_state[0].throttle) list << QStringLiteral("W");
    if (m_state[0].brake) list << QStringLiteral("S");
    if (m_state[0].steerLeft) list << QStringLiteral("A");
    if (m_state[0].steerRight) list << QStringLiteral("D");
    if (m_state[0].handbrake) list << QStringLiteral("SPACE");
    if (m_state[0].nitro) list << QStringLiteral("E");
    return list.isEmpty() ? QStringLiteral("-") : list.join(QLatin1Char('+'));
}

QString RaceInputManager::p2ActiveKeysSummary() const {
    QStringList list;
    if (m_state[1].throttle) list << QStringLiteral("UP");
    if (m_state[1].brake) list << QStringLiteral("DOWN");
    if (m_state[1].steerLeft) list << QStringLiteral("LEFT");
    if (m_state[1].steerRight) list << QStringLiteral("RIGHT");
    if (m_state[1].handbrake) list << QStringLiteral("ENTER");
    if (m_state[1].nitro) list << QStringLiteral("NUM0");
    return list.isEmpty() ? QStringLiteral("-") : list.join(QLatin1Char('+'));
}

} // namespace race
