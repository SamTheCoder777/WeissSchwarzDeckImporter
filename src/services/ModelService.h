// services/ModelService.h
#pragma once
#include <QFutureWatcher>
#include <QObject>
#include <atomic>
#include <memory>
#include <mutex>

#include <opencv2/core.hpp>
#include <opencv2/imgproc.hpp>

#include "../models/index_builder.h"
#include "../models/tcg_core.h"
#include "../models/tcg_infer.h"

#include "../retrieval/CardDetector.h"

class ModelService : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(bool loaded READ isLoaded NOTIFY loadedChanged)
    Q_PROPERTY(bool loadingModels READ isLoading NOTIFY busyChanged)
    Q_PROPERTY(bool indexReady READ indexReady NOTIFY indexStateChanged)
    Q_PROPERTY(QString indexWarning READ indexWarning NOTIFY indexStateChanged)

public:
    explicit ModelService(QObject* parent = nullptr);

    ~ModelService() override;
    Q_INVOKABLE bool unload();
    void trackSearchTask(const QFuture<void> &future) { searchTaskWatcher_.setFuture(future); }
    bool indexReady() const { return indexUsable_.load(); }
    QString indexWarning() const { return indexWarning_; }
    void refreshIndexCompatibility();

    TcgCore *tcgCore() const { return tcgCore_.get(); }
    CardDetector* detector()  const { return detector_.get(); }
    bool isLoading() const { return loading_; }
    bool isLoaded() const {return loaded_;}
    bool isSilent() const {return silent_;}
    void setBusy(bool b)
    {
        if (busy_ != b) {
            busy_ = b;
            emit busyChanged();
        }
    }
    bool busy() const { return busy_; }

    void load(const QString &onnx, const QString &yolo, bool native, int imgSize, bool silent);

    void load(bool silent = false); // For when settings already set

    void changeIndex(const QString &indexDir); // Only change the index

    void setIndexDir(QString indexDir) {indexDir_ = indexDir;}
    void setSilent(bool silent) {silent_ = silent;}

    QString getIndexDir() const {return indexDir_;}
    QString indexDirForId(const QString& id);

    // faiss index search
    std::vector<Candidate> search(const cv::Mat &cropBgr, int topK);
    std::vector<Candidate> searchFiltered(const cv::Mat &cropBgr,
                                          int topK,
                                          const std::vector<std::string> &allowedCodes);
    // faiss build index
    Q_INVOKABLE
    void buildIndex(const QString &imageDir, const QString &saveDir, const int batchSize);
    Q_INVOKABLE void cancelIndexBuild();
    QStringList indexSetCodes();
signals:
    void loaded(bool ok, const QString &message);
    void loading(bool finished);
    void statusChanged(const QString& message);
    void busyChanged();
    void loadedChanged();
    void identifierUpgradeRequired(const QString &message);
    void indexChangeFinished(const QString &directory, bool ok, const QString &message);
    void indexStateChanged();

    // faiss build index
    void indexLog(const QString &line);
    void indexProgress(int done, int total);
    void indexBuildFinished(bool ok);

private:
    // Faiss card model
    std::unique_ptr<TcgCore> tcgCore_;
    std::unique_ptr<IndexBuilder> indexBuilder_;
    std::unique_ptr<TcgInfer> tcgInfer_;

    std::unique_ptr<CardDetector> detector_;

    struct LoadResult
    {
        std::unique_ptr<TcgCore> core;
        std::unique_ptr<CardDetector> detector;
        QString error, indexError, indexDirectory;
    };
    QFutureWatcher<std::shared_ptr<LoadResult>> coreLoadWatcher_;
    QFutureWatcher<QString> coreIndexChangeWatcher_;
    QString pendingIndexDir_;
    QString indexWarning_;
    std::atomic<bool> indexUsable_{false};

    QFutureWatcher<bool> builderWatcher_;
    QFutureWatcher<void> searchTaskWatcher_;
    QFutureWatcher<TcgInfer *> inferWatcher_;

    std::mutex onnxMutex_;

    QString onnx_;
    QString indexDir_;
    QString pendingYolo_;
    bool loading_ = false, silent_ = false;
    bool loaded_ = false;
    std::atomic<bool> busy_{false};

    bool rejectingIdentifier_ = false;

    void setLoadingState(bool value);
    void setIndexState(bool ready, const QString &warning);
    void releaseModels();
};