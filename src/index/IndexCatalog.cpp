#include "IndexCatalog.h"

#include <QCryptographicHash>
#include <QDir>
#include <QEventLoop>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QProgressDialog>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTimer>
#include <QUrl>

#include "../core/Config.h"
#include "../network/NetGuard.h"
#include "IndexInstallPolicy.h"

static bool isEnMode()
{
    return Config::instance().getCurDetectLocaleMode() == Config::DetectLocaleMode::EN;
}
static const QString kEnPrefix = QStringLiteral("EN_");

IndexCatalog::IndexCatalog(QObject *parent)
    : QAbstractListModel(parent)
{
    QDir().mkpath(installRoot());

    connect(this, &QAbstractItemModel::modelReset, this, &IndexCatalog::refreshCompatibility);

    connect(&Config::instance(),
            &Config::detectLocaleModeChanged,
            this,
            &IndexCatalog::onLocaleModeChanged);
}

void IndexCatalog::onLocaleModeChanged()
{
    pendingDownloadId_.clear();

    ++refreshGen_;
    activeId_.clear();

    beginResetModel();
    rows_.clear();
    endResetModel();
    setStatus("Loading indexes…");

    if (reply_) {
        pendingRefresh_ = true;
        reply_->abort();
        return;
    }
    refresh();
}

QString IndexCatalog::installedJsonPath() const
{
    return installRoot() + (isEnMode() ? "/installed_en.json" : "/installed.json");
}

QJsonObject IndexCatalog::readInstalledJson() const
{
    QJsonObject o = readJsonFile(installedJsonPath());
    const QJsonObject custom = readJsonFile(customJsonPath());
    for (auto it = custom.begin(); it != custom.end(); ++it) {
        QJsonObject e = it.value().toObject();
        e.insert("custom", true);
        o.insert(it.key(), e);
    }
    return o;
}

void IndexCatalog::migrateInstalledJson()
{
    if (!isEnMode() || QFile::exists(installedJsonPath()))
        return;
    QFile f(installRoot() + "/installed.json");
    if (!f.open(QIODevice::ReadOnly))
        return;
    const QJsonObject legacy = QJsonDocument::fromJson(f.readAll()).object();

    QJsonObject en;
    for (auto it = legacy.begin(); it != legacy.end(); ++it)
        if (QFile::exists(installRoot() + "/" + kEnPrefix + it.key() + "/index.faiss"))
            en.insert(it.key(), it.value());
    if (en.isEmpty())
        return;

    QFile out(installedJsonPath());
    if (out.open(QIODevice::WriteOnly | QIODevice::Truncate))
        out.write(QJsonDocument(en).toJson(QJsonDocument::Indented));
}

QString IndexCatalog::installRoot() const
{
    return Config::instance().getIndexInstallPath();
}

QString IndexCatalog::dirFor(const QString &id) const
{
    return installRoot() + "/" + (isEnMode() ? kEnPrefix + id : id);
}

QString IndexCatalog::customJsonPath() const
{
    return installRoot() + "/custom_indexes.json";
}

QJsonObject IndexCatalog::readJsonFile(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    return QJsonDocument::fromJson(f.readAll()).object();
}

void IndexCatalog::writeJsonFile(const QString &path, const QJsonObject &o)
{
    QFile f(path);
    if (f.open(QIODevice::WriteOnly | QIODevice::Truncate))
        f.write(QJsonDocument(o).toJson(QJsonDocument::Indented));
}

QString IndexCatalog::dirForRow(const Row &r) const
{
    return r.isCustom ? installRoot() + "/" + r.id : dirFor(r.id);
}

void IndexCatalog::migrateCustomEntries()
{
    if (QFile::exists(customJsonPath()))
        return;
    const QJsonObject jp = readJsonFile(installRoot() + "/installed.json");
    QJsonObject custom;
    for (auto it = jp.begin(); it != jp.end(); ++it) {
        const QJsonValue v = it.value();
        const bool isCustom = v.isObject() ? v.toObject().value("custom").toBool(false)
                                           : (v.toString() == "local");
        if (isCustom && QFile::exists(installRoot() + "/" + it.key() + "/index.faiss"))
            custom.insert(it.key(), QJsonObject{{"version", "local"}});
    }
    QDir().mkpath(installRoot());
    writeJsonFile(customJsonPath(), custom); // written even if empty, so this runs once
}

QVariant IndexCatalog::data(const QModelIndex &idx, int role) const
{
    if (!idx.isValid() || idx.row() >= rows_.size())
        return {};
    const Row &r = rows_[idx.row()];
    switch (role) {
    case IdRole:
        return r.id;
    case NameRole:
        return r.name;
    case DescRole:
        return r.desc;
    case VersionRole:
        return r.version;
    case InstalledVersionRole:
        return r.installedVersion;
    case SizeTextRole:
        return QLocale().formattedDataSize(r.totalSize);
    case ProgressRole:
        return r.progress;
    case DownloadingRole:
        return r.downloading;
    case StatusRole:
        if (r.files.isEmpty() && !r.installedVersion.isEmpty())
            return (int) Installed; // local/custom, no remote: just Installed
        if (r.installedVersion.isEmpty())
            return (int) NotInstalled;
        if (!r.version.isEmpty() && r.installedVersion != r.version)
            return (int) UpdateAvailable;
        return (int) Installed;
    case HasRemoteRole:
        return !r.files.isEmpty();
    case CompatibilityErrorRole:
        return r.compatibilityError;
    }
    return {};
}

QHash<int, QByteArray> IndexCatalog::roleNames() const
{
    return {{IdRole, "idStr"},
            {NameRole, "name"},
            {DescRole, "desc"},
            {VersionRole, "version"},
            {InstalledVersionRole, "installedVersion"},
            {SizeTextRole, "sizeText"},
            {StatusRole, "statusCode"},
            {ProgressRole, "progress"},
            {DownloadingRole, "downloading"},
            {HasRemoteRole, "hasRemote"},
            {CompatibilityErrorRole, "compatibilityError"}};
}

void IndexCatalog::touchRow(int row)
{
    if (row >= 0 && row < rows_.size())
        emit dataChanged(index(row), index(row));
}

void IndexCatalog::loadInstalledState()
{
    const QJsonObject o = readInstalledJson();
    for (Row &r : rows_) {
        const QJsonValue entry = o.value(r.id);
        QString v;
        bool storedCustom = r.isCustom;

        if (entry.isObject()) {
            const QJsonObject eo = entry.toObject();
            v = eo.value("version").toString();
            storedCustom = eo.value("custom").toBool(r.isCustom);
        } else if (entry.isString()) {
            v = entry.toString();
            storedCustom = (v == "local");
        }

        if (!v.isEmpty() && QFile::exists(dirForRow(r) + "/index.faiss")) {
            r.installedVersion = v;
            r.isCustom = storedCustom;
        } else if (!r.isCustom) {
            r.installedVersion.clear();
        }
    }
}

void IndexCatalog::saveInstalledState()
{
    QJsonObject cloud;

    QJsonObject custom = readJsonFile(customJsonPath());

    for (const Row &r : rows_) {
        if (r.isCustom) {
            if (r.installedVersion.isEmpty())
                custom.remove(r.id);
            else
                custom.insert(r.id, QJsonObject{{"version", r.installedVersion}});
            continue;
        }
        if (r.installedVersion.isEmpty())
            continue;
        cloud.insert(r.id, QJsonObject{{"version", r.installedVersion}, {"custom", false}});
    }

    for (const QString &k : custom.keys())
        if (!QFile::exists(installRoot() + "/" + k + "/index.faiss"))
            custom.remove(k);

    QDir().mkpath(installRoot());
    writeJsonFile(installedJsonPath(), cloud);
    writeJsonFile(customJsonPath(), custom);
}

int IndexCatalog::dlRowById()
{
    for (int i = 0; i < rows_.size(); ++i)
        if (rows_[i].id == dlId_)
            return i;
    return -1;
}

void IndexCatalog::refresh(bool manual)
{
    if (reply_)
        return;

    pendingRefresh_ = false;
    const quint64 gen = ++refreshGen_;

    auto &config = Config::instance();
    auto &guard = NetGuard::instance();

    migrateCustomEntries();
    migrateInstalledJson();

    beginResetModel();
    rows_.clear();
    scanLocalIndexes();
    loadInstalledState();
    pruneMissingCustomRows();
    endResetModel();

    const QUrl manifestUrl(config.getIndexManifestUrl());
    const QString checkKey = QStringLiteral("manifest:")
                             + (isEnMode() ? QStringLiteral("EN:") : QStringLiteral("JP:"))
                             + manifestUrl.toString(QUrl::FullyEncoded);
    const QString cachePath = manifestCachePath(manifestUrl);
    const QJsonObject cachedManifest = readJsonFile(cachePath);

    if (cachedManifest.value("indexes").isArray())
        applyManifest(cachedManifest);

    const qint64 intervalWaitSeconds = config.updateCheckWaitSeconds(checkKey, manual);
    const qint64 serverWaitMs = guard.blockedForMs(manifestUrl);
    const qint64 waitMs = qMax(intervalWaitSeconds * 1000, serverWaitMs);

    if (waitMs > 0) {
        setStatus(QString("Showing saved/local indexes · next check in %1")
                      .arg(NetGuard::minsText(waitMs)));

        if (!pendingDownloadId_.isEmpty()) {
            finishManifestCheck(cachedManifest.value("indexes").isArray());
        } else if (!manual) {
            emit refreshFinished();
        }

        return;
    }

    QNetworkRequest request(manifestUrl);

    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setHeader(QNetworkRequest::UserAgentHeader, QByteArray("WSDeckImporter/") + APP_VERSION);
    request.setTransferTimeout(15000);

    config.recordUpdateCheck(checkKey);

    QNetworkReply *reply = nam_.get(request);
    reply_ = reply;

    setStatus("Checking for index updates…");

    connect(reply, &QNetworkReply::finished, this, [this, reply, gen, cachePath] {
        const NetResult outcome = NetGuard::instance().noteReply(reply->url(), reply);

        reply->deleteLater();

        if (reply_ == reply)
            reply_ = nullptr;

        emit stateChanged();

        if (pendingRefresh_) {
            pendingRefresh_ = false;

            QTimer::singleShot(0, this, [this] { refresh(false); });

            return;
        }

        if (gen != refreshGen_)
            return;

        if (!outcome.ok()) {
            setStatus(outcome.message + " · showing saved/local indexes.");

            finishManifestCheck(false);
            return;
        }

        const QByteArray body = reply->readAll();

        QJsonParseError parseError;
        const QJsonDocument document = QJsonDocument::fromJson(body, &parseError);

        if (parseError.error != QJsonParseError::NoError || !document.isObject()
            || !document.object().value("indexes").isArray()) {
            setStatus("Manifest must contain a valid indexes array.");

            if (pendingDownloadId_.isEmpty())
                emit errorOccurred(status_);

            finishManifestCheck(false);
            return;
        }

        QSaveFile cache(cachePath);

        if (!cache.open(QIODevice::WriteOnly)) {
            qWarning() << "Manifest cache open failed:" << cachePath << cache.errorString();
        } else if (cache.write(body) != body.size()) {
            qWarning() << "Manifest cache write failed:" << cachePath << cache.errorString();

            cache.cancelWriting();
        } else if (!cache.commit()) {
            qWarning() << "Manifest cache commit failed:" << cachePath << cache.errorString();
        }

        applyManifest(document.object());

        finishManifestCheck(true);
    });
}

QString IndexCatalog::manifestCachePath(const QUrl &url) const
{
    return manifestCachePathForEdition(url,
                                       isEnMode() ? QStringLiteral("en") : QStringLiteral("jp"));
}

QString IndexCatalog::manifestCachePathForEdition(const QUrl &url, const QString &edition)
{
    const QString directory = QStandardPaths::writableLocation(QStandardPaths::CacheLocation)
                              + "/manifests";

    QDir().mkpath(directory);

    const QByteArray identity = (edition == QStringLiteral("en") ? QByteArray("EN:")
                                                                 : QByteArray("JP:"))
                                + url.toEncoded();

    const QByteArray hash = QCryptographicHash::hash(identity, QCryptographicHash::Sha256).toHex();

    return directory + "/" + QString::fromLatin1(hash) + ".json";
}

void IndexCatalog::prepareStartupManifests(QWidget *parent)
{
    auto &config = Config::instance();
    auto &guard = NetGuard::instance();

    struct Job
    {
        QUrl url;
        QString edition;
        QString checkKey;
        QString cachePath;
    };

    QVector<Job> jobs;

    for (int i = 0; i < 2; ++i) {
        const bool english = i == 1;

        const auto mode = english ? Config::DetectLocaleMode::EN : Config::DetectLocaleMode::JP;

        const QString edition = english ? QStringLiteral("en") : QStringLiteral("jp");

        const QUrl url(config.getIndexManifestUrl(mode));

        if (!url.isValid()
            || (url.scheme() != QStringLiteral("https") && url.scheme() != QStringLiteral("http"))) {
            qWarning() << "[Startup manifests] Invalid URL:" << edition << url;
            continue;
        }

        // Same key used by IndexCatalog::refresh().
        const QString checkKey = QStringLiteral("manifest:")
                                 + (english ? QStringLiteral("EN:") : QStringLiteral("JP:"))
                                 + url.toString(QUrl::FullyEncoded);

        // Respect the saved automatic cooldown and host backoff.
        if (config.updateCheckWaitSeconds(checkKey, false) > 0 || guard.blockedForMs(url) > 0) {
            qDebug() << "[Startup manifests] Using saved cache:" << edition;
            continue;
        }

        jobs.append(Job{url, edition, checkKey, manifestCachePathForEdition(url, edition)});
    }

    // Both checks were skipped. Continue startup using saved caches.
    if (jobs.isEmpty())
        return;

    QProgressDialog progress(QStringLiteral("Checking JP and EN set catalogues…"),
                             QString(),
                             0,
                             0,
                             parent);

    progress.setWindowTitle(QStringLiteral("WSDeckImporter"));
    progress.setCancelButton(nullptr);
    progress.setWindowModality(Qt::ApplicationModal);
    progress.setMinimumDuration(0);
    progress.setAutoClose(false);
    progress.setAutoReset(false);
    progress.show();

    QEventLoop loop;
    QTimer deadline;
    deadline.setSingleShot(true);

    QVector<quint64> requestIds;
    int remaining = int(jobs.size());
    bool finished = false;

    // Destroy this context before the captured local state goes away.
    QObject callbackContext;

    QObject::connect(&deadline, &QTimer::timeout, &callbackContext, [&] {
        qWarning() << "[Startup manifests] Startup deadline reached;"
                   << "continuing with saved caches.";

        finished = true;
        loop.quit();
    });

    for (const Job &job : jobs) {
        // Record attempts, including failed attempts, as refresh() does.
        config.recordUpdateCheck(job.checkKey);

        NetRequest request;
        request.url = job.url;
        request.key = job.checkKey;
        request.useCache = false;
        request.timeoutMs = 15000;
        request.retries = 0;

        const quint64 id = guard.get(request, &callbackContext, [&, job](const NetResult &result) {
            if (finished)
                return;

            if (!result.ok()) {
                qWarning() << "[Startup manifests] Check failed:" << job.edition << result.message;
            } else {
                QJsonParseError parseError;

                const QJsonDocument document = QJsonDocument::fromJson(result.body, &parseError);

                const bool valid = parseError.error == QJsonParseError::NoError
                                   && document.isObject()
                                   && document.object().value("indexes").isArray();

                if (!valid) {
                    qWarning() << "[Startup manifests] Invalid manifest:" << job.edition;
                } else {
                    QSaveFile file(job.cachePath);

                    if (!file.open(QIODevice::WriteOnly)) {
                        qWarning() << "[Startup manifests] Cannot open cache:" << job.edition
                                   << file.errorString();
                    } else if (file.write(result.body) != result.body.size()) {
                        qWarning() << "[Startup manifests] Cache write failed:" << job.edition
                                   << file.errorString();

                        file.cancelWriting();
                    } else if (!file.commit()) {
                        qWarning() << "[Startup manifests] Cache commit failed:" << job.edition
                                   << file.errorString();
                    } else {
                        qDebug() << "[Startup manifests] Saved:" << job.edition;
                    }
                }
            }

            --remaining;

            if (remaining == 0) {
                finished = true;
                loop.quit();
            }
        });

        requestIds.append(id);
    }

    // Bound the startup wait, including any NetGuard queue time.
    deadline.start(35000);

    if (!finished)
        loop.exec();

    deadline.stop();
    finished = true;

    // Cancel any requests still waiting when the deadline expired.
    for (quint64 id : requestIds)
        guard.cancel(id);

    progress.hide();
}

void IndexCatalog::applyManifest(const QJsonObject &manifest)
{
    {
        const QString edition = isEnMode() ? QStringLiteral("en") : QStringLiteral("jp");
        const QString directory = QStandardPaths::writableLocation(QStandardPaths::CacheLocation)
                                  + "/manifests";
        QDir().mkpath(directory);
        const QJsonObject snapshot{{"edition", edition}, {"manifest", manifest}};
        const QByteArray bytes = QJsonDocument(snapshot).toJson(QJsonDocument::Compact);
        QSaveFile file(directory + "/deck-groups-" + edition + ".json");
        if (file.open(QIODevice::WriteOnly)) {
            if (file.write(bytes) == bytes.size()) {
                if (!file.commit())
                    qWarning() << "[IndexCatalog] Could not save deck group snapshot:"
                               << file.errorString();
            } else {
                file.cancelWriting();
            }
        } else {
            qWarning() << "[IndexCatalog] Could not open deck group snapshot:"
                       << file.errorString();
        }
    }

    beginResetModel();

    rows_.clear();
    scanLocalIndexes();
    loadInstalledState();

    bool adopted = false;

    const QJsonArray indexes = manifest.value("indexes").toArray();

    for (const QJsonValue &value : indexes) {
        const QJsonObject object = value.toObject();
        const QString id = object.value("id").toString();

        if (id.isEmpty())
            continue;

        Row *target = nullptr;

        for (Row &row : rows_) {
            if (row.id == id) {
                target = &row;
                break;
            }
        }

        if (target && target->isCustom) {
            if (target->noEntry) {
                target->isCustom = false;
                target->installedVersion = "unknown";
                adopted = true;
            } else {
                setStatus("Custom index '" + id + "' shadows a cloud index of the same name.");
                continue;
            }
        }

        if (!target) {
            Row row;
            row.id = id;

            rows_.push_back(row);
            target = &rows_.last();
        }

        target->name = object.value("name").toString(id);

        target->desc = object.value("description").toString(target->desc);

        target->version = object.value("version").toVariant().toString();

        target->files.clear();
        target->totalSize = 0;

        const QJsonArray files = object.value("files").toArray();

        for (const QJsonValue &fileValue : files) {
            const QJsonObject fileObject = fileValue.toObject();

            FileEntry file;
            file.name = fileObject.value("name").toString();
            file.url = fileObject.value("url").toString();
            file.sha256 = fileObject.value("sha256").toString();

            file.size = static_cast<qint64>(fileObject.value("size").toDouble());

            target->totalSize += file.size;
            target->files.push_back(file);
        }
    }

    if (adopted)
        saveInstalledState();

    loadInstalledState();
    pruneMissingCustomRows();

    endResetModel();

    int updates = 0;

    for (const Row &row : rows_) {
        if (!row.installedVersion.isEmpty() && row.installedVersion != row.version) {
            ++updates;
        }
    }

    if (updates > 0) {
        setStatus(
            QString("%1 index(es) available · %2 update(s) ready").arg(rows_.size()).arg(updates));
    } else {
        setStatus(QString("%1 index(es) available").arg(rows_.size()));
    }
}

void IndexCatalog::useById(const QString &id)
{
    for (int i = 0; i < rows_.size(); ++i)
        if (rows_[i].id == id) {
            use(i);
            return;
        }
}

void IndexCatalog::finishManifestCheck(bool success)
{
    const QString requestedId = pendingDownloadId_;
    pendingDownloadId_.clear();

    if (requestedId.isEmpty()) {
        emit refreshFinished();
        return;
    }

    if (!success) {
        emit errorOccurred(status_);
        return;
    }

    // applyManifest may have changed the row order
    for (int i = 0; i < rows_.size(); ++i) {
        if (rows_[i].id == requestedId) {
            startDownload(i);
            return;
        }
    }

    setStatus("This index is no longer available in the latest manifest.");
    emit errorOccurred(status_);
}

void IndexCatalog::download(int row)
{
    if (reply_ || !dlId_.isEmpty() || !pendingDownloadId_.isEmpty() || row < 0
        || row >= rows_.size()) {
        return;
    }

    auto &config = Config::instance();

    // Capture the ID before applying a manifest can reorder the model
    const QString requestedId = rows_[row].id;
    const QString requestedName = rows_[row].name;

    // Preserve the existing cooldown for this individual index
    const QString itemKey = QStringLiteral("item-download:faiss:")
                            + (isEnMode() ? QStringLiteral("EN:") : QStringLiteral("JP:"))
                            + requestedId;

    const qint64 itemWaitSeconds = config.updateCheckWaitSeconds(itemKey, true);

    if (itemWaitSeconds > 0) {
        setStatus(QString("Download cooldown for %1 · try again in %2")
                      .arg(requestedName, NetGuard::minsText(itemWaitSeconds * 1000)));
        return;
    }

    const QUrl manifestUrl(config.getIndexManifestUrl());

    // Use the same key as refresh
    const QString manifestKey = QStringLiteral("manifest:")
                                + (isEnMode() ? QStringLiteral("EN:") : QStringLiteral("JP:"))
                                + manifestUrl.toString(QUrl::FullyEncoded);

    const qint64 intervalWaitMs = config.updateCheckWaitSeconds(manifestKey, true) * 1000;

    const qint64 serverWaitMs = NetGuard::instance().blockedForMs(manifestUrl);

    const qint64 waitMs = qMax(intervalWaitMs, serverWaitMs);

    if (waitMs > 0) {
        // The manifest check on cd
        const QJsonObject cached = readJsonFile(manifestCachePath(manifestUrl));

        if (!cached.value("indexes").isArray()) {
            setStatus(QString("No saved manifest is available · try again in %1")
                          .arg(NetGuard::minsText(waitMs)));
            return;
        }

        applyManifest(cached);

        // Never reuse the old row number after applying a manifest
        for (int i = 0; i < rows_.size(); ++i) {
            if (rows_[i].id == requestedId) {
                startDownload(i);
                return;
            }
        }

        setStatus("This index is no longer listed in the saved manifest.");
        return;
    }

    // A fresh manifest check is allowed
    pendingDownloadId_ = requestedId;
    refresh(true);
}

void IndexCatalog::startDownload(int row)
{
    if (reply_ || !dlId_.isEmpty() || row < 0 || row >= rows_.size()) {
        return;
    }

    for (const char *required : {"index.faiss", "row2card.npy", "id_map.json", "manifest.json"}) {
        bool listed = false;
        for (const auto &file : rows_[row].files)
            listed |= file.name == QLatin1String(required);
        if (!listed) {
            emit errorOccurred(
                QStringLiteral("The download catalogue does not list %1 for this index. "
                               "Publish the complete V2 package before downloading.")
                    .arg(QLatin1String(required)));
            return;
        }
    }

    const QString cooldownKey = QStringLiteral("item-download:faiss:")
                                + (isEnMode() ? QStringLiteral("EN:") : QStringLiteral("JP:"))
                                + rows_[row].id;

    const qint64 waitSeconds = Config::instance().updateCheckWaitSeconds(cooldownKey, true);

    if (waitSeconds > 0) {
        setStatus(QString("Download cooldown for %1 · try again in %2")
                      .arg(rows_[row].name, NetGuard::minsText(waitSeconds * 1000)));

        return;
    }

    dlCooldownKey_ = cooldownKey;
    dlAttemptStarted_ = false;
    downloadPlan_ = rows_[row];

    dlRow_ = row;
    dlId_ = rows_[row].id;
    dlFile_ = 0;
    dlBytesBefore_ = 0;
    dlDir_ = dirFor(rows_[row].id);

    QDir().mkpath(dlDir_);
    QFile marker(dlDir_ + "/.wsdi-installing");
    if (!marker.open(QIODevice::WriteOnly) || marker.write("incomplete\n") < 0) {
        finishDownload(false, "Cannot mark the index download as incomplete.");
        return;
    }
    marker.close();

    rows_[row].downloading = true;
    rows_[row].progress = 0.0;

    touchRow(row);
    setStatus("Downloading " + rows_[row].name + "…");

    refreshCompatibility();

    startNextFile();
}

void IndexCatalog::startNextFile()
{
    int row = dlRowById();
    if (row < 0)
        return;

    const Row &r = downloadPlan_;

    if (dlFile_ >= r.files.size()) {
        const QString problem = IndexCompatibility::packageProblem(dlDir_);
        if (!problem.isEmpty()) {
            finishDownload(false, problem);
            return;
        }
        if (!QFile::remove(dlDir_ + "/.wsdi-installing")) {
            finishDownload(false, "Cannot finish the index installation marker.");
            return;
        }
        rows_[row].installedVersion = r.version;

        saveInstalledState();

        finishDownload(true, r.name + " installed (v" + r.version + ").");
        return;
    }

    const FileEntry &fe = r.files[dlFile_];
    const qint64 blockedMs = NetGuard::instance().blockedForMs(QUrl(fe.url));

    if (blockedMs > 0) {
        finishDownload(false,
                       QString("Download server cooldown · try again in %1")
                           .arg(NetGuard::minsText(blockedMs)));
        return;
    }

    outFile_.setFileName(dlDir_ + "/" + fe.name + ".part");
    if (!outFile_.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        finishDownload(false, "Cannot write to " + dlDir_);
        return;
    }

    QNetworkRequest req{QUrl(fe.url)};
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                     QNetworkRequest::NoLessSafeRedirectPolicy);
    req.setHeader(QNetworkRequest::UserAgentHeader, QByteArray("WSDeckImporter/") + APP_VERSION);
    reply_ = nam_.get(req);

    if (!dlAttemptStarted_) {
        dlAttemptStarted_ = true;

        Config::instance().recordUpdateCheck(dlCooldownKey_);
    }
    emit stateChanged();

    connect(reply_, &QNetworkReply::readyRead, this, [this] {
        if (reply_)
            outFile_.write(reply_->readAll());
    });
    connect(reply_, &QNetworkReply::downloadProgress, this, [this](qint64 got, qint64 total) {
        int row = dlRowById();
        if (row < 0)
            return;
        Row &r = rows_[row];
        const qint64 denom = downloadPlan_.totalSize > 0
                                 ? downloadPlan_.totalSize
                                 : dlBytesBefore_ + std::max<qint64>(total, 1);
        r.progress = double(dlBytesBefore_ + got) / double(denom);
        if (r.progress > 1.0)
            r.progress = 1.0;
        touchRow(row);
    });
    connect(reply_, &QNetworkReply::finished, this, [this] {
        NetGuard::instance().noteReply(reply_->url(), reply_);
        const bool aborted = (reply_->error() == QNetworkReply::OperationCanceledError);
        const bool ok = (reply_->error() == QNetworkReply::NoError);
        const QString err = reply_->errorString();
        outFile_.write(reply_->readAll());
        outFile_.close();
        reply_->deleteLater();
        reply_ = nullptr;

        if (aborted) {
            QFile::remove(outFile_.fileName());
            finishDownload(false, "Download cancelled.");
            return;
        }
        if (!ok) {
            QFile::remove(outFile_.fileName());
            finishDownload(false, "Download failed: " + err);
            return;
        }

        int row = dlRowById();
        if (row < 0) {
            QFile::remove(outFile_.fileName());
            finishDownload(false, "Index no longer present.");
            return;
        }
        const Row &r = downloadPlan_;
        if (dlFile_ >= r.files.size()) {
            finishDownload(false, "Index changed during download.");
            return;
        }
        const FileEntry &fe = r.files[dlFile_];

        if (!fe.sha256.isEmpty()) {
            QFile f(outFile_.fileName());
            if (f.open(QIODevice::ReadOnly)) {
                QCryptographicHash h(QCryptographicHash::Sha256);
                h.addData(&f);
                if (h.result().toHex() != fe.sha256.toLatin1().toLower()) {
                    f.close();
                    QFile::remove(outFile_.fileName());
                    finishDownload(false, fe.name + " failed its checksum — download aborted.");
                    return;
                }
            }
        }

        const QString finalPath = dlDir_ + "/" + fe.name;
        if ((QFile::exists(finalPath) && !QFile::remove(finalPath))
            || !QFile::rename(outFile_.fileName(), finalPath)) {
            finishDownload(false, "Cannot replace " + finalPath);
            return;
        }

        dlBytesBefore_ += fe.size > 0 ? fe.size : QFileInfo(finalPath).size();
        ++dlFile_;
        startNextFile();
    });
}

void IndexCatalog::finishDownload(bool ok, const QString &message)
{
    int row = dlRowById();
    if (row >= 0) {
        rows_[row].downloading = false;
        rows_[row].progress = ok ? 1.0 : 0.0;
        touchRow(row);
    }
    dlRow_ = -1;
    dlId_.clear();
    downloadPlan_ = Row{};
    dlCooldownKey_.clear();
    dlAttemptStarted_ = false;
    refreshCompatibility();
    setStatus(message);
    if (!ok && !pendingRefresh_)
        emit errorOccurred(message);

    if (pendingRefresh_) {
        pendingRefresh_ = false;
        QTimer::singleShot(0, this, [this] { refresh(false); });
    }
}

void IndexCatalog::cancel()
{
    pendingDownloadId_.clear();

    if (reply_)
        reply_->abort();
}

void IndexCatalog::use(int row)
{
    if (row < 0 || row >= rows_.size() || busy())
        return;
    const QString directory = dirForRow(rows_[row]);
    const QString problem = IndexInstallPolicy::problem(directory);
    if (!problem.isEmpty()) {
        refreshCompatibility();
        setStatus(problem);
        emit errorOccurred(problem);
        return;
    }

    emit useIndexRequested(directory);
}

void IndexCatalog::confirmUse(const QString &directory, bool loaded)
{
    for (const Row &row : rows_) {
        if (QDir(dirForRow(row)) != QDir(directory))
            continue;
        activeId_ = row.id;
        if (Config::instance().getCurIndexId() != row.id)
            Config::instance().setCurIndexId(row.id);
        setStatus((loaded ? QStringLiteral("Using ") : QStringLiteral("Selected ")) + row.name
                  + (loaded ? QStringLiteral(".") : QStringLiteral(". Models are unloaded.")));
        return;
    }
}

void IndexCatalog::refreshCompatibility()
{
    QStringList names;
    for (Row &row : rows_) {
        const QString directory = dirForRow(row);
        const bool installed = !row.installedVersion.isEmpty()
                               || QFile::exists(directory + "/index.faiss");
        row.compatibilityError = installed ? IndexInstallPolicy::problem(directory) : QString();
        if (!row.compatibilityError.isEmpty())
            names.append(row.name);
    }
    compatibilityWarning_
        = names.isEmpty()
              ? QString()
              : QStringLiteral(
                    "%1 installed index(es) need updating or repair: %2. "
                    "Loading is blocked until a compatible, complete package is installed.")
                    .arg(names.size())
                    .arg(names.mid(0, 3).join(", ")
                         + (names.size() > 3 ? QStringLiteral(" …") : QString()));
    if (!rows_.isEmpty())
        emit dataChanged(index(0), index(rows_.size() - 1), {CompatibilityErrorRole});
    emit stateChanged();
    emit compatibilityChecked();
}

void IndexCatalog::removeIndex(int row)
{
    if (row < 0 || row >= rows_.size())
        return;
    QDir(dirForRow(rows_[row])).removeRecursively();
    rows_[row].installedVersion.clear();
    rows_[row].progress = 0.0;
    saveInstalledState();
    touchRow(row);
    refreshCompatibility();
    setStatus(rows_[row].name + " removed.");
}

void IndexCatalog::pruneMissingCustomRows()
{
    bool changed = false;
    for (int i = rows_.size() - 1; i >= 0; --i) {
        Row &r = rows_[i];

        if (!r.isCustom)
            continue;
        if (r.downloading)
            continue;
        if (dlId_ == r.id)
            continue;

        const bool folderGone = !QFile::exists(dirForRow(r) + "/index.faiss");
        if (folderGone) {
            rows_.remove(i);
            changed = true;
        }
    }
    if (changed)
        saveInstalledState();
}

void IndexCatalog::scanLocalIndexes()
{
    const bool en = isEnMode();
    const QJsonObject installed = readInstalledJson();
    const QJsonObject customs = readJsonFile(customJsonPath());
    const QJsonObject jpFile = en ? readJsonFile(installRoot() + "/installed.json") : QJsonObject();

    QDir root(installRoot());
    QVector<Row> disk;
    const QStringList subdirs = root.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QString &folder : subdirs) {
        const bool enFolder = folder.startsWith(kEnPrefix);
        if (enFolder && !en)
            continue;
        const QString id = enFolder ? folder.mid(kEnPrefix.size()) : folder;
        if (id.isEmpty())
            continue;

        QDir d(root.filePath(folder));
        const bool looksLikeIndex = d.exists("index.faiss") || d.exists("id_map.json")
                                    || d.exists("row2card.npy");
        if (!looksLikeIndex)
            continue;

        Row r;
        r.id = id;
        r.name = id;
        r.desc = "Local index";
        r.installedVersion = "local";

        if (!enFolder && en) {
            const QJsonValue jp = jpFile.value(id);
            const bool jpCloud = jp.isObject() && !jp.toObject().value("custom").toBool(true);
            if (!customs.contains(id) && jpCloud)
                continue;
            r.isCustom = true;
            r.noEntry = false;
        } else {
            const QJsonValue entry = installed.value(id);
            r.noEntry = !entry.isObject() && !entry.isString();
            const bool knownAsCatalog = entry.isObject()
                                        && !entry.toObject().value("custom").toBool(true);
            r.isCustom = !knownAsCatalog;
        }

        for (const QFileInfo &fi : d.entryInfoList(QDir::Files))
            r.totalSize += fi.size();
        disk.push_back(r);
    }

    for (const Row &dr : disk) {
        bool found = false;
        for (Row &r : rows_)
            if (r.id == dr.id) {
                found = true;
                break;
            }
        if (!found)
            rows_.push_back(dr);
    }
}
