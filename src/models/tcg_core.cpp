#include "tcg_core.h"
#include "tcg_resample.h"
#include "tcg_util.h"
#include <QJsonArray>
#include <algorithm>
#include <cmath>
#include <faiss/IndexFlat.h>
#include <faiss/IndexScalarQuantizer.h>
#include <faiss/impl/io.h>
#include <faiss/index_io.h>
#include <filesystem>
#include <iostream>
#include <limits>
#include <opencv2/imgproc.hpp>
#include <set>
#include <thread>
#if defined(_WIN32) && !defined(TCG_DISABLE_DIRECTML)
#include <dml_provider_factory.h>
#endif
namespace {
std::vector<double> doubles(const QJsonArray &a) {
    std::vector<double> v;
    for (auto x : a) {
        if (!x.isDouble() || !std::isfinite(x.toDouble()))
            throw std::runtime_error("Invalid layout value");
        v.push_back(x.toDouble());
    }
    return v;
}
std::vector<float> chw(const cv::Mat &rgb) {
    std::vector<float> out(size_t(rgb.rows) * rgb.cols * 3);
    for (int y = 0; y < rgb.rows; ++y) {
        auto p = rgb.ptr<cv::Vec3f>(y);
        for (int x = 0; x < rgb.cols; ++x)
            for (int c = 0; c < 3; ++c)
                out[(size_t(c) * rgb.rows + y) * rgb.cols + x] = p[x][c];
    }
    return out;
}
} // namespace
TcgCore::TcgCore(const std::string &model, bool native, int img_size, bool acceleration,
                 int minimum, const std::string &metadata_path)
    : native_(native), S_(img_size), min_short_(minimum), env_(ORT_LOGGING_LEVEL_WARNING, "tcg") {
    if (!native)
        throw std::invalid_argument(
            "New encoder requires unpadded rectangular preprocessing (native=true)");
    TcgGeometry::hw(1, 1, S_, min_short_);
    const auto metaName = metadata_path.empty()
                              ? TcgUtil::utf8(TcgUtil::path(model).parent_path() / "metadata.json")
                              : metadata_path;
    auto doc = TcgUtil::json(metaName);
    if (!doc.isObject())
        throw std::runtime_error("Expected export metadata object");
    const auto meta = doc.object(), tc = meta.value("training_config").toObject();
    for (const char *name :
         {"img_size", "gallery_long", "region_out_dim", "region_grids", "region_cell_win",
          "region_strip_fractions", "region_strip_overlap", "region_interior_centers"})
        if (!tc.contains(name))
            throw std::runtime_error(std::string("Missing training_config.") + name);
    if (tc.value("region_encoding").toString() != "crop_first" ||
        tc.value("resize_policy").toString() != "long_side_then_nearest_patch_multiple" ||
        !tc.value("query_short_levels").toArray().isEmpty())
        throw std::runtime_error("Metadata is not a crop-first, aspect-aware, unbucketed encoder");
    if (tc.value("img_size").toInt() != S_ || tc.value("gallery_long").toInt() != S_)
        throw std::runtime_error("Constructor long side differs from export metadata");
    const std::string modelHash = TcgUtil::sha256(model);
    if (meta.contains("onnx_sha256") &&
        meta.value("onnx_sha256").toString() != TcgUtil::qs(modelHash))
        throw std::runtime_error("Model hash differs from metadata.json");
    out_dim_ = tc.value("region_out_dim").toInt();
    if (out_dim_ < 1 || meta.value("output").toObject().value("dim").toInt() != out_dim_)
        throw std::runtime_error("Invalid output dimension metadata");
    layout_.cellWin = tc.value("region_cell_win").toDouble();
    for (auto g : tc.value("region_grids").toArray())
        layout_.grids.push_back(g.toInt());
    layout_.fractions = doubles(tc.value("region_strip_fractions").toArray());
    layout_.centers = doubles(tc.value("region_interior_centers").toArray());
    layout_.overlap = tc.value("region_strip_overlap").toDouble();
    layout_.partial = tc.value("region_strip_partial").toBool(true);
    auto fx = tc.value("region_strip_fractions_x"), fy = tc.value("region_strip_fractions_y");
    layout_.fractionsX = fx.isArray() ? doubles(fx.toArray()) : layout_.fractions;
    layout_.fractionsY = fy.isArray() ? doubles(fy.toArray()) : layout_.fractions;
    layout_.axisSpecific =
        layout_.fractionsX != layout_.fractions || layout_.fractionsY != layout_.fractions;
    if (tc.value("region_strip_sides").isArray() &&
        !tc.value("region_strip_sides").toArray().isEmpty()) {
        layout_.sides.clear();
        for (auto s : tc.value("region_strip_sides").toArray())
            layout_.sides.push_back(s.toString().toStdString());
    }

    TcgGeometry::windows(S_ / 16, S_ / 16, layout_);
    contract_ = QJsonObject{{"format", "tcg_crop_first_onnx_v1"},
                            {"preprocess", "pil_bicubic_hv_u8_then_normalized_float_aa_v1"},
                            {"model_sha256", TcgUtil::qs(modelHash)},
                            {"checkpoint_sha256", meta.value("checkpoint_sha256").toString()},
                            {"weights", meta.value("weights").toString()},
                            {"dim", out_dim_},
                            {"patch_multiple", 16},
                            {"longest_side", S_},
                            {"min_short", min_short_},
                            {"region_encoding", "crop_first"},
                            {"training_config", tc},
                            {"metric", "inner_product"},
                            {"normalized", true}};
    so_.SetGraphOptimizationLevel(GraphOptimizationLevel::ORT_ENABLE_ALL);
    so_.SetIntraOpNumThreads(std::max(1u, std::thread::hardware_concurrency() / 2));
    so_.SetInterOpNumThreads(1);
    so_.SetExecutionMode(ExecutionMode::ORT_SEQUENTIAL);
    so_.DisableMemPattern();
#if defined(_WIN32) && !defined(TCG_DISABLE_DIRECTML)
    if (acceleration)
        Ort::ThrowOnError(OrtSessionOptionsAppendExecutionProvider_DML(so_, 0));
#else
    if (acceleration)
        std::cerr << "[tcg] DirectML is unavailable in this build; using CPU\n";
#endif
    // Fail visibly if the requested provider/model cannot initialize. Do not silently
    // hide an invalid graph behind a CPU session.
#ifdef _WIN32
    const auto ortPath = TcgUtil::utf8_to_wide(model);
#else
    const auto &ortPath = model;
#endif
    session_ = std::make_unique<Ort::Session>(env_, ortPath.c_str(), so_);
    if (session_->GetInputCount() != 1 || session_->GetOutputCount() != 1)
        throw std::runtime_error("Need one pixels input and one embedding output");
    Ort::AllocatorWithDefaultOptions alloc;
    auto in = session_->GetInputNameAllocated(0, alloc),
         out = session_->GetOutputNameAllocated(0, alloc);
    input_names_.emplace_back(in.get());
    out_name_ = out.get();
    auto inputInfo = session_->GetInputTypeInfo(0);
    auto inputTensor = inputInfo.GetTensorTypeAndShapeInfo();
    auto outputInfo = session_->GetOutputTypeInfo(0);
    auto outputTensor = outputInfo.GetTensorTypeAndShapeInfo();
    auto shape = inputTensor.GetShape(), oshape = outputTensor.GetShape();
    if (input_names_[0] != "pixels" || out_name_ != "embedding" ||
        inputTensor.GetElementType() != ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT ||
        outputTensor.GetElementType() != ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT || shape.size() != 4 ||
        (shape[0] != 1 && shape[0] != -1) || shape[1] != 3 || shape[2] > 0 || shape[3] > 0 || oshape.size() != 2 ||
        (oshape[0] != 1 && oshape[0] != -1) || oshape[1] != out_dim_)
        throw std::runtime_error("Expected FP32 pixels [B,3,H,W] -> embedding [B,D], batch 1 or dynamic");
    input_name_ptrs_.push_back(input_names_[0].c_str());
    output_name_ptrs_.push_back(out_name_.c_str());
}
cv::Mat TcgCore::normalized_master(const cv::Mat &bgr) const {
    if (bgr.empty() || bgr.type() != CV_8UC3)
        throw std::invalid_argument("Expected nonempty CV_8UC3 BGR crop");
    cv::Mat rgb;
    cv::cvtColor(bgr, rgb, cv::COLOR_BGR2RGB);
    if (!rgb.isContinuous())
        rgb = rgb.clone();
    const auto [h, w] = TcgGeometry::hw(rgb.cols, rgb.rows, S_, min_short_);
    auto pixels = TcgResample::resize8(rgb.ptr<uint8_t>(), rgb.rows, rgb.cols, h, w);
    cv::Mat normalized(h, w, CV_32FC3);
    const float mean[3] = {.485f, .456f, .406f}, sd[3] = {.229f, .224f, .225f};
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
            for (int c = 0; c < 3; ++c)
                normalized.at<cv::Vec3f>(y, x)[c] =
                    (pixels[(size_t(y) * w + x) * 3 + c] / 255.f - mean[c]) / sd[c];
    return normalized;
}
std::vector<float> TcgCore::preprocess(const cv::Mat &bgr, int64_t &gy, int64_t &gx) {
    auto rgb = normalized_master(bgr);
    gy = rgb.rows / 16;
    gx = rgb.cols / 16;
    return chw(rgb);
}
std::vector<float> TcgCore::encode_normalized(const cv::Mat &rgb) {
    auto data = chw(rgb);
    std::array<int64_t, 4> shape{1, 3, rgb.rows, rgb.cols};
    auto memory = Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault);
    auto tensor = Ort::Value::CreateTensor<float>(memory, data.data(), data.size(), shape.data(),
                                                  shape.size());
    std::lock_guard<std::mutex> lock(run_mutex_);
    auto output = session_->Run(Ort::RunOptions{nullptr}, input_name_ptrs_.data(), &tensor, 1,
                                output_name_ptrs_.data(), 1);
    const auto info = output[0].GetTensorTypeAndShapeInfo();
    if (info.GetElementType() != ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT ||
        info.GetShape() != std::vector<int64_t>{1, out_dim_})
        throw std::runtime_error("Unexpected runtime embedding dimensions");
    const float *p = output[0].GetTensorData<float>();
    std::vector<float> result(p, p + out_dim_);
    double norm = 0;
    for (float v : result) {
        if (!std::isfinite(v))
            throw std::runtime_error("Nonfinite embedding");
        norm += double(v) * v;
    }
    norm = std::sqrt(norm);
    if (norm < 1e-8)
        throw std::runtime_error("Zero embedding");
    for (float &v : result)
        v = float(v / norm);
    return result;
}
std::vector<float> TcgCore::embed(const cv::Mat &bgr) {
    return encode_normalized(normalized_master(bgr));
}
std::vector<float> TcgCore::embed_batch(const std::vector<cv::Mat> &images) {
    std::vector<float> result;
    result.reserve(images.size() * size_t(out_dim_));
    for (const auto &image : images) {
        auto v = embed(image);
        result.insert(result.end(), v.begin(), v.end());
    }
    return result;
}
std::vector<float> TcgCore::embed_gallery_regions(const cv::Mat &bgr) {
    const auto full = normalized_master(bgr);
    std::vector<float> result;
    for (auto b : TcgGeometry::windows(full.rows / 16, full.cols / 16, layout_)) {
        auto crop =
            full(cv::Rect(b[2] * 16, b[0] * 16, (b[3] - b[2]) * 16, (b[1] - b[0]) * 16)).clone();
        const auto [h, w] = TcgGeometry::hw(crop.cols, crop.rows, S_, min_short_);
        auto resized = TcgResample::resizeFloat(crop.ptr<float>(), crop.rows, crop.cols, h, w);
        cv::Mat tensor(h, w, CV_32FC3, resized.data());
        auto v = encode_normalized(tensor);
        result.insert(result.end(), v.begin(), v.end());
    }
    return result;
}
void TcgCore::load_index(std::string dir) {
    if (dir.empty()) {
        index_.reset();
        row_to_card_.clear();
        card_ids_.clear();
        slot_of_.clear();
        card_to_rows_.clear();
        rows_per_card_ = 0;
        return;
    }
    const auto md = TcgUtil::json(dir + "/manifest.json");
    if (!md.isObject())
        throw std::runtime_error(
            "Missing/invalid index manifest; rebuild with build_onnx_index.py");
    const auto m = md.object();
    // TODO For now skip model sha check
    // for (auto it = contract_.begin(); it != contract_.end(); ++it)
    //     if (m.value(it.key()) != it.value())
    //         throw std::runtime_error("Index/model preprocessing mismatch: " +
    //                                  it.key().toStdString());
    auto file = TcgUtil::open_binary(dir + "/index.faiss");
    faiss::FileIOReader reader(file.get());
    std::unique_ptr<faiss::Index> index(faiss::read_index(&reader));
    if (!index || index->d != out_dim_ || index->metric_type != faiss::METRIC_INNER_PRODUCT ||
        !index->is_trained)
        throw std::runtime_error("Index dimension/metric/training mismatch");
    const bool flat = dynamic_cast<const faiss::IndexFlatIP *>(index.get()) != nullptr;
    const auto *sq = dynamic_cast<const faiss::IndexScalarQuantizer *>(index.get());
    if (!flat && !(sq && sq->sq.qtype == faiss::ScalarQuantizer::QT_8bit))
        throw std::runtime_error("Only FlatIP and exhaustive SQ8 IP are supported");
    if (m.value("index_type").toString() != (flat ? "flat" : "sq8"))
        throw std::runtime_error("Index type differs from manifest");
    auto mapping = TcgUtil::read_npy_int(dir + "/row2card.npy");
    auto ids = TcgUtil::read_json_string_array(dir + "/id_map.json");
    if (index->ntotal < 1 || uint64_t(index->ntotal) != mapping.size() ||
        index->ntotal != m.value("rows").toDouble() ||
        ids.size() != size_t(m.value("cards").toInt()))
        throw std::runtime_error("Index/map/manifest count mismatch");
    std::unordered_map<std::string, int> cardSlots;
    std::vector<std::vector<int64_t>> rows(ids.size());
    int maximum = 0;
    for (size_t i = 0; i < ids.size(); ++i)
        if (!cardSlots.emplace(ids[i], int(i)).second)
            throw std::runtime_error("Duplicate card IDs");
    for (size_t r = 0; r < mapping.size(); ++r) {
        int c = mapping[r];
        if (c < 0 || c >= int(ids.size()))
            throw std::runtime_error("Invalid row2card slot");
        rows[c].push_back(int64_t(r));
    }
    for (const auto &rs : rows) {
        if (rs.empty())
            throw std::runtime_error("Card ID without vectors");
        if (rs.size() > size_t(std::numeric_limits<int>::max()))
            throw std::runtime_error("Too many rows per card");
        maximum = std::max(maximum, int(rs.size()));
    }

    index_ = std::move(index);
    row_to_card_ = std::move(mapping);
    card_ids_ = std::move(ids);
    slot_of_ = std::move(cardSlots);
    card_to_rows_ = std::move(rows);
    rows_per_card_ = maximum;
}