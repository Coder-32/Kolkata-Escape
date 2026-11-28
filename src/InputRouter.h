#pragma once

#include <QObject>
#include <QString>

class GameManager;

class InputRouter : public QObject {
    Q_OBJECT

    Q_PROPERTY(QString activeTarget READ activeTarget NOTIFY routingChanged)
    Q_PROPERTY(QString gameStateName READ gameStateName NOTIFY routingChanged)
    Q_PROPERTY(QString activeFocusItem READ activeFocusItem WRITE setActiveFocusItem NOTIFY routingChanged)
    Q_PROPERTY(QString blockingOverlay READ blockingOverlay WRITE setBlockingOverlay NOTIFY routingChanged)
    Q_PROPERTY(bool drivingMode READ drivingMode WRITE setDrivingMode NOTIFY routingChanged)
    Q_PROPERTY(bool onFoot READ onFoot WRITE setOnFoot NOTIFY routingChanged)
    Q_PROPERTY(bool keysReachVehicle READ keysReachVehicle NOTIFY routingChanged)
    Q_PROPERTY(int deliveredKeyCount READ deliveredKeyCount NOTIFY routingChanged)

public:
    explicit InputRouter(QObject *parent = nullptr);

    void initialize(GameManager *gameMgr);
    Q_INVOKABLE void syncFromState();
    Q_INVOKABLE void recordVehicleKeyEvent(const QString &keyName);
    Q_INVOKABLE void printDiagnostics(const QString &reason = QStringLiteral("Manual")) const;

    QString activeTarget() const { return m_activeTarget; }
    QString gameStateName() const;
    QString activeFocusItem() const { return m_activeFocusItem; }
    Q_INVOKABLE void setActiveFocusItem(const QString &name);
    QString blockingOverlay() const { return m_blockingOverlay; }
    Q_INVOKABLE void setBlockingOverlay(const QString &name);
    bool drivingMode() const { return m_drivingMode; }
    Q_INVOKABLE void setDrivingMode(bool driving);
    bool onFoot() const { return m_onFoot; }
    Q_INVOKABLE void setOnFoot(bool foot);
    bool keysReachVehicle() const { return m_activeTarget == QLatin1String("car"); }
    int deliveredKeyCount() const { return m_deliveredKeyCount; }

signals:
    void routingChanged();

private:
    GameManager *m_gameMgr = nullptr;
    QString m_activeTarget = QStringLiteral("menu"); // menu, free-fly, car, on-foot, pause, skip-only
    QString m_activeFocusItem = QStringLiteral("inputItem");
    QString m_blockingOverlay = QStringLiteral("None");
    bool m_drivingMode = false;
    bool m_onFoot = false;
    int m_deliveredKeyCount = 0;
};
