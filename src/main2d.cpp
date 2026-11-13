#include <QApplication>
#include <QMainWindow>
#include <QStatusBar>
#include <QLabel>
#include "MapData.h"
#include "MapView.h"

int main(int argc, char *argv[]) {
    QApplication app(argc, argv);
    app.setApplicationName("KolkataEscape");
    app.setApplicationDisplayName("Kolkata Escape - Stage 1 Map Viewer");

    QMainWindow mainWindow;
    mainWindow.resize(1280, 800);

    MapData mapData;
    // Attempt loading data. If missing, loadData displays a QMessageBox explaining what to do.
    const bool loaded = mapData.loadData(&mainWindow);
    if (!loaded) {
        // QMessageBox was already shown inside loadData
        return 1;
    }

    MapView *mapView = new MapView(&mapData, &mainWindow);
    mainWindow.setCentralWidget(mapView);

    QLabel *coordLabel = new QLabel("x: 0.0 m  y: 0.0 m", &mainWindow);
    mainWindow.statusBar()->addPermanentWidget(coordLabel);
    mainWindow.statusBar()->showMessage("Press G to toggle graph nodes | Drag to Pan | Scroll to Zoom");

    QObject::connect(mapView, &MapView::cursorPositionChanged, [&coordLabel](const QPointF &pos) {
        coordLabel->setText(QString("x: %1 m  y: %2 m")
                                .arg(pos.x(), 0, 'f', 1)
                                .arg(pos.y(), 0, 'f', 1));
    });

    mainWindow.show();
    mapView->setFocus();

    return app.exec();
}

