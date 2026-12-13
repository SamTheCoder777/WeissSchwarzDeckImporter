#pragma once

#include <QCoreApplication>
#include <QDir>
#include <QFileDialog>
#include <QSettings>
#include <QStandardPaths>
#include <QString>
#include <QUrl>
#include <QVariantMap>

using StringStringMap = QMap<QString, QString>;
Q_DECLARE_METATYPE(StringStringMap)

class Config : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString curIndexId READ getCurIndexId CONSTANT)
    Q_PROPERTY(QString curYoloModelPath READ getCurYoloModelPath CONSTANT)
    Q_PROPERTY(QString curModelPath READ getCurModelPath CONSTANT)
    Q_PROPERTY(bool disableNameCheck READ getDisableNameCheck CONSTANT)
public:
    static Config& instance();

    void load();
    void save();

    QString getCurModelPath() const {return curModelPath_;}
    void setCurModelPath(const QString &curModelPath);

    QString getCurYoloModelPath() const {return curYoloModelPath_;}
    void setCurYoloModelPath(const QString &curYoloModelPath_);

    QString getWeissSimRoot() const { return weissSimRoot_; }
    void setWeissSimRoot(const QString &path);

    QString getCurIndexId() const {return curIndexId_;}
    void setCurIndexId(const QString &curIndexId);

    QString getImgUrl(const QString &imgPath) const {
        QUrl imagePath = QUrl(imgPath);

        return baseImgUrl_.resolved(imagePath).toString();
    }

    QString getPreferredLocale() const { return preferredLocale_; }
    void    setPreferredLocale(const QString& loc);

    enum class DetectLocaleMode { EN, JP };
    Q_ENUM(DetectLocaleMode)

    DetectLocaleMode getCurDetectLocaleMode() const { return curDetectLocaleMode_; }
    void setCurDetectLocaleMode(DetectLocaleMode newLocaleMode);

    // Models download link
    const QString CardIdentifierDl_ = QStringLiteral(
        "https://huggingface.co/SamTheCoder777/Card_Identifier_v2/resolve/main/large-accurate/"
        "card_identifier_large_v2.onnx?download=true");
    const QString CardIdentifierInt8Dl_ = QStringLiteral(
        "https://huggingface.co/SamTheCoder777/Card_Identifier_v2/resolve/main/small-efficient/"
        "card_identifier_small_v2.onnx?download=true");
    const QString CardDetectorDl_ = QStringLiteral(
        "https://huggingface.co/SamTheCoder777/Card_Detector/resolve/"
        "main/card_detector.onnx?download=true");

    // Github repo
    const QString releaseRepo_ = "SamTheCoder777/WeissSchwarzDeckImporter";

    QString getDismissedReleaseTag() const { return dismissedReleaseTag_; }
    void setDismissedReleaseTag(const QString &tag);

    // Local db
    QString localDatabaseVersionUrl_ = QStringLiteral(
        "https://ws-db.deckimporter.workers.dev/version.json");
    QString localDatabaseDownloadUrl_ = QStringLiteral(
        "https://ws-db.deckimporter.workers.dev/db.zip");

    // ----- Dataset config ------

    // seriest list
    QString getSeriesListUrl(DetectLocaleMode m) const
    {
        return m == DetectLocaleMode::JP ? jpSerieslistUrl_.toString()
                                         : enSerieslistUrl_.toString();
    }
    QString getSeriesListUrl() const { return getSeriesListUrl(curDetectLocaleMode_); }

    QString getSeriesListDatabasePath(DetectLocaleMode m) const
    {
        return m == DetectLocaleMode::JP ? serieslistDatabasePath_ : enSerieslistDatabasePath_;
    }
    QString getSeriesListDatabasePath() const
    {
        return getSeriesListDatabasePath(curDetectLocaleMode_);
    }

    QString getJpSeriesListEtag() const { return jpSeriesListEtag_; }
    void setJpSeriestListEtag(const QString &etag);
    QString getEnSeriesListEtag() const { return enSeriesListEtag_; }
    void setEnSeriestListEtag(const QString &etag);

    QString getSeriesListEtag(DetectLocaleMode m) const
    {
        return m == DetectLocaleMode::JP ? jpSeriesListEtag_ : enSeriesListEtag_;
    }
    void setSeriesListEtag(DetectLocaleMode m, const QString &etag);

    // card list
    QString getCardListUrl(QString &seriesId) const {
        QUrl url(curDetectLocaleMode_ == DetectLocaleMode::JP ? cardListBaseUrlStart_
                                                              : enCardListBaseUrlStart_);
        QString path = url.path();
        if (!path.endsWith('/')) path += '/';
        path += seriesId;

        QUrl baseUrlEnd = curDetectLocaleMode_ == DetectLocaleMode::JP ? cardListBaseUrlEnd_
                                                                       : enCardListBaseUrlEnd_;

        if (!baseUrlEnd.isEmpty()) {
            if (!path.endsWith('/')) path += '/';
            path += baseUrlEnd.path();
        }

        url.setPath(path);
        return url.toString();
    }

    QString getCardListDatabasePath() const
    {
        return curDetectLocaleMode_ == DetectLocaleMode::JP ? cardListDatabasePath_
                                                            : enCardListDatabasePath_;
    }

    QString getCardListDatabasePath(DetectLocaleMode m) const
    {
        return m == DetectLocaleMode::JP ? cardListDatabasePath_ : enCardListDatabasePath_;
    }

    QString getCardListEtag(QString &id) const
    {
        return curDetectLocaleMode_ == DetectLocaleMode::JP ? cardListEtag_[id]
                                                            : enCardListEtag_[id];
    }
    void setCardListEtag(const QString &id, const QString &etag);
    void clearCardListEtags();
    void clearCardListEtags(DetectLocaleMode m);

    // --- Local DB Settings ---
    QString getCardDataSource() const { return cardDataSource_; }

    void setCardDataSource(const QString &source);

    // ---------------------------

    bool getModelNative() const {return native_;}
    int getModelImgSize() const {return imgSize_;}

    // --- index settings ---
    Q_INVOKABLE QString getIndexInstallPath() const
    {
        return indexInstallPath_.isEmpty()
        ? QDir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation))
                .filePath("indexes")
        : indexInstallPath_;
    }
    void setIndexInstallPath(const QString& p);
    QString getIndexManifestUrl(DetectLocaleMode mode) const
    {
        return mode == DetectLocaleMode::JP
                   ? (indexManifestUrl_.isEmpty() ? kDefaultManifestUrl : indexManifestUrl_)
                   : (enIndexManifestUrl_.isEmpty() ? kEnDefaultManifestUrl : enIndexManifestUrl_);
    }

    QString getIndexManifestUrl() const { return getIndexManifestUrl(curDetectLocaleMode_); }
    void setIndexManifestUrl(const QString& u);
    // check if index name is valid
    Q_INVOKABLE bool isValidIndexName(const QString &name);
    // check if index name exists
    Q_INVOKABLE bool indexNameExists(const QString &name);

    // file url managers
    Q_INVOKABLE QString urlToLocalFile(const QUrl &url) const { return url.toLocalFile(); }
    Q_INVOKABLE QString localFileToUrl(const QString &path) const
    {
        return QUrl::fromLocalFile(path).toString();
    }
    Q_INVOKABLE QString pickFolder()
    {
        QString dir = QFileDialog::getExistingDirectory(nullptr, "Choose image folder", QString());
        return dir;
    }
    // automatic set name forcing for index
    Q_INVOKABLE void toggleNameCheck();
    bool getDisableNameCheck() const { return disableNameCheck_; }

    // ----------------------------

    // --- missing card purge settings ---
    enum class MissingPurgeInterval { Hourly, Daily, Weekly, Monthly, Never };

    int getMissingPurgeInterval() const;
    void setMissingPurgeInterval(int interval);

    // --- Update check intervals ---

    int getAutomaticUpdateCheckIntervalMinutes() const
    {
        return automaticUpdateCheckIntervalMinutes_;
    }
    void setAutomaticUpdateCheckIntervalMinutes(int minutes);

    int getManualUpdateCheckIntervalMinutes() const { return manualUpdateCheckIntervalMinutes_; }
    void setManualUpdateCheckIntervalMinutes(int minutes);

    qint64 updateCheckWaitSeconds(const QString &key, bool manual) const; //for series/ cardlist
    qint64 hourlyCheckWaitSeconds(const QString &key) const; //for app automated check on startup
    void recordUpdateCheck(const QString &key);
    void clearUpdateCheck(const QString &key);

    // --- App Update ---
    QVariantMap appUpdaterState(const QString &repository) const;

    void setAppUpdaterState(const QString &repository, const QVariantMap &state);

    // --- Hardware acceleration settings ---
    bool getUseAcceleration() const { return useAcceleration_; }
    void setUseAcceleration(bool use);
    bool getLoadModelsOnStartup() const { return loadModelsOnStartup_; }
    void setLoadModelsOnStartup(bool enabled);

    // local db
    QString getLocalDatabaseHash() const { return localDatabaseHash_; }
    void setLocalDatabaseHash(const QString &hash);

    qint64 getLocalDatabaseLastCheckUtc() const { return localDatabaseLastCheckUtc_; }
    void setLocalDatabaseLastCheckUtc(qint64 timestamp);

    qint64 getLocalDatabaseLastManualCheckUtc() const { return localDatabaseLastManualCheckUtc_; }
    void setLocalDatabaseLastManualCheckUtc(qint64 timestamp);

    bool getLocalDatabaseUpdatePending() const { return localDatabaseUpdatePending_; }
    void setLocalDatabaseUpdatePending(bool pending);

    // gallery settings
    int getGalleryCardScalePercent() const { return galleryCardScalePercent_; }
    void setGalleryCardScalePercent(int percent);

signals:
    void detectLocaleModeChanged();

private:
    Config();

    QString dismissedReleaseTag_;

    const QUrl baseImgUrl_ = QUrl("https://www.encoredecks.com/images/");

    std::unique_ptr<QSettings> settings_;

    QString curModelPath_;
    QString curYoloModelPath_;
    QString curIndexId_;

    QString preferredLocale_ = "EN";

    DetectLocaleMode curDetectLocaleMode_ = DetectLocaleMode::JP;

    // ----- Dataset config ------

    // Series List
    const QUrl jpSerieslistUrl_ = QUrl("https://www.encoredecks.com/api/serieslist/JP/");
    QString jpSeriesListEtag_;

    const QString serieslistDatabasePath_ = QDir(QCoreApplication::applicationDirPath()).filePath("seriesList.db");

    // Card List
    const QUrl cardListBaseUrlStart_ = QUrl("https://www.encoredecks.com/api/series");
    const QUrl cardListBaseUrlEnd_ = QUrl("cards");
    const QString cardListDatabasePath_ = QDir(QCoreApplication::applicationDirPath()).filePath("cardList.db");
    QMap<QString, QString> cardListEtag_;

    // EN Series List
    const QUrl enSerieslistUrl_ = QUrl("https://www.encoredecks.com/api/serieslist/EN/");
    QString enSeriesListEtag_;

    const QString enSerieslistDatabasePath_ = QDir(QCoreApplication::applicationDirPath())
                                                  .filePath("enSeriesList.db");

    // EN Card List
    const QUrl enCardListBaseUrlStart_ = QUrl("https://www.encoredecks.com/api/series");
    const QUrl enCardListBaseUrlEnd_ = QUrl("cards");
    const QString enCardListDatabasePath_ = QDir(QCoreApplication::applicationDirPath())
                                                .filePath("enCardList.db");
    QMap<QString, QString> enCardListEtag_;

    // Local DB Settings
    QString cardDataSource_ = QStringLiteral("local");

    // Weiss Sim Path
    QString weissSimRoot_;

    // ---------------------------

    bool native_ = true;
    int imgSize_ = 336;

    // --- index settings ---
    QString kDefaultManifestUrl
        = "https://huggingface.co/datasets/SamTheCoder777/ws-index-v2/raw/main/manifest.json";
    QString kEnDefaultManifestUrl
        = "https://huggingface.co/datasets/SamTheCoder777/ws-index-en-v2/raw/main/manifest.json";
    QString indexInstallPath_;
    QString indexManifestUrl_;
    QString enIndexManifestUrl_;
    bool disableNameCheck_ = false;

    // --- missing card purge settings ---
    int missingPurgeInterval_;

    // --- update check intervals ---
    int automaticUpdateCheckIntervalMinutes_ = 180;
    int manualUpdateCheckIntervalMinutes_ = 15;
    QVariantMap updateCheckTimes_;

    // --- app update ---
    QVariantMap appUpdaterStates_;

    // --- Hardware acceleration settings ---
    bool useAcceleration_ = true;
    bool loadModelsOnStartup_ = true;

    // --- Local db ---
    QString localDatabaseHash_;
    qint64 localDatabaseLastCheckUtc_ = 0;

    qint64 localDatabaseLastManualCheckUtc_ = 0;
    bool localDatabaseUpdatePending_ = false;

    // --- Gallery settings ---
    int galleryCardScalePercent_ = 120;
};


