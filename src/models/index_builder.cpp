#include "index_builder.h"
#include "tcg_util.h"
#include <QJsonDocument>
#include <QRegularExpression>
#include <QUuid>
#include <algorithm>
#include <cctype>
#include <faiss/IndexFlat.h>
#include <faiss/impl/io.h>
#include <faiss/index_io.h>
#include <filesystem>
#include <fstream>
#include <limits>
#include <opencv2/imgcodecs.hpp>
#include <set>
#include <unordered_map>
namespace fs = std::filesystem;
void IndexBuilder::create_index_batched(const std::string &image_dir, const std::string &save_dir,
                                        int batch_size, bool raw, ProgressFn progress) {
    if (batch_size < 1)
        throw std::invalid_argument("batch_size must be positive");
    const fs::path source = fs::weakly_canonical(TcgUtil::path(image_dir)),
                   target = fs::absolute(TcgUtil::path(save_dir)).lexically_normal();
    if (!fs::is_directory(source))
        throw std::runtime_error("Image directory does not exist");
    auto relative = target.lexically_relative(source);
    if (relative.empty() || (relative.begin() != relative.end() && *relative.begin() != ".."))
        throw std::runtime_error("Output must be outside gallery");
    if (fs::exists(target) && (!fs::is_directory(target) || !fs::is_empty(target)))
        throw std::runtime_error("Choose a new or empty output directory");
    std::vector<fs::path> paths;
    const std::set<std::string> extensions{".png", ".jpg", ".jpeg", ".webp", ".bmp"};
    for (const auto &entry : fs::recursive_directory_iterator(source))
        if (entry.is_regular_file()) {
            auto e = TcgUtil::utf8(entry.path().extension());
            std::transform(e.begin(), e.end(), e.begin(),
                           [](unsigned char c) { return char(std::tolower(c)); });
            if (extensions.count(e))
                paths.push_back(entry.path());
        }
    std::sort(paths.begin(), paths.end(), [&](const auto &a, const auto &b) {
        return a.lexically_relative(source).generic_u8string() <
               b.lexically_relative(source).generic_u8string();
    });
    if (paths.size() > size_t(std::numeric_limits<int>::max()))
        throw std::runtime_error("Too many images");
    fs::create_directories(target.parent_path());
    auto temp =
        target.parent_path() / (TcgUtil::utf8(target.filename()) + ".building-" +
                                QUuid::createUuid().toString(QUuid::WithoutBraces).toStdString());
    fs::create_directory(temp);
    const QRegularExpression pattern(QStringLiteral("^\\w+-\\w+-.+$"),
                                     QRegularExpression::UseUnicodePropertiesOption);
    faiss::IndexFlatIP index(core_.out_dim());
    std::vector<int> mapping;
    std::vector<std::string> cards;
    std::unordered_map<std::string, int> cardSlots;
    int processed = 0, visited = 0;
    try {
        for (const auto &path : paths) {
            if (cancelRequested_.load())
                throw std::runtime_error("Cancelled by user");
            ++visited;
            QString cid = TcgUtil::qs(TcgUtil::utf8(path.stem()));
            if (!raw) {
                if (!pattern.match(cid).hasMatch())
                    continue;
                cid.replace(cid.indexOf('-'), 1, "/");
            }

            QFile file(TcgUtil::qs(TcgUtil::utf8(path)));
            if (!file.open(QIODevice::ReadOnly))
                throw std::runtime_error("Cannot read " + TcgUtil::utf8(path));
            auto bytes = file.readAll();
            std::vector<uchar> encoded(bytes.begin(), bytes.end());
            auto image = cv::imdecode(encoded, cv::IMREAD_COLOR | cv::IMREAD_IGNORE_ORIENTATION);
            if (image.empty())
                throw std::runtime_error("Cannot decode " + TcgUtil::utf8(path));
            auto vectors = core_.embed_gallery_regions(image);
            if (vectors.empty() || vectors.size() % size_t(core_.out_dim()))
                throw std::runtime_error("Invalid region embedding buffer");
            const std::string id = cid.toUtf8().toStdString();
            int slot;
            auto it = cardSlots.find(id);
            if (it == cardSlots.end()) {
                slot = int(cards.size());
                cards.push_back(id);
                cardSlots[id] = slot;
            } else
                slot = it->second;
            const auto rows = vectors.size() / size_t(core_.out_dim());
            index.add(rows, vectors.data());
            mapping.insert(mapping.end(), rows, slot);
            ++processed;
            if (progress && (processed % batch_size == 0 || visited == int(paths.size())))
                progress(QString("Encoded %1 images (%2 region vectors)")
                             .arg(processed)
                             .arg(index.ntotal),
                         visited, int(paths.size()));
        }
        if (cancelRequested_.load())
            throw std::runtime_error("Cancelled by user");
        if (index.ntotal == 0)
            throw std::runtime_error("No valid images to index");

        auto file = TcgUtil::open_binary(TcgUtil::utf8(temp / "index.faiss"), true);
        {
            faiss::FileIOWriter writer(file.get());
            faiss::write_index(&index, &writer);
        }
        if (std::fflush(file.get()) != 0 || std::ferror(file.get()))
            throw std::runtime_error("Failed writing index.faiss");
        if (std::fclose(file.release()) != 0)
            throw std::runtime_error("Failed closing index.faiss");
        TcgUtil::write_npy_int(TcgUtil::utf8(temp / "row2card.npy"), mapping);
        TcgUtil::write_json_string_array(TcgUtil::utf8(temp / "id_map.json"), cards);
        auto manifest = core_.contract();
        manifest["rows"] = double(index.ntotal);
        manifest["cards"] = int(cards.size());
        manifest["images"] = processed;
        manifest["index_type"] = "flat";
        manifest["id_policy"] = raw ? "raw_stem" : "first_hyphen_to_slash";
        TcgUtil::write_json(TcgUtil::utf8(temp / "manifest.json"), QJsonDocument(manifest));
        if (fs::exists(target))
            fs::remove(target);
        fs::rename(temp, target);
        if (progress)
            progress(
                QString("Created FlatIP: %1 cards, %2 vectors").arg(cards.size()).arg(index.ntotal),
                int(paths.size()), int(paths.size()));
    } catch (...) {
        fs::remove_all(temp);
        throw;
    }
}
