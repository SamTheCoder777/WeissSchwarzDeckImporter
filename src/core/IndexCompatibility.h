#pragma once

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <cmath>

namespace IndexCompatibility {

inline QString manifestProblem(const QJsonObject &m)
{
    if (m.value("region_layout_sha256").toString()
        != QStringLiteral("2044c223122ffbc4aeca1f54b6c3f0bdd0fd033effedecd0659f2ce223670d6b"))
        return QStringLiteral("This index uses an older or incompatible region layout. Download a V2 index.");

    if (m.value("format").toString() != QStringLiteral("tcg_crop_first_onnx_v1")
        || m.value("preprocess").toString()
            != QStringLiteral("pil_bicubic_hv_u8_then_normalized_float_aa_v1")
        || m.value("dim").toDouble() != 1024
        || m.value("patch_multiple").toDouble() != 16
        || m.value("longest_side").toDouble() != 336
        || m.value("min_short").toDouble() != 32
        || m.value("region_encoding").toString() != QStringLiteral("crop_first")
        || m.value("metric").toString() != QStringLiteral("inner_product")
        || !m.value("normalized").toBool())
        return QStringLiteral("This index was built with incompatible encoder settings. Download or rebuild it for V2.");

    const QString type = m.value("index_type").toString();
    if (type != QStringLiteral("flat") && type != QStringLiteral("sq8"))
        return QStringLiteral("This index type is unsupported. Use FlatIP or SQ8.");

    for (const char *key : {"rows", "cards"}) {
        const double value = m.value(QLatin1String(key)).toDouble(-1);
        if (!std::isfinite(value) || value < 1 || value != std::floor(value))
            return QStringLiteral("The index manifest has invalid card/vector counts.");
    }
    static const QRegularExpression sha(QStringLiteral("^[0-9a-fA-F]{64}$"));
    if (!sha.match(m.value("model_sha256").toString()).hasMatch())
        return QStringLiteral("The index manifest is missing its model identifier.");
    return {};
}

inline QString readManifest(const QString &directory, QJsonObject *out = nullptr)
{
    QFile file(QDir(directory).filePath(QStringLiteral("manifest.json")));
    if (!file.open(QIODevice::ReadOnly))
        return QStringLiteral("Cannot read %1: %2. Download the complete V2 index package.")
            .arg(file.fileName(), file.errorString());
    QJsonParseError error;
    const auto doc = QJsonDocument::fromJson(file.readAll(), &error);
    if (error.error != QJsonParseError::NoError || !doc.isObject())
        return QStringLiteral("The per-index manifest.json is invalid. Download the index again.");
    const QString problem = manifestProblem(doc.object());
    if (problem.isEmpty() && out)
        *out = doc.object();
    return problem;
}

inline QString packageProblem(const QString &directory)
{
    if (directory.trimmed().isEmpty())
        return QStringLiteral("Choose an index first.");
    for (const char *name : {"index.faiss", "row2card.npy", "id_map.json", "manifest.json"}) {
        QFile file(QDir(directory).filePath(QLatin1String(name)));
        if (!file.open(QIODevice::ReadOnly) || file.size() <= 0)
            return QStringLiteral("Missing, empty or unreadable %1. Download the complete V2 index package.")
                .arg(file.fileName());
    }
    return readManifest(directory);
}
} // namespace IndexCompatibility
