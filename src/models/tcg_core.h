#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "tcg_geometry.h"
#include <QJsonObject>
#include <array>
#include <faiss/Index.h>
#include <memory>
#include <mutex>
#include <onnxruntime_cxx_api.h>
#include <opencv2/core.hpp>
#include <string>
#include <unordered_map>
#include <vector>

class TcgCore {
public:
    TcgCore(const std::string &onnx_path, bool native = true, int img_size = 336,
            bool use_directml = false, int min_short = 32, const std::string &metadata_path = "");
    ~TcgCore() = default;
    int native() const { return native_; }
    int S() const { return S_; }
    int patch() const { return 16; }
    int min_short() const { return min_short_; }
    const auto &input_names() const { return input_names_; }
    const auto &input_name_ptrs() const { return input_name_ptrs_; }
    const auto &output_name_ptrs() const { return output_name_ptrs_; }
    const faiss::Index *index() const { return index_.get(); }
    const auto &row_to_card() const { return row_to_card_; }
    const auto &card_ids() const { return card_ids_; }
    const auto &slot_of() const { return slot_of_; }
    const auto &card_to_rows() const { return card_to_rows_; }
    int out_dim() const { return out_dim_; }

    int rows_per_card() const { return rows_per_card_; }
    const QJsonObject &contract() const { return contract_; }
    void load_index(std::string index_dir);

    std::vector<float> preprocess(const cv::Mat &crop_bgr, int64_t &gy, int64_t &gx);
    std::vector<float> embed(const cv::Mat &crop_bgr);

    std::vector<float> embed_batch(const std::vector<cv::Mat> &crops_bgr);
    std::vector<float> embed_gallery_regions(const cv::Mat &master_bgr);

  private:
    cv::Mat normalized_master(const cv::Mat &bgr) const;
    std::vector<float> encode_normalized(const cv::Mat &rgb);
    bool native_;
    int S_, min_short_, out_dim_ = 0, rows_per_card_ = 0;
    TcgGeometry::Layout layout_;
    QJsonObject contract_;
    Ort::Env env_;
    Ort::SessionOptions so_;
    std::unique_ptr<Ort::Session> session_;
    std::mutex run_mutex_;
    std::vector<std::string> input_names_;
    std::vector<const char *> input_name_ptrs_, output_name_ptrs_;
    std::string out_name_;
    std::unique_ptr<faiss::Index> index_;
    std::vector<int> row_to_card_;
    std::vector<std::string> card_ids_;
    std::unordered_map<std::string, int> slot_of_;
    std::vector<std::vector<int64_t>> card_to_rows_;
};
