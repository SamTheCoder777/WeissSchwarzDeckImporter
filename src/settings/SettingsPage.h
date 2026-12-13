#pragma once

#include "../cardsIndex/SeriesRepository.h"
#include "../database/DatabaseUtil.h"
#include "../index/IndexCatalog.h"
#include "../services/ModelService.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDateTime>
#include <QFrame>
#include <QLabel>
#include <QLineEdit>
#include <QPointer>
#include <QProgressBar>
#include <QPushButton>
#include <QSpinBox>
#include <QWidget>

class QMessageBox;
class AppUpdateController;

class SettingsPage: public QWidget {
    Q_OBJECT

public:
    explicit SettingsPage(ModelService *models,
                          SeriesRepository *seriesRepository,
                          IndexCatalog *indexCatalog,
                          DatabaseUtil *dbUtil,
                          QWidget *parent = nullptr);

    bool appUpdateAvailable() const { return appUpdateAvailable_; }
    void updateModelPaths();

signals:
    void appUpdateStateChanged(bool available);

private:
    void buildUi();

    bool canChangeModelSelection();
    void selectIdentifierVariant(int index);
    void openModelDownloads(const QString &initialKind = {});
    void showIdentifierUpgradeWarning(const QString &message);
    QPointer<QMessageBox> modelUpgradeWarning_;
    bool modelManagerOpen_ = false;

    SeriesRepository* seriesRepository_;
    ModelService* models_;
    IndexCatalog* indexCatalog_;
    DatabaseUtil *dbUtil_;

    // App update notification.
    void checkForAppUpdate();

    void setAppUpdate(bool available, const QString &tag = {}, const QDateTime &published = {});

    QFrame *updateBanner_ = nullptr;
    QLabel *updateTitle_ = nullptr;
    QLabel *updateSubtitle_ = nullptr;

    QString updateUrl_;
    QString latestTag_;

    bool appUpdateAvailable_ = false;

    AppUpdateController *appUpdater_ = nullptr;

    // settings widgets
    QLineEdit* onnxEdit_;
    QLineEdit* yoloEdit_;
    QComboBox *identifierVariant_ = nullptr;
    QSpinBox*  imgSizeSpin_;
    QCheckBox* nativeCheck_;
    QLabel*    modelStatus_;

    // settings dataset
    QLabel *lblDatasetStatus_;
    QProgressBar *pbDataset_;
    QLineEdit *manifestUrlEdit_;
    QLineEdit *indexPathEdit_;

    // missing cards cache
    QComboBox *missingIntervalCombo_ = nullptr;

    // local db updates
    QPushButton *localDatabaseCheckButton_ = nullptr;
    QLabel *localDatabaseStatus_ = nullptr;
    bool localDatabaseCheckBusy_ = false;

    using Region = Config::DetectLocaleMode;

    struct DatasetRow
    {
        QLabel *name = nullptr;
        QLabel *state = nullptr;
        QPushButton *downloadBtn = nullptr;
    };
    DatasetRow datasetRows_[2]; // [JP, EN]

    static int rowIndex(Region r) { return r == Region::JP ? 0 : 1; }
    static QString regionTitle(Region r) { return r == Region::JP ? "Japanese" : "English"; }
    static QString regionCode(Region r) { return r == Region::JP ? "JP" : "EN"; }

    QWidget *buildDatasetRow(Region region, QWidget *parent);
    void setDatasetRowState(Region region, SeriesRepository::UpdateStatus status);
    void setDatasetRowChecking(Region region);
    void updateActiveRegionBadges();
    bool confirmDestructive(const QString &title, const QString &text);

    void checkLocalDatabaseUpdate();
    void updateLocalDatabaseCheckButton();
};