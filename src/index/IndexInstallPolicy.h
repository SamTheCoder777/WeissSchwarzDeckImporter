#pragma once

#include "IndexCatalog.h"
#include "../core/Config.h"
#include "../core/IndexCompatibility.h"
#include <QJsonArray>

// Read-only checks. A missing remote cache means freshness is unknown;
// it never bypasses the local package/encoder checks.
namespace IndexInstallPolicy {
inline QJsonObject objectFromFile(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly)
        ? QJsonDocument::fromJson(file.readAll()).object() : QJsonObject();
}

inline QString problem(const QString &directory)
{
    if (QFile::exists(QDir(directory).filePath(".wsdi-installing")))
        return QStringLiteral("This index download is incomplete. Download it again before loading.");
    const QString invalid = IndexCompatibility::packageProblem(directory);
    if (!invalid.isEmpty())
        return invalid;

    const QFileInfo info(QDir::cleanPath(directory));
    const QString root = Config::instance().getIndexInstallPath();
    if (QDir(info.absolutePath()) != QDir(root))
        return {}; // External/custom package: no catalogue version to compare.

    const QString folder = info.fileName();
    if (objectFromFile(root + "/custom_indexes.json").contains(folder))
        return {};
    const bool english = folder.startsWith("EN_");
    const QString id = english ? folder.mid(3) : folder;
    const auto mode = english ? Config::DetectLocaleMode::EN : Config::DetectLocaleMode::JP;
    const auto cache = IndexCatalog::manifestCachePathForEdition(
        QUrl(Config::instance().getIndexManifestUrl(mode)), english ? "en" : "jp");
    const auto installed = objectFromFile(root + (english ? "/installed_en.json" : "/installed.json"));
    const auto entry = installed.value(id);
    if (entry.isObject() && entry.toObject().value("custom").toBool())
        return {};
    const QString version = entry.isObject()
        ? entry.toObject().value("version").toVariant().toString() : entry.toString();

    const auto indexes = objectFromFile(cache).value("indexes").toArray();
    for (const auto &value : indexes) {
        const auto remote = value.toObject();
        if (remote.value("id").toString() != id)
            continue;
        const QString latest = remote.value("version").toVariant().toString();
        if (!latest.isEmpty() && latest != version)
            return QStringLiteral("Installed index version %1 differs from catalogue version %2. Update this index before loading.")
                .arg(version.isEmpty() ? QStringLiteral("unknown") : version, latest);
        break;
    }
    return {};
}
} // namespace IndexInstallPolicy
