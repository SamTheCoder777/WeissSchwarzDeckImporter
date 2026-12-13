#pragma once

#include <QAbstractListModel>
#include <QFile>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QString>
#include <QUrl>
#include <QVector>

class QWidget;

class IndexCatalog : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(QString status   READ status   NOTIFY stateChanged)
    Q_PROPERTY(bool    busy     READ busy     NOTIFY stateChanged)
    Q_PROPERTY(QString installRoot READ installRoot CONSTANT)
    Q_PROPERTY(QString activeIndexId READ activeIndexId NOTIFY stateChanged)
    Q_PROPERTY(QString compatibilityWarning READ compatibilityWarning NOTIFY stateChanged)

public:
    enum Status { NotInstalled = 0, Installed = 1, UpdateAvailable = 2 };
    Q_ENUM(Status)

    enum Roles {
        IdRole = Qt::UserRole + 1,
        NameRole,
        DescRole,
        VersionRole,
        InstalledVersionRole,
        SizeTextRole,
        StatusRole,
        ProgressRole,
        DownloadingRole,
        HasRemoteRole,
        CompatibilityErrorRole
    };

    explicit IndexCatalog(QObject* parent = nullptr);

    int rowCount(const QModelIndex& = {}) const override { return rows_.size(); }
    QVariant data(const QModelIndex& idx, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    QString status() const { return status_; }
    bool    busy()   const { return reply_ != nullptr; }
    QString installRoot() const;
    QString activeIndexId() const { return activeId_; }
    QString compatibilityWarning() const { return compatibilityWarning_; }
    void confirmUse(const QString &directory, bool loaded);
    void refreshCompatibility();

    // Shared cache naming for the catalogue and deck builder.
    static QString manifestCachePathForEdition(const QUrl &url, const QString &edition);

    // Call once during startup, before constructing application pages.
    static void prepareStartupManifests(QWidget *parent = nullptr);

    // called from QML
    Q_INVOKABLE void refresh(bool manual = false); // fetch the manifest
    Q_INVOKABLE void download(int row);       // download / update one index
    Q_INVOKABLE void cancel();
    Q_INVOKABLE void use(int row);            // tell the app to use this index
    Q_INVOKABLE void removeIndex(int row);    // delete local files
    Q_INVOKABLE void useById(const QString& id);
    Q_INVOKABLE void downloadById(const QString& id) {
        for (int i = 0; i < rows_.size(); ++i)
            if (rows_[i].id == id) { download(i); return; }
    }
    Q_INVOKABLE void removeById(const QString& id) {
        for (int i = 0; i < rows_.size(); ++i)
            if (rows_[i].id == id) { removeIndex(i); return; }
    }

signals:
    void stateChanged();
    void useIndexRequested(const QString& localDir);   // -> MainWindow
    void errorOccurred(const QString& message);
    void refreshFinished();
    void compatibilityChecked();

private:
    struct FileEntry { QString name, url, sha256; qint64 size = 0; };
    struct Row {
        QString id, name, desc, version, installedVersion, compatibilityError;
        QVector<FileEntry> files;
        qint64 totalSize = 0;
        double progress = 0.0;
        bool downloading = false;
        bool isCustom = false;
        bool noEntry = false;
    };

    void setStatus(const QString& s) { qDebug() << "stateChanged! " + s; status_ = s; emit stateChanged(); }
    void loadInstalledState();
    void saveInstalledState();
    void startNextFile();
    void finishDownload(bool ok, const QString& message);
    QString dirFor(const QString& id) const;
    void touchRow(int row);
    void scanLocalIndexes();
    int dlRowById();
    QJsonObject readInstalledJson() const;
    void pruneMissingCustomRows();
    void onLocaleModeChanged();

    QString dirForRow(const Row &r) const;
    QString customJsonPath() const;
    static QJsonObject readJsonFile(const QString &path);
    static void writeJsonFile(const QString &path, const QJsonObject &o);
    void migrateCustomEntries();

    QString installedJsonPath() const;
    void migrateInstalledJson();

    QString manifestCachePath(const QUrl &url) const;
    void applyManifest(const QJsonObject &manifest);
    void startDownload(int row);
    void finishManifestCheck(bool success);

    QString pendingDownloadId_;
    Row downloadPlan_;

    QNetworkAccessManager nam_;
    QNetworkReply* reply_ = nullptr;
    QFile          outFile_;

    QVector<Row> rows_;
    QString status_ = "Ready.";

    // active download state
    int     dlRow_ = -1;
    QString dlId_;
    int     dlFile_ = 0;
    qint64  dlBytesBefore_ = 0;
    QString dlDir_;
    QString dlCooldownKey_;
    bool dlAttemptStarted_ = false;

    QString activeId_;
    QString compatibilityWarning_;

    quint64 refreshGen_ = 0;
    bool pendingRefresh_ = false;
};
