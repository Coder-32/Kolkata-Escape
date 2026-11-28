#pragma once

#include <QObject>
#include <QString>

class GameManager;
class MissionSystem;

class MarkerVisibility : public QObject {
    Q_OBJECT

    Q_PROPERTY(bool worldMarkersVisible READ worldMarkersVisible NOTIFY visibilityChanged)
    Q_PROPERTY(bool galleryOverride READ galleryOverride WRITE setGalleryOverride NOTIFY visibilityChanged)
    Q_PROPERTY(bool carViewerActive READ carViewerActive WRITE setCarViewerActive NOTIFY visibilityChanged)
    Q_PROPERTY(bool routeChevronsVisible READ routeChevronsVisible NOTIFY visibilityChanged)
    Q_PROPERTY(bool dangerMarkersVisible READ dangerMarkersVisible NOTIFY visibilityChanged)

public:
    explicit MarkerVisibility(QObject *parent = nullptr);

    void initialize(GameManager *gameMgr, MissionSystem *missions = nullptr);
    Q_INVOKABLE bool checkMarkerRule() const;

    bool worldMarkersVisible() const;
    bool galleryOverride() const { return m_galleryOverride; }
    void setGalleryOverride(bool overrideOn);
    bool carViewerActive() const { return m_carViewerActive; }
    void setCarViewerActive(bool active);
    bool routeChevronsVisible() const;
    bool dangerMarkersVisible() const;

    Q_INVOKABLE bool isObjectiveVisible(const QString &id, bool isActiveObjective, float distanceM) const;

signals:
    void visibilityChanged();

private:
    GameManager *m_gameMgr = nullptr;
    MissionSystem *m_missions = nullptr;
    bool m_galleryOverride = false;
    bool m_carViewerActive = false;
};
