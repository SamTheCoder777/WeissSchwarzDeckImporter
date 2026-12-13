// MainWindow.h — Widgets shell (canvas + toolbar) with a QML results panel.
#pragma once

#include <QFutureWatcher>
#include <QLabel>
#include <QMainWindow>
#include <QNetworkAccessManager>
#include <QPointer>
#include <QProgressBar>
#include <QPushButton>
#include <QSqlDatabase>
#include <QVector>
#include <functional>
#include <memory>
#include <opencv2/core.hpp>

class DatabaseUtil;
class DatasetManager;
class IndexSearchProxy;
class IndexGenerationPage;
class SeriesRepository;
class SeriesCatalog;
class IndexCatalog;
class SelectionModel;
class UiBridge;
class ModelService;
class DetectionPage;
class SettingsPage;
class FaissPage;
class CardsPage;
class GalleryPage;
class QStackedWidget;
class QSortFilterProxyModel;
class DeckBuilderPage;
class QCloseEvent;
class DeckBuilderController;

QString toDeckCode(const std::string &cardId); // defined in Models.cpp

class MainWindow : public QMainWindow
{
    Q_OBJECT
public:
    explicit MainWindow(QWidget *parent = nullptr);

protected:
    void closeEvent(QCloseEvent *event) override;

private:
    void buildSidebar();
    void updateSettingsDot();
    void checkFirstLaunch();

    // shared services (owned here)
    SeriesRepository *seriesRepo_ = nullptr;
    IndexCatalog *catalog_ = nullptr;
    SeriesCatalog *seriesCatalog_ = nullptr;
    IndexSearchProxy *searchProxy_ = nullptr;
    QSortFilterProxyModel *installedProxy_ = nullptr;
    DatasetManager *cardListDbManager_ = nullptr;
    DatasetManager *seriesListDbManager_ = nullptr;
    DatabaseUtil *dbUtil_ = nullptr;
    ModelService *models_ = nullptr;
    SelectionModel *selModel_ = nullptr; // shared: detection writes, gallery reads
    UiBridge *bridge_ = nullptr;         // shared
    DeckBuilderPage *deckBuilder_ = nullptr;
    DeckBuilderController *deckController_ = nullptr;

    // pages
    QStackedWidget *pages_ = nullptr;
    DetectionPage *detection_ = nullptr;
    SettingsPage *settings_ = nullptr;
    FaissPage *faiss_ = nullptr;
    GalleryPage *gallery_ = nullptr;
    CardsPage *cards_ = nullptr;
    IndexGenerationPage *indexGen_ = nullptr;

    QAction *settingsAction_ = nullptr;
    bool seriesUpdateAvailable_ = false;
    bool appUpdateAvailable_ = false;
    bool indexNotifSilent_ = false;

    QNetworkAccessManager nam_;
};
