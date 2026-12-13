#include "ModelService.h"

#include <QDir>
#include <QMessageBox>
#include <QScopedValueRollback>
#include <QStandardPaths>
#include <QtConcurrent>
#include <stdexcept>

#include "../core/Config.h"
#include "../core/IdentifierModelPolicy.h"
#include "../index/IndexInstallPolicy.h"

QStringList ModelService::indexSetCodes()
{
    std::unique_lock<std::mutex> lock(onnxMutex_, std::try_to_lock);
    if (!lock.owns_lock() || !tcgCore_)
        return {};

    QSet<QString> sets;
    for (const std::string &id : tcgCore_->card_ids()) {
        const QString code = QString::fromStdString(id);
        const int slash = code.indexOf('/');
        if (slash > 0)
            sets.insert(code.left(slash).toUpper());
    }
    QStringList out(sets.begin(), sets.end());
    out.sort();
    return out;
}

ModelService::ModelService(QObject *parent)
    : QObject(parent)
{
    connect(&coreLoadWatcher_, &QFutureWatcher<std::shared_ptr<LoadResult>>::finished, this, [this] {
        const auto result = coreLoadWatcher_.result();
        if (!result->error.isEmpty()) {
            setLoadingState(false);
            emit statusChanged(result->error);
            emit loaded(false, result->error);
            return;
        }

        if (result->indexError.isEmpty())
            result->indexError = IndexInstallPolicy::problem(result->indexDirectory);
        {
            std::lock_guard<std::mutex> lock(onnxMutex_);
            releaseModels();
            tcgCore_ = std::move(result->core);
            detector_ = std::move(result->detector);
            tcgInfer_ = std::make_unique<TcgInfer>(*tcgCore_);
            indexBuilder_ = std::make_unique<IndexBuilder>(*tcgCore_);
            indexDir_ = result->indexDirectory;
            indexUsable_ = tcgCore_->index() != nullptr && result->indexError.isEmpty();
        }
        Config::instance().setCurModelPath(onnx_);
        Config::instance().setCurYoloModelPath(pendingYolo_);
        if (!loaded_) {
            loaded_ = true;
            emit loadedChanged();
        }
        setIndexState(indexUsable_, result->indexError);
        setLoadingState(false);
        emit statusChanged(indexReady() ? QStringLiteral("Model + index loaded OK.")
                                        : QStringLiteral("Models loaded. ") + result->indexError);
        if (indexReady())
            emit indexChangeFinished(indexDir_, true, {});
        emit loaded(true, result->indexError);
    });

    connect(&coreIndexChangeWatcher_, &QFutureWatcher<QString>::finished, this, [this] {
        const QString directory = pendingIndexDir_;
        pendingIndexDir_.clear();
        const QString error = coreIndexChangeWatcher_.result();
        if (error.isEmpty()) {
            indexDir_ = directory;
            setIndexState(true, {});
            setLoadingState(false);
            emit statusChanged("Index successfully switched.");
            emit indexChangeFinished(directory, true, {});
        } else {
            setLoadingState(false);
            emit statusChanged("Error switching index: " + error);
            emit indexChangeFinished(directory, false, error);
        }
    });

    // Model index build watcher
    connect(&builderWatcher_, &QFutureWatcher<bool>::finished, this, [this] {
        const bool ok = builderWatcher_.result();
        setBusy(false);
        emit indexBuildFinished(ok);
    });
}

void ModelService::load(
    const QString &onnx, const QString &yolo, bool native, int imgSize, bool silent)
{
    if (loading_ || busy_)
        return;

    if (!onnx.isEmpty() && !IdentifierModelPolicy::isV2(onnx)) {
        if (rejectingIdentifier_)
            return;

        const QScopedValueRollback<bool> rejecting(rejectingIdentifier_, true);
        const QString message = IdentifierModelPolicy::upgradeMessage();

        emit statusChanged(message);
        emit identifierUpgradeRequired(message);
        emit loaded(false, message);
        return;
    }

    if (yolo.isEmpty() || onnx.isEmpty())
        return;

    const bool acceleration = Config::instance().getUseAcceleration();
    const QString directory = indexDir_.isEmpty()
                                  ? indexDirForId(Config::instance().getCurIndexId())
                                  : indexDir_;
    const QString indexError = IndexInstallPolicy::problem(directory);
    {
        std::unique_lock<std::mutex> lock(onnxMutex_, std::try_to_lock);
        if (!lock.owns_lock()) {
            emit statusChanged("Finish the current model operation first.");
            return;
        }
        releaseModels();
    }
    if (loaded_) {
        loaded_ = false;
        emit loadedChanged();
    }
    onnx_ = onnx;
    pendingYolo_ = yolo;
    silent_ = silent;
    setIndexState(false, indexError);
    setLoadingState(true);
    emit statusChanged("Loading models, please wait…");

    coreLoadWatcher_.setFuture(
        QtConcurrent::run([onnx, yolo, native, imgSize, acceleration, directory, indexError] {
            auto result = std::make_shared<LoadResult>();
            result->indexDirectory = directory;
            result->indexError = indexError;
            try {
                result->core = std::make_unique<TcgCore>(onnx.toStdString(),
                                                         native,
                                                         imgSize,
                                                         acceleration);
                result->detector = std::make_unique<CardDetector>(yolo.toStdString());
                if (indexError.isEmpty()) {
                    try {
                        result->core->load_index(directory.toStdString());
                    } catch (const std::exception &e) {
                        result->indexError = QString::fromUtf8(e.what());
                    }
                }
            } catch (const std::exception &e) {
                result->error = QStringLiteral("Model load failed: %1")
                                    .arg(QString::fromUtf8(e.what()));
                result->detector.reset();
                result->core.reset();
            } catch (...) {
                result->error = QStringLiteral("Model load failed: unknown error.");
                result->detector.reset();
                result->core.reset();
            }
            return result;
        }));
}

void ModelService::load(bool silent)
{
    Config &c = Config::instance();
    load(c.getCurModelPath(),
         c.getCurYoloModelPath(),
         c.getModelNative(),
         c.getModelImgSize(),
         silent);
}

void ModelService::changeIndex(const QString &directory)
{
    if (loading_ || busy_) {
        emit indexChangeFinished(directory, false, "Finish the current model operation first.");
        return;
    }
    const QString problem = IndexInstallPolicy::problem(directory);
    if (!problem.isEmpty()) {
        emit indexChangeFinished(directory, false, problem);
        return;
    }
    if (!loaded_ || !tcgCore_) {
        indexDir_ = directory;
        setIndexState(false, {});
        emit indexChangeFinished(directory, true, "Index selected; models are unloaded.");
        return;
    }
    pendingIndexDir_ = directory;
    setLoadingState(true);
    emit statusChanged("Switching index, please wait…");
    coreIndexChangeWatcher_.setFuture(QtConcurrent::run([this, directory]() -> QString {
        std::lock_guard<std::mutex> lock(onnxMutex_);
        try {
            tcgCore_->load_index(directory.toStdString());
            return {};
        } catch (const std::exception &e) {
            return QString::fromUtf8(e.what());
        } catch (...) {
            return QStringLiteral("Unknown index load error.");
        }
    }));
}

void ModelService::setLoadingState(bool value)
{
    loading_ = value;
    emit busyChanged();
}

void ModelService::setIndexState(bool ready, const QString &warning)
{
    indexUsable_ = ready;
    indexWarning_ = warning;
    emit indexStateChanged();
}

void ModelService::releaseModels()
{
    indexUsable_ = false;
    indexBuilder_.reset();
    tcgInfer_.reset();
    detector_.reset();
    tcgCore_.reset();
}

ModelService::~ModelService()
{
    if (indexBuilder_)
        indexBuilder_->requestCancel();
    coreLoadWatcher_.waitForFinished();
    coreIndexChangeWatcher_.waitForFinished();
    builderWatcher_.waitForFinished();
    searchTaskWatcher_.waitForFinished();
    inferWatcher_.waitForFinished();
    std::lock_guard<std::mutex> lock(onnxMutex_);
    releaseModels();
}

bool ModelService::unload()
{
    if (loading_ || busy_) {
        emit statusChanged("Finish the current model operation before unloading.");
        return false;
    }
    {
        std::unique_lock<std::mutex> lock(onnxMutex_, std::try_to_lock);
        if (!lock.owns_lock()) {
            emit statusChanged("Recognition is running. Try unloading again when it finishes.");
            return false;
        }
        releaseModels();
    }
    if (loaded_) {
        loaded_ = false;
        emit loadedChanged();
    }
    setIndexState(false, {});
    emit statusChanged("Models unloaded. Saved model paths have been kept.");
    return true;
}

void ModelService::refreshIndexCompatibility()
{
    if (loading_ || indexDir_.isEmpty())
        return;
    const QString problem = IndexInstallPolicy::problem(indexDir_);

    if (!problem.isEmpty())
        setIndexState(false, problem);
    else if (!indexReady())
        setIndexState(false,
                      loaded_
                          ? QStringLiteral("Package checks passed. Click Use to load this index.")
                          : QString());
}

QString ModelService::indexDirForId(const QString &id)
{
    if (id.isEmpty())
        return {};
    const QString root = Config::instance().getIndexInstallPath();

    QFile f(root + "/custom_indexes.json");
    if (f.open(QIODevice::ReadOnly) && QJsonDocument::fromJson(f.readAll()).object().contains(id))
        return root + "/" + id;

    const bool en = Config::instance().getCurDetectLocaleMode() == Config::DetectLocaleMode::EN;
    return root + "/" + (en ? "EN_" + id : id);
}

std::vector<Candidate> ModelService::search(const cv::Mat &cropBgr, int topK)
{
    std::lock_guard<std::mutex> lock(onnxMutex_);
    if (!tcgInfer_ || !tcgCore_ || !tcgCore_->index() || !indexUsable_)
        throw std::runtime_error("Choose or update a compatible V2 index before searching.");
    return tcgInfer_->search(cropBgr, topK);
}

std::vector<Candidate> ModelService::searchFiltered(const cv::Mat &cropBgr,
                                                    int topK,
                                                    const std::vector<std::string> &allowedCodes)
{
    std::lock_guard<std::mutex> lock(onnxMutex_);
    if (!tcgInfer_ || !tcgCore_ || !tcgCore_->index() || !indexUsable_)
        throw std::runtime_error("Choose or update a compatible V2 index before searching.");
    return tcgInfer_->searchFiltered(cropBgr, topK, allowedCodes);
}

void ModelService::buildIndex(const QString &imageDir, const QString &saveDir, int batchSize)
{
    if (busy_ || loading_ || !loaded_ || !indexBuilder_) {
        emit indexLog("Busy — can't build index right now.");
        return;
    }

    setBusy(true);
    indexBuilder_->resetCancel();
    emit indexLog("Starting index build…");

    QFuture<bool> fut = QtConcurrent::run([this, imageDir, saveDir, batchSize]() -> bool {
        std::unique_lock<std::mutex> lock(onnxMutex_, std::try_to_lock);
        if (!lock.owns_lock()) {
            emit indexLog("Busy searching — try building the index in a moment.");
            return false;
        }
        try {
            indexBuilder_->create_index_batched(imageDir.toStdString(),
                                                saveDir.toStdString(),
                                                batchSize,
                                                Config::instance().getDisableNameCheck(),
                                                [this](const QString &msg, int done, int total) {
                                                    emit indexLog(msg);
                                                    emit indexProgress(done, total);
                                                });
        } catch (const std::exception &e) {
            emit indexLog(QString("Error: %1").arg(e.what()));
            return false;
        }
        return true;
    });
    builderWatcher_.setFuture(fut);
}

void ModelService::cancelIndexBuild()
{
    if (indexBuilder_)
        indexBuilder_->requestCancel();
    emit indexLog("Cancelling after current batch…");
}
