#pragma once

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QString>
#include <QUrl>

// Shared by the UI and ModelService: no Widgets dependency.
namespace IdentifierModelPolicy {

inline QString absolutePath(const QString &path)
{
    if (path.trimmed().isEmpty())
        return {};
    return QDir::cleanPath(QFileInfo(path).isAbsolute()
                              ? path
                              : QDir(QCoreApplication::applicationDirPath()).absoluteFilePath(path));
}

inline bool available(const QString &path)
{
    const QFileInfo file(absolutePath(path));
    return file.isFile() && file.isReadable() && file.size() > 0;
}

inline bool isV2(const QString &path)
{
    const QFileInfo file(path);
    return file.suffix().compare(QStringLiteral("onnx"), Qt::CaseInsensitive) == 0
           && file.completeBaseName().endsWith(QStringLiteral("_v2"), Qt::CaseInsensitive);
}

inline bool usable(const QString &path)
{
    return isV2(path) && available(path);
}

inline QString downloadFileName(const QUrl &url)
{
    if (!url.isValid() || url.scheme() != QStringLiteral("https") || url.host().isEmpty())
        return {};

    const QString encodedName = url.path(QUrl::FullyEncoded).section(QLatin1Char('/'), -1);
    if (encodedName.contains(QStringLiteral("%2f"), Qt::CaseInsensitive))
        return {};
    const QString name = url.fileName(QUrl::FullyDecoded);
    if (name.isEmpty() || name.endsWith(QLatin1Char('.')) || name.endsWith(QLatin1Char(' ')))
        return {};
    const QString forbidden = QStringLiteral("/\\:*?\"<>|");
    for (const QChar c : name) {
        if (c.unicode() < 32 || forbidden.contains(c))
            return {};
    }
    if (QFileInfo(name).suffix().compare(QStringLiteral("onnx"), Qt::CaseInsensitive) != 0)
        return {};
    return name;
}

inline QString upgradeMessage()
{
    return QStringLiteral("This identifier is not a V2 model. V1 identifiers are incompatible "
                          "with this version of WSDeckImporter. Open Manage model downloads "
                          "and download a V2 identifier (a filename ending in _v2.onnx). "
                          "Renaming a V1 file does not upgrade it.");
}

} // namespace IdentifierModelPolicy
