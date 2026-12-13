#pragma once
#include "tcg_core.h"
#include <QString>
#include <atomic>
#include <functional>
#include <string>
class IndexBuilder {
  public:
    using ProgressFn = std::function<void(const QString &, int, int)>;
    explicit IndexBuilder(TcgCore &core)
        : core_(core)
    {}

    void create_index_batched(const std::string &image_dir, const std::string &save_dir,
                              int batch_size = 32, bool disable_name_check = false,
                              ProgressFn progress = nullptr);
    void requestCancel() { cancelRequested_ = true; }
    void resetCancel() { cancelRequested_ = false; }

  private:
    TcgCore &core_;
    std::atomic<bool> cancelRequested_{false};
};
