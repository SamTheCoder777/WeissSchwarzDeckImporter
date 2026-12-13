#pragma once
#include "tcg_core.h"
struct Candidate {
    std::string card_id;
    float score;
    std::string master_path;
};
class TcgInfer {
  public:
    explicit TcgInfer(TcgCore &core) : core_(core) {}
    std::vector<Candidate> search(const cv::Mat &crop_bgr, int top_k = 15);
    std::vector<Candidate> searchFiltered(const cv::Mat &crop_bgr, int top_k,
                                          const std::vector<std::string> &allowed_codes);

  private:
    std::vector<Candidate> searchBySlots(const cv::Mat &crop_bgr, int top_k,
                                         const std::vector<int> &cardSlots);
    std::vector<Candidate> searchRows(const cv::Mat &crop_bgr, int top_k,
                                      const std::vector<int> *cardSlots);
    std::vector<Candidate> collapseToCandidates(const int64_t *ids, const float *scores, int64_t n,
                                                int top_k);
    TcgCore &core_;
};
