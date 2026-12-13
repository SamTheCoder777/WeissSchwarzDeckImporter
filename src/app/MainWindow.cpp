#include "MainWindow.h"

#include "../cardsIndex/CardsPage.h"
#include "../cardsIndex/SeriesCatalog.h"
#include "../cardsIndex/SeriesRepository.h"
#include "../core/Config.h"
#include "../core/WeissSim.h"
#include "../database/DatabaseUtil.h"
#include "../deckbuilder/DeckBuilderController.h"
#include "../deckbuilder/DeckBuilderPage.h"
#include "../detection/DetectionPage.h"
#include "../gallery/GalleryPage.h"
#include "../index/FaissPage.h"
#include "../index/IndexCatalog.h"
#include "../index/IndexGenerationPage.h"
#include "../index/IndexSearchProxy.h"
#include "../models/tcg_infer.h"
#include "../retrieval/CardDetector.h"
#include "../services/ModelService.h"
#include "../settings/ModelDownloadDialog.h"
#include "../settings/SettingsPage.h"
#include "../viewmodels/Models.h"
#include "../viewmodels/UiBridge.h"

#include <QCoreApplication>
#include <QFutureWatcher>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickWidget>
#include <QRegularExpression>
#include <QShortcut>
#include <QSortFilterProxyModel>
#include <QSqlDatabase>
#include <QtConcurrent>
#include <QtWidgets>
#include <opencv2/imgcodecs.hpp>
#include <opencv2/imgproc.hpp>

static QImage matToQImage(const cv::Mat &bgr)
{
    cv::Mat rgb;
    cv::cvtColor(bgr, rgb, cv::COLOR_BGR2RGB);
    return QImage(rgb.data, rgb.cols, rgb.rows, (int) rgb.step, QImage::Format_RGB888).copy();
}

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
{
    setWindowIcon(QIcon(":/icon/logo.ico"));

    qDebug() << "Cache Location:"
             << QStandardPaths::writableLocation(QStandardPaths::CacheLocation);

    IndexCatalog::prepareStartupManifests(this);

    dbUtil_ = new DatabaseUtil(this);
    dbUtil_->setLocale(Config::instance().getPreferredLocale());
    dbUtil_->cleanupExpiredMissing();
    models_ = new ModelService(this);

    connect(models_, &ModelService::statusChanged, this, [this](QString msg) {
        statusBar()->showMessage(msg);
    });

    catalog_ = new IndexCatalog(this);
    seriesRepo_ = new SeriesRepository(this);
    seriesRepo_->checkForUpdates();
    seriesCatalog_ = new SeriesCatalog(seriesRepo_, this);

    connect(seriesRepo_,
            &SeriesRepository::updateAvailable,
            this,
            [this](Config::DetectLocaleMode region, SeriesRepository::UpdateStatus s) {
                seriesUpdateAvailable_ = (s == SeriesRepository::UpdateStatus::UpdateAvailable);
                updateSettingsDot();
            });

    connect(seriesRepo_, &SeriesRepository::seriesListUpdated, this, [this] {
        seriesUpdateAvailable_ = false;
        updateSettingsDot();
    });

    searchProxy_ = new IndexSearchProxy(this);
    searchProxy_->setSourceModel(catalog_);

    installedProxy_ = new QSortFilterProxyModel(this);
    installedProxy_->setSourceModel(catalog_);
    installedProxy_->setFilterRole(IndexCatalog::StatusRole);
    installedProxy_->setFilterRegularExpression(QRegularExpression("^[12]$"));

    selModel_ = new SelectionModel(this);
    bridge_ = new UiBridge(this);

    // pages
    detection_
        = new DetectionPage(models_, dbUtil_, selModel_, bridge_, catalog_, installedProxy_, this);
    settings_ = new SettingsPage(models_, seriesRepo_, catalog_, dbUtil_, this);
    faiss_ = new FaissPage(models_, catalog_, this);
    cards_ = new CardsPage(seriesCatalog_, this);

    const QString deckDatabasePath = QCoreApplication::applicationDirPath() + "/weiss-db.sqlite";
    deckController_ = new DeckBuilderController(deckDatabasePath, this);

    connect(detection_, &DetectionPage::detectedPngReady, this, [this](const QVariantList &rows) {
        if (deckController_->exporting() || deckController_->editionChangePending()) {
            QMessageBox::information(this, "PNG export", "Finish the current deck operation first.");
            return;
        }

        const QString edition = Config::instance().getCurDetectLocaleMode()
                                        == Config::DetectLocaleMode::EN
                                    ? QStringLiteral("en")
                                    : QStringLiteral("jp");

        deckController_->exportSnapshot(rows,
                                        edition,
                                        QStringLiteral("Detected cards"),
                                        QStringLiteral("png"));
    });

    gallery_ = new GalleryPage(dbUtil_, selModel_, bridge_, deckController_, this);

    indexGen_ = new IndexGenerationPage(models_, this);
    deckBuilder_ = new DeckBuilderPage(deckController_, this);

    pages_ = new QStackedWidget(this);
    pages_->addWidget(detection_);
    pages_->addWidget(settings_);
    pages_->addWidget(faiss_);
    pages_->addWidget(gallery_);
    pages_->addWidget(cards_);
    pages_->addWidget(indexGen_);
    pages_->addWidget(deckBuilder_);

    deckController_->setParent(pages_);
    connect(deckController_, &DeckBuilderController::galleryRequested, this, [this] {
        gallery_->showDeck();
        pages_->setCurrentWidget(gallery_);
    });

    setCentralWidget(pages_);
    statusBar();

    buildSidebar();
    updateSettingsDot();
    setWindowTitle("WS Deck Importer");
    resize(1440, 900);

    QTimer::singleShot(0, this, &MainWindow::checkFirstLaunch);
}

void MainWindow::buildSidebar()
{
    QToolBar *sideBar = new QToolBar("SideBar", this);
    sideBar->setObjectName("SideBar");
    addToolBar(Qt::LeftToolBarArea, sideBar);
    sideBar->setOrientation(Qt::Vertical);
    sideBar->setMovable(false);
    sideBar->setFloatable(false);
    sideBar->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
    sideBar->setIconSize(QSize(26, 26));
    sideBar->setStyleSheet("#SideBar QToolButton {"
                           "    width: 100%;"
                           "    padding: 6px 0px;"
                           "}");

    QStyle *st = QApplication::style();
    auto *group = new QActionGroup(this);
    group->setExclusive(true);

    auto addPage = [&](const QIcon &icon, const QString &text, int page) {
        QAction *a = new QAction(icon, text, this);
        a->setCheckable(true);
        a->setToolTip("");
        group->addAction(a);
        sideBar->addAction(a);
        connect(a, &QAction::triggered, this, [this, page] {
            pages_->setCurrentIndex(page);

            // if settings clicked, update model paths
            if (page == 1) {
                settings_->updateModelPaths();
            }
        });
        return a;
    };

    QWidget *topSpacer = new QWidget(this);
    topSpacer->setMinimumHeight(15);
    sideBar->addWidget(topSpacer);

    QAction *aDetect = addPage(QIcon(":/icon/magnifying.svg"), "Detection", 0);
    addPage(QIcon(":/icon/gallery.svg"), "Selected Gallery", 3);
    addPage(QIcon(":/icon/gallery.svg"), "Deck Builder", 6);
    sideBar->addWidget(topSpacer);
    sideBar->addSeparator();
    sideBar->addWidget(topSpacer);
    addPage(QIcon(":/icon/indexes_dl.svg"), "Faiss Indexes", 2);
    auto *cardsAction = addPage(QIcon(":/icon/cards_dl.svg"), "Card Indexes", 4);
    // Disable index gen Page
    auto *indexGeneratorAction = addPage(QIcon(":/icon/add_diamond.svg"), "Index Generator", 5);
    indexGeneratorAction->setVisible(false);
    indexGeneratorAction->setEnabled(false);
    sideBar->addWidget(topSpacer);
    sideBar->addSeparator();
    sideBar->addWidget(topSpacer);
    settingsAction_ = addPage(QIcon(":/icon/settings.svg"), "Settings", 1);
    WeissSim::setSettingsAction(settingsAction_);
    aDetect->setChecked(true);
    auto updateCardIndexesVisibility = [this, cardsAction, aDetect] {
        const bool useEncore = dbUtil_->cardDataSource() == QStringLiteral("encore");

        // Leave the hidden page if the source changes while it is open.
        if (!useEncore && pages_->currentWidget() == cards_) {
            pages_->setCurrentWidget(detection_);
            aDetect->setChecked(true);
        }

        cardsAction->setEnabled(useEncore);
        cardsAction->setVisible(useEncore);
    };

    connect(dbUtil_, &DatabaseUtil::cardDataSourceChanged, this, updateCardIndexesVisibility);

    // Apply the saved source when the app starts.
    updateCardIndexesVisibility();

    connect(settingsAction_, &QAction::triggered, this, [this] {
        seriesUpdateAvailable_ = false;
        updateSettingsDot();
    });

    connect(settings_, &SettingsPage::appUpdateStateChanged, this, [this](bool available) {
        appUpdateAvailable_ = available;
        updateSettingsDot();
    });
}

void MainWindow::updateSettingsDot()
{
    if (!settingsAction_)
        return;
    QToolBar *bar = findChild<QToolBar *>("SideBar");
    if (!bar)
        return;
    QWidget *btn = bar->widgetForAction(settingsAction_);
    if (!btn)
        return;

    QLabel *dot = btn->findChild<QLabel *>("updateDot");
    if (!dot) {
        dot = new QLabel(btn);
        dot->setObjectName("updateDot");
        dot->setFixedSize(9, 9);
        dot->setStyleSheet("background:#e5484d; border-radius:4px;");
        dot->setAttribute(Qt::WA_TransparentForMouseEvents);
    }
    dot->move(btn->width() - 14, 6);
    dot->setVisible(seriesUpdateAvailable_ || appUpdateAvailable_);
    dot->raise();
}

void MainWindow::checkFirstLaunch()
{
    auto &config = Config::instance();
    if (ModelDownloadDialog::modelAvailable(config.getCurModelPath())
        && ModelDownloadDialog::modelAvailable(config.getCurYoloModelPath())) {
        return;
    }

    ModelDownloadDialog dialog(this);
    if (dialog.exec() != QDialog::Accepted)
        return;

    settings_->updateModelPaths();

    if (config.getLoadModelsOnStartup() && !models_->isLoading() && !models_->busy()
        && !models_->tcgCore()) {
        models_->load(true);
    }
}
void MainWindow::closeEvent(QCloseEvent *event)
{
    if (deckController_ && !deckController_->confirmDiscard()) {
        event->ignore();
        return;
    }

    QMainWindow::closeEvent(event);
}