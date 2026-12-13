#include "tcg_infer.h"
#include <algorithm>
#include <cmath>
#include <faiss/impl/IDSelector.h>
#include <limits>
#include <stdexcept>
#include <unordered_map>
#include <unordered_set>

std::vector<Candidate> TcgInfer::search(const cv::Mat &crop, int k) {
    return searchRows(crop, k, nullptr);
}
std::vector<Candidate> TcgInfer::searchFiltered(const cv::Mat &crop, int k,
                                                const std::vector<std::string> &codes) {
    std::vector<int> cardSlots;
    std::unordered_set<int> seen;
    for (const auto &code : codes) {
        auto it = core_.slot_of().find(code);
        if (it != core_.slot_of().end() && seen.insert(it->second).second)
            cardSlots.push_back(it->second);
    }
    return searchBySlots(crop, k, cardSlots);
}
std::vector<Candidate> TcgInfer::searchBySlots(const cv::Mat &crop, int k,
                                               const std::vector<int> &cardSlots) {
    if (cardSlots.empty())
        return {};
    return searchRows(crop, k, &cardSlots);
}
std::vector<Candidate> TcgInfer::searchRows(const cv::Mat &crop, int k,
                                            const std::vector<int> *cardSlots) {
    if (k <= 0)
        return {};
    const auto *index = core_.index();
    if (!index)
        throw std::runtime_error("No FAISS index loaded");
    int64_t count = index->ntotal;
    std::vector<uint8_t> bitmap;
    std::unique_ptr<faiss::IDSelectorBitmap> selector;
    faiss::SearchParameters params;
    if (cardSlots) {
        bitmap.assign(size_t((count + 7) / 8), 0);
        count = 0;
        for (int slot : *cardSlots) {
            if (slot < 0 || slot >= int(core_.card_to_rows().size()))
                continue;
            for (int64_t row : core_.card_to_rows()[slot]) {
                const auto mask = uint8_t(1u << (row & 7));
                auto &byte = bitmap[size_t(row >> 3)];
                if (!(byte & mask)) {
                    byte |= mask;
                    ++count;
                }
            }
        }
        if (!count)
            return {};

        selector = std::make_unique<faiss::IDSelectorBitmap>(bitmap.size(), bitmap.data());
        params.sel = selector.get();
    }
    if (!count)
        return {};
    const auto query = core_.embed(crop);
    if (query.size() != size_t(index->d))
        throw std::runtime_error("Query/index dimension mismatch");
    int64_t n = std::min<int64_t>(count, std::max<int64_t>(256, int64_t(k) * 8));
    for (;;) {
        std::vector<float> scores(size_t(n), 0.f);
        std::vector<int64_t> ids(size_t(n), -1);
        index->search(1, query.data(), n, scores.data(), ids.data(), cardSlots ? &params : nullptr);
        auto out = collapseToCandidates(ids.data(), scores.data(), n, k);

        if (n == count || (out.size() >= size_t(k) && out.back().score > scores.back()))
            return out;
        n = std::min(count, n > count / 2 ? count : n * 2);
    }
}
std::vector<Candidate> TcgInfer::collapseToCandidates(const int64_t *ids, const float *scores,
                                                      int64_t n, int k) {
    const auto &mapping = core_.row_to_card();
    const auto &cards = core_.card_ids();
    std::unordered_map<int, float> best;
    for (int64_t i = 0; i < n; ++i) {
        int64_t r = ids[i];
        if (r < 0)
            continue;
        if (uint64_t(r) >= mapping.size() || !std::isfinite(scores[i]))
            throw std::runtime_error("Invalid FAISS result");
        int slot = mapping[size_t(r)];
        auto it = best.find(slot);
        if (it == best.end() || scores[i] > it->second)
            best[slot] = scores[i];
    }
    std::vector<std::pair<int, float>> ranked(best.begin(), best.end());
    std::sort(ranked.begin(), ranked.end(), [](const auto &a, const auto &b) {
        return a.second != b.second ? a.second > b.second : a.first < b.first;
    });
    if (ranked.size() > size_t(k))
        ranked.resize(k);
    std::vector<Candidate> result;
    result.reserve(ranked.size());
    for (const auto &item : ranked)
        result.push_back({cards[size_t(item.first)], item.second, ""});
    return result;
}
