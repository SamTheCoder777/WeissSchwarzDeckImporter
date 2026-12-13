#include "DetectionPage.h"

#include <QApplication>
#include <QDateTime>
#include <QDesktopServices>
#include <QImageReader>
#include <QMessageBox>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickWidget>
#include <QScopedValueRollback>
#include <QShortcut>
#include <QTimer>
#include <QUrl>
#include <QtConcurrent>
#include <QtWidgets>
#include <exception>
#include <opencv2/imgcodecs.hpp>
#include <opencv2/imgproc.hpp>

#include "../core/Config.h"
#include "../core/WeissSim.h"
#include "../database/DatabaseUtil.h"
#include "../images/CardImageProvider.h"
#include "../index/IndexCatalog.h"
#include "../services/ModelService.h"
#include "../viewmodels/Models.h"
#include "../viewmodels/UiBridge.h"
#include "CompareDialog.h"
#include "ImageCanvas.h"

static QImage matToQImage(const cv::Mat& bgr) {
    cv::Mat rgb;
    cv::cvtColor(bgr, rgb, cv::COLOR_BGR2RGB);
    return QImage(rgb.data, rgb.cols, rgb.rows, (int)rgb.step,
                  QImage::Format_RGB888).copy();
}

int DetectionPage::canvasIndexFor(int selIdx) const
{
    if (selIdx < 0 || selIdx >= sel_.size())
        return -1;
    const int id = sel_[selIdx].id;
    for (int i = 0; i < canvas_->selectionCount(); ++i)
        if (canvas_->selectionId(i) == id)
            return i;
    return -1;
}

cv::Mat qImageToBgrMat(const QImage &imgIn)
{
    QImage img = imgIn.convertToFormat(QImage::Format_RGB888);
    cv::Mat rgb(img.height(), img.width(), CV_8UC3,
                const_cast<uchar*>(img.bits()), img.bytesPerLine());
    cv::Mat bgr;
    cv::cvtColor(rgb, bgr, cv::COLOR_RGB2BGR);
    return bgr.clone();
}

DetectionPage::DetectionPage(ModelService *models,
                             DatabaseUtil *dbUtil,
                             SelectionModel *selModel,
                             UiBridge *bridge,
                             IndexCatalog *catalog,
                             QSortFilterProxyModel *installedProxy,
                             QWidget *parent)
    : QWidget(parent)
    , models_(models)
    , dbUtil_(dbUtil)
    , selModel_(selModel)
    , bridge_(bridge)
    , catalog_(catalog)
    , installedProxy_(installedProxy)
{
    buildUi();

    bridge_->setSetCodesProvider([this] { return models_->indexSetCodes(); });

    connect(models_, &ModelService::loaded, this, [this](bool ok, const QString &) {
        onModelLoaded(ok);

        if (pendingImage_.isNull())
            return;

        if (!ok) {
            pendingImage_ = QImage();
            pendingImagePath_.clear();
            return;
        }

        QTimer::singleShot(0, this, [this] { finishPendingImage(); });
    });

    connect(models_, &ModelService::loadedChanged, this, [this] { pushStateToQml(); });
    connect(models_, &ModelService::indexStateChanged, this, [this] { pushStateToQml(); });

    candModel_->setDatabaseUtil(dbUtil_);

    QShortcut *pasteShortcut = new QShortcut(QKeySequence::Paste, this);
    connect(pasteShortcut, &QShortcut::activated, this, [this] {
        const QImage pasted = handlePasteImage();
        if (!pasted.isNull())
            requestImage(pasted);
    });
}

void DetectionPage::requestImage(const QImage &image, const QString &path)
{
    if (image.isNull())
        return;
    if (detecting_) {
        QMessageBox::information(this, "Please wait", "Detection is running.");
        return;
    }
    if (!pendingImage_.isNull()) {
        QMessageBox::information(this,
                                 "Please wait",
                                 "An image is already waiting for the models to load.");
        return;
    }

    pendingImage_ = image;
    pendingImagePath_ = path;

    if (models_->isLoading())
        return;

    if (models_->tcgCore()) {
        finishPendingImage();
        return;
    }

    if (Config::instance().getCurModelPath().isEmpty()
        || Config::instance().getCurYoloModelPath().isEmpty()) {
        pendingImage_ = QImage();
        pendingImagePath_.clear();
        QMessageBox::information(this,
                                 "Model paths required",
                                 "Set both model paths in Settings first.");
        return;
    }

    try {
        models_->load(true);
    } catch (const std::exception &error) {
        pendingImage_ = QImage();
        pendingImagePath_.clear();
        QMessageBox::critical(this, "Model loading failed", QString::fromUtf8(error.what()));
    } catch (...) {
        pendingImage_ = QImage();
        pendingImagePath_.clear();
        QMessageBox::critical(this, "Model loading failed", "The models could not be loaded.");
    }
}

void DetectionPage::finishPendingImage()
{
    if (pendingImage_.isNull())
        return;

    if (models_->isLoading())
        return;

    const QImage image = pendingImage_;
    const QString path = pendingImagePath_;
    pendingImage_ = QImage();
    pendingImagePath_.clear();

    if (!models_->tcgCore() || detecting_) {
        QMessageBox::information(this,
                                 "Image not opened",
                                 "The models are unavailable or detection is running. Try again.");
        return;
    }

    const QImage rgb = image.convertToFormat(QImage::Format_RGB888);
    if (rgb.isNull()) {
        QMessageBox::warning(this, "Error", "Unsupported image format.");
        return;
    }

    cv::Mat mat(rgb.height(),
                rgb.width(),
                CV_8UC3,
                const_cast<uchar *>(rgb.constBits()),
                rgb.bytesPerLine());
    cv::cvtColor(mat, sourceBgr_, cv::COLOR_RGB2BGR);
    if (sourceBgr_.empty()) {
        QMessageBox::warning(this, "Error", "Could not read image.");
        return;
    }

    sourcePath_ = path;
    canvas_->setImage(matToQImage(sourceBgr_));
    autoDets_.clear();
    if (models_->detector()) {
        QApplication::setOverrideCursor(Qt::WaitCursor);
        try {
            autoDets_ = models_->detector()->detect(sourceBgr_);
        } catch (...) {
        }
        QApplication::restoreOverrideCursor();
    }
    sel_.clear();
    currentSel_ = -1;
    candModel_->clear();
    pushStateToQml();
}

void DetectionPage::openOfficialCard(const QString &cardCode)
{
    if (!dbUtil_)
        return;

    const QUrl url(dbUtil_->officialCardPageUrl(cardCode));

    if (!url.isValid() || url.host().isEmpty()
        || (url.scheme() != QStringLiteral("https") && url.scheme() != QStringLiteral("http"))) {
        QMessageBox::warning(this,
                             "Official card page",
                             "No valid official page URL is available for this card.");
        return;
    }

    if (!QDesktopServices::openUrl(url)) {
        QMessageBox::warning(this, "Official card page", "Could not open your web browser.");
    }
}

void DetectionPage::onModelLoaded(bool) {
    pushStateToQml();     // refresh "model ready" state in the panel
}


QImage DetectionPage::handlePasteImage()
{
    QClipboard *clipboard = QGuiApplication::clipboard();
    const QMimeData *mimeData = clipboard->mimeData();

    QImage image;

    if (mimeData->hasImage()) {
        image = qvariant_cast<QImage>(mimeData->imageData());
    }
    else if (mimeData->hasUrls()) {
        QList<QUrl> urls = mimeData->urls();
        if (!urls.isEmpty() && urls.first().isLocalFile())
            image = QImage(urls.first().toLocalFile());
    }

    return image;
}

void DetectionPage::buildUi() {
    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);

    auto* bar = new QHBoxLayout;
    bar->setContentsMargins(8, 8, 8, 0);
    auto* openBtn = new QPushButton("Open image");
    openBtn->setIcon(QIcon(":/icon/file_open.svg"));
    rectBtn_ = new QPushButton("Rectangle");
    rectBtn_->setIcon(QIcon(":/icon/rectangle.svg"));
    polyBtn_ = new QPushButton("Polygon");
    polyBtn_->setIcon(QIcon(":/icon/polyline.svg"));
    handBtn_ = new QPushButton("Hand");
    handBtn_->setIcon(QIcon(":/icon/pan_tool.svg"));
    auto *undoBtn = new QPushButton("Undo");
    undoBtn->setIcon(QIcon(":/icon/undo.svg"));
    auto* clrBtn  = new QPushButton("Clear");
    clrBtn->setIcon(QIcon(":/icon/clear.svg"));
    clrBtn->setObjectName("actionError");
    auto* detBtn  = new QPushButton("Detect");
    detBtn->setIcon(QIcon(":/icon/search.svg"));
    detBtn->setObjectName("actionAccent");
    autoBtn_ = new QPushButton("Auto Detect");
    autoBtn_->setIcon(QIcon(":/icon/wand.svg"));

    connect(autoBtn_, &QPushButton::clicked, this, [this](bool on){
        autoDetectMode_ = on;
        if (on) {
            rectBtn_->setChecked(false);
            polyBtn_->setChecked(false);
            handBtn_->setChecked(false);
            canvas_->setMode(ImageCanvas::ClickOnly);
        } else {
            // fell back to a drawing tool
            rectBtn_->setChecked(true);
            canvas_->setMode(ImageCanvas::Rectangle);
        }
    });

    rectBtn_->setCheckable(true);
    polyBtn_->setCheckable(true);
    rectBtn_->setChecked(true);
    autoBtn_->setCheckable(true);
    handBtn_->setCheckable(true);
    for (auto *b : {openBtn, autoBtn_, rectBtn_, polyBtn_, handBtn_, undoBtn, clrBtn, detBtn})
        bar->addWidget(b);
    bar->addStretch();
    outer->addLayout(bar);

    auto* split = new QSplitter(Qt::Horizontal);
    canvas_ = new ImageCanvas;
    split->addWidget(canvas_);

    connect(canvas_, &ImageCanvas::canvasClickedImagePoint,
            this, &DetectionPage::onCanvasClickedImagePoint);

    // QML panel
    candModel_    = new CandidateModel(this);
    cropProvider_ = new CropImageProvider;      // engine takes ownership below
    candModel_->setDatabaseUtil(dbUtil_);

    installedSearchProxy_ = new QSortFilterProxyModel(this);
    installedSearchProxy_->setSourceModel(installedProxy_);
    installedSearchProxy_->setFilterRole(IndexCatalog::NameRole);
    installedSearchProxy_->setFilterCaseSensitivity(Qt::CaseInsensitive);
    installedSearchProxy_->setDynamicSortFilter(true);

    auto* qmlPanel = new QQuickWidget;
    qmlPanel->setObjectName(QStringLiteral("detectionResultsPanel"));
    qmlPanel->engine()->addImageProvider("crop", cropProvider_);
    qmlPanel->engine()->addImageProvider("cardcache", new CardImageProvider(dbUtil_));
    qmlPanel->rootContext()->setContextProperty("cardDatabase", dbUtil_);
    qmlPanel->rootContext()->setContextProperty("cardPageBrowser", this);
    qmlPanel->rootContext()->setContextProperty("bridge",   bridge_);
    qmlPanel->rootContext()->setContextProperty("candModel", candModel_);
    qmlPanel->rootContext()->setContextProperty("selModel",  selModel_);
    qmlPanel->rootContext()->setContextProperty("catalog", catalog_);
    qmlPanel->rootContext()->setContextProperty("installedIndexes", installedSearchProxy_);
    qmlPanel->setResizeMode(QQuickWidget::SizeRootObjectToView);
    qmlPanel->setSource(QUrl("qrc:/qml/ResultsPanel.qml"));
    qmlPanel->setMinimumWidth(470);
    split->addWidget(qmlPanel);
    split->setStretchFactor(0, 3);
    split->setStretchFactor(1, 2);
    outer->addWidget(split, 1);

    connect(openBtn, &QPushButton::clicked, this, &DetectionPage::openImage);
    connect(rectBtn_, &QPushButton::clicked, this, [this] {
        canvas_->setMode(ImageCanvas::Rectangle);
        rectBtn_->setChecked(true); polyBtn_->setChecked(false);
        autoDetectMode_ = false;
        autoBtn_->setChecked(false);
        handBtn_->setChecked(false);
    });
    connect(polyBtn_, &QPushButton::clicked, this, [this] {
        canvas_->setMode(ImageCanvas::Polygon);
        polyBtn_->setChecked(true); rectBtn_->setChecked(false);
        autoDetectMode_ = false;
        autoBtn_->setChecked(false);
        handBtn_->setChecked(false);
    });
    connect(handBtn_, &QPushButton::clicked, this, [this] {
        canvas_->setMode(ImageCanvas::Hand);
        handBtn_->setChecked(true);
        rectBtn_->setChecked(false);
        autoDetectMode_ = false;
        autoBtn_->setChecked(false);
        polyBtn_->setChecked(false);
    });
    connect(undoBtn, &QPushButton::clicked, this, [this] { canvas_->undo(); });
    connect(clrBtn, &QPushButton::clicked, this, [this] {
        QMessageBox::StandardButton reply;
        reply = QMessageBox::question(this,
                                      "Clear All Selections",
                                      "Are you sure? You cannot undo this action.",
                                      QMessageBox::Yes | QMessageBox::No);
        if (reply == QMessageBox::Yes) {
            canvas_->clearSelections();
        }
    });
    connect(detBtn,  &QPushButton::clicked, this, &DetectionPage::runDetection);

    connect(canvas_, &ImageCanvas::selectionsChanged, this, [this] {
        syncSelections();
        sortSelectionsByPosition();
        pushStateToQml();
    });
    connect(canvas_, &ImageCanvas::selectionClicked, this, [this](int canvasIdx) {
        int id = canvas_->selectionId(canvasIdx);
        for (int j = 0; j < sel_.size(); ++j)
            if (sel_[j].id == id) {
                showSelectionResults(j);
                return;
            }
    });
    connect(canvas_, &ImageCanvas::selectionGeometryChanged, this, [this](int canvasIdx) {
        int id = canvas_->selectionId(canvasIdx);
        int selIdx = -1;
        for (int j = 0; j < sel_.size(); ++j)
            if (sel_[j].id == id) {
                selIdx = j;
                break;
            }
        if (selIdx < 0)
            return;
        sel_[selIdx].cands.clear();
        sel_[selIdx].confirmed = false;
        sel_[selIdx].cardId.clear();
        canvas_->setSelectionState(canvasIdx, false, QString());
        if (selIdx == currentSel_)
            showSelectionResults(selIdx);
        else
            pushStateToQml();
    });

    connect(bridge_, &UiBridge::selectCardRequested, this, &DetectionPage::showSelectionResults);
    connect(bridge_, &UiBridge::rotateCardRequested, this, &DetectionPage::rotateSelectionImage);
    connect(bridge_, &UiBridge::confirmRequested,    this, &DetectionPage::confirmCandidate);
    connect(bridge_, &UiBridge::confirmCodeRequested, this, &DetectionPage::confirmCandidateCode);
    connect(bridge_, &UiBridge::exportRequested, this, &DetectionPage::exportDeck);
    connect(bridge_, &UiBridge::simulatorExportRequested, this, [this] {
        exportDeckImpl(true);
    });
    connect(bridge_, &UiBridge::detectedPngRequested, this, [this] {
        exportDeckImpl(false, true);
    });
    connect(bridge_, &UiBridge::detectRequested,     this, &DetectionPage::runDetection);
    connect(bridge_, &UiBridge::quantityRequested, this, [this](int q) {
        if (currentSel_ < 0 || currentSel_ >= sel_.size())
            return;
        if (!sel_[currentSel_].confirmed)
            return;

        const int copies = qBound(1, q, 999);
        sel_[currentSel_].qty = copies;
        const int canvasIndex = canvasIndexFor(currentSel_);
        if (canvasIndex >= 0) {
            canvas_->setSelectionState(canvasIndex,
                                       true,
                                       QString("%1 x%2")
                                           .arg(QString::fromStdString(sel_[currentSel_].cardId))
                                           .arg(copies));
        }
        pushStateToQml();
    });
    connect(bridge_, &UiBridge::openCompareRequested, this, &DetectionPage::openCompareDialog);
    connect(bridge_, &UiBridge::searchFilteredRequested, this, &DetectionPage::runFilteredSearch);
    connect(bridge_, &UiBridge::clearFilterRequested, this, &DetectionPage::clearFilteredSearch);

    // arrows cycle cards; space opens compare
    auto *nextSc = new QShortcut(this);
    nextSc->setKeys({QKeySequence(Qt::Key_Right), QKeySequence(Qt::Key_D)});

    connect(nextSc, &QShortcut::activated, this, [this] {
        if (sel_.isEmpty())
            return;

        int n = (currentSel_ < 0) ? 0 : (currentSel_ + 1) % sel_.size();

        showSelectionResults(n);
    });

    auto *prevSc = new QShortcut(this);
    prevSc->setKeys({QKeySequence(Qt::Key_Left), QKeySequence(Qt::Key_A)});

    connect(prevSc, &QShortcut::activated, this, [this] {
        if (sel_.isEmpty())
            return;

        int n = (currentSel_ <= 0) ? sel_.size() - 1 : currentSel_ - 1;

        showSelectionResults(n);
    });
    auto* cmpSc = new QShortcut(QKeySequence(Qt::Key_Space), this);
    connect(cmpSc, &QShortcut::activated, this, &DetectionPage::openCompareDialog);
}

void DetectionPage::forceHandTool()
{
    canvas_->setMode(ImageCanvas::Hand);
    if (rectBtn_)
        rectBtn_->setChecked(false);
    if (polyBtn_) polyBtn_->setChecked(false);
    if (autoBtn_) autoBtn_->setChecked(false);
    if (handBtn_)
        handBtn_->setChecked(true);
    autoDetectMode_ = false;
}

void DetectionPage::onCanvasClickedImagePoint(const QPointF& imgPt) {
    if (!autoDetectMode_ || autoDets_.empty()) return;

    cv::Point2f click((float)imgPt.x(), (float)imgPt.y());
    int best = -1;
    for (int i = 0; i < (int)autoDets_.size(); ++i) {
        const auto& poly = autoDets_[i].polygon;
        std::vector<cv::Point2f> cvpoly(poly.begin(), poly.end());
        if (cvpoly.size() >= 3 &&
            cv::pointPolygonTest(cvpoly, click, false) >= 0) { best = i; break; }
    }
    if (best < 0) {
        double bd = 1e18;
        for (int i = 0; i < (int)autoDets_.size(); ++i) {
            double dx = autoDets_[i].centroid.x - click.x;
            double dy = autoDets_[i].centroid.y - click.y;
            double d = dx*dx + dy*dy;
            if (d < bd) { bd = d; best = i; }
        }
        if (best >= 0) {
            double diag = std::hypot(sourceBgr_.cols, sourceBgr_.rows);
            if (std::sqrt(bd) > diag * 0.08) best = -1;
        }
    }
    if (best < 0) return;

    QPolygonF poly;
    for (const auto &p : autoDets_[best].polygon)
        poly << QPointF(p.x, p.y);

    for (int i = 0; i < canvas_->selectionCount(); ++i) {
        QPolygonF ex = canvas_->selection(i);
        if (ex.containsPoint(QPointF(autoDets_[best].centroid.x, autoDets_[best].centroid.y),
                             Qt::OddEvenFill)) {
            int id = canvas_->selectionId(i);
            for (int j = 0; j < sel_.size(); ++j)
                if (sel_[j].id == id) {
                    showSelectionResults(j);
                    break;
                }
            return;
        }
    }

    canvas_->addQuadSelection(poly);
    pushStateToQml();
}

void DetectionPage::detectCards() {
    if (!models_->detector()) {
        QMessageBox::information(this, "No detector",
                                 "Set the YOLO detector .onnx in Settings and press Load.");
        return;
    }
    if (sourceBgr_.empty()) {
        QMessageBox::information(this, "No image", "Open an image first.");
        return;
    }
    QApplication::setOverrideCursor(Qt::WaitCursor);
    std::vector<CardDetection> dets = models_->detector()->detect(sourceBgr_);
    QApplication::restoreOverrideCursor();

    for (const auto& d : dets) {
        QPolygonF poly;
        for (const auto& p : d.quad) poly << QPointF(p.x, p.y);
        canvas_->addQuadSelection(poly);
    }
    pushStateToQml();
}

void DetectionPage::openCompareDialog()
{
    openCompareAt(-1);
}

void DetectionPage::openCompareAt(int candidateIndex)
{
    if (compareOpen_ || detecting_ || models_->isLoading())
        return;
    const QScopedValueRollback<bool> opening(compareOpen_, true);

    if (currentSel_ < 0 || currentSel_ >= sel_.size())
        return;

    const auto &cands = sel_[currentSel_].cands;
    if (cands.empty())
        return;

    int start = 0;

    if (candidateIndex >= 0) {
        if (candidateIndex >= static_cast<int>(cands.size()))
            return;

        start = candidateIndex;
    } else if (!sel_[currentSel_].cardId.empty()) {
        for (int i = 0; i < static_cast<int>(cands.size()); ++i) {
            if (cands[i].card_id == sel_[currentSel_].cardId) {
                start = i;
                break;
            }
        }
    }

    const cv::Mat crop = cropForSelection(canvasIndexFor(currentSel_));
    const QImage cropImage = crop.empty() ? QImage() : matToQImage(crop);

    QSqlDatabase db;

    CompareDialog dialog(cropImage, cands, start, db, dbUtil_, this);
    auto *resultsPanel = findChild<QQuickWidget *>(QStringLiteral("detectionResultsPanel"));
    const bool restoreUpdates = resultsPanel && resultsPanel->updatesEnabled();

    if (restoreUpdates)
        resultsPanel->setUpdatesEnabled(false);

    const int result = dialog.exec();

    if (restoreUpdates)
        resultsPanel->setUpdatesEnabled(true);

    if (result == QDialog::Accepted) {
        const int confirmedIndex = dialog.confirmedIndex();

        if (confirmedIndex >= 0)
            confirmCandidate(confirmedIndex);
    }
}

void DetectionPage::syncSelections() {
    int curId = (currentSel_ >= 0 && currentSel_ < sel_.size()) ? sel_[currentSel_].id : -1;

    QVector<SelState> next;
    next.reserve(canvas_->selectionCount());
    for (int i = 0; i < canvas_->selectionCount(); ++i) {
        int id = canvas_->selectionId(i);
        int found = -1;
        for (int j = 0; j < sel_.size(); ++j) if (sel_[j].id == id) { found = j; break; }
        if (found >= 0) next.push_back(sel_[found]);
        else { SelState s; s.id = id; next.push_back(s); }
    }
    sel_ = next;

    currentSel_ = -1;
    if (curId >= 0)
        for (int i = 0; i < sel_.size(); ++i)
            if (sel_[i].id == curId) { currentSel_ = i; break; }

    if (currentSel_ < 0) {
        candModel_->clear();
        cropProvider_->setImage(QImage());
        bridge_->bumpCrop();
    }
}

void DetectionPage::sortSelectionsByPosition() {
    if (detecting_)
        return;

    int n = canvas_->selectionCount();
    if (n < 2 || sourceBgr_.empty()) return;

    auto centroid = [&](int i) {
        QPolygonF p = canvas_->selection(i);
        QPointF c;
        for (const QPointF& q : p) c += q;
        return c / p.size();
    };

    struct Item { int idx; double x, y; };
    std::vector<Item> items;
    items.reserve(n);
    for (int i = 0; i < n; ++i) {
        QPointF c = centroid(i);
        items.push_back({i, c.x(), c.y()});
    }
    std::sort(items.begin(), items.end(),
              [](const Item& a, const Item& b){ return a.y < b.y; });

    double avgCardH = 0;
    for (int i = 0; i < n; ++i)
        avgCardH += canvas_->selection(i).boundingRect().height();
    avgCardH /= n;
    double rowTol = std::max(1.0, avgCardH * 0.5);

    std::vector<std::vector<Item>> rows;
    std::vector<double> rowMeanY;
    for (const Item& it : items) {
        if (rows.empty() || (it.y - rowMeanY.back()) > rowTol) {
            rows.push_back({it});
            rowMeanY.push_back(it.y);
        } else {
            rows.back().push_back(it);
            double s = 0;
            for (const Item& c : rows.back()) s += c.y;
            rowMeanY.back() = s / rows.back().size();
        }
    }
    for (auto& row : rows)
        std::sort(row.begin(), row.end(),
                  [](const Item& a, const Item& b){ return a.x < b.x; });

    QVector<int> order;
    order.reserve(n);
    for (const auto& row : rows)
        for (const Item& it : row)
            order.push_back(it.idx);

    bool identity = true;
    for (int i = 0; i < n; ++i)
        if (order[i] != i) { identity = false; break; }
    if (identity) return;

    canvas_->reorder(order);
    QVector<SelState> reordered;
    reordered.reserve(n);
    for (int idx : order) reordered.push_back(sel_[idx]);
    sel_ = reordered;
    currentSel_ = -1;
}

void DetectionPage::pushStateToQml() {
    QVector<SelectionModel::Row> rows;
    int confirmed = 0, total = 0;
    for (const auto& s : sel_) {
        SelectionModel::Row r;
        r.confirmed = s.confirmed;
        r.qty       = s.qty;
        r.label     = s.confirmed
                      ? QString("%1  x%2").arg(QString::fromStdString(s.cardId)).arg(s.qty)
                      : QStringLiteral("(not confirmed)");
        r.cardId    = QString::fromStdString(s.cardId);
        rows.push_back(r);
        if (s.confirmed) { ++confirmed; total += s.qty; }
    }
    selModel_->setRows(rows);

    QString summary = QString("%1 selected · %2 confirmed · %3 cards")
                          .arg(sel_.size()).arg(confirmed).arg(total);
    bool isConf = (currentSel_ >= 0 && currentSel_ < sel_.size() && sel_[currentSel_].confirmed);
    QString confText = isConf ? QString("Confirmed: %1").arg(QString::fromStdString(sel_[currentSel_].cardId))
                              : QStringLiteral("Not confirmed");
    int qty = (currentSel_ >= 0 && currentSel_ < sel_.size()) ? sel_[currentSel_].qty : 1;
    int rotation = (currentSel_ >= 0) ? sel_[currentSel_].rotation : 0;
    bridge_->setState(summary,
                      confText,
                      isConf,
                      qty,
                      currentSel_,
                      rotation,
                      models_->tcgCore() != nullptr);
    bridge_->setFilterSummary(currentSel_ >= 0 && currentSel_ < sel_.size()
                                  ? sel_[currentSel_].filterSummary
                                  : QString());
}

void DetectionPage::openImage()
{
    if (detecting_) {
        QMessageBox::information(this, "Please wait", "Detection is running.");
        return;
    }
    if (!pendingImage_.isNull()) {
        QMessageBox::information(this,
                                 "Please wait",
                                 "An image is already waiting for the models to load.");
        return;
    }

    const QString path = QFileDialog::getOpenFileName(this,
                                                      "Open image",
                                                      {},
                                                      "Images (*.png *.jpg *.jpeg *.webp *.bmp)");
    if (path.isEmpty())
        return;

    QImageReader reader(path);
    reader.setAutoTransform(true);
    const QImage image = reader.read();
    if (image.isNull()) {
        QMessageBox::warning(this, "Error", "Could not read image: " + reader.errorString());
        return;
    }
    requestImage(image, path);
}

cv::Mat DetectionPage::cropForSelection(int index) const {
    QPolygonF poly = canvas_->selection(index);
    if (poly.isEmpty() || sourceBgr_.empty())
        return {};

    int id = canvas_->selectionId(index);
    int deg = 0;
    for (int j = 0; j < sel_.size(); ++j)
        if (sel_[j].id == id) {
            deg = sel_[j].rotation;
            break;
        }

    auto applyRotation = [this, deg](cv::Mat &img) {
        int realDeg = ((deg % 360) + 360) % 360;

        if (realDeg == 90)
            cv::rotate(img, img, cv::ROTATE_90_CLOCKWISE);
        else if (realDeg == 180)
            cv::rotate(img, img, cv::ROTATE_180);
        else if (realDeg == 270)
            cv::rotate(img, img, cv::ROTATE_90_COUNTERCLOCKWISE);
    };

    if (poly.size() == 4) {
        std::vector<cv::Point2f> p;
        for (const QPointF &q : poly)
            p.emplace_back((float) q.x(), (float) q.y());

        std::vector<cv::Point2f> src(4);
        {
            int tl = 0, br = 0, tr = 0, bl = 0;
            float sMin = 1e30f, sMax = -1e30f, dMin = 1e30f, dMax = -1e30f;
            for (int i = 0; i < 4; ++i) {
                const float s = p[i].x + p[i].y;
                const float d = p[i].x - p[i].y;
                if (s < sMin) {
                    sMin = s;
                    tl = i;
                }
                if (s > sMax) {
                    sMax = s;
                    br = i;
                }
                if (d > dMax) {
                    dMax = d;
                    tr = i;
                }
                if (d < dMin) {
                    dMin = d;
                    bl = i;
                }
            }
            src[0] = p[tl];
            src[1] = p[tr];
            src[2] = p[br];
            src[3] = p[bl];
        }

        float wTop = (float) cv::norm(src[1] - src[0]), wBot = (float) cv::norm(src[2] - src[3]);
        float hL = (float) cv::norm(src[3] - src[0]), hR = (float) cv::norm(src[2] - src[1]);
        int W = (int) std::lround(std::max(wTop, wBot));
        int H = (int) std::lround(std::max(hL, hR));
        if (W > 8 && H > 8) {
            std::vector<cv::Point2f> dst{{0.f, 0.f},
                                         {(float) W - 1, 0.f},
                                         {(float) W - 1, (float) H - 1},
                                         {0.f, (float) H - 1}};
            cv::Mat M = cv::getPerspectiveTransform(src, dst);
            cv::Mat warped;
            cv::warpPerspective(sourceBgr_,
                                warped,
                                M,
                                cv::Size(W, H),
                                cv::INTER_CUBIC,
                                cv::BORDER_CONSTANT,
                                cv::Scalar(114, 114, 114));
            applyRotation(warped);
            return warped;
        }
    }

    QRectF bb = poly.boundingRect();
    int x0 = std::max(0, (int)std::floor(bb.left()));
    int y0 = std::max(0, (int)std::floor(bb.top()));
    int x1 = std::min(sourceBgr_.cols, (int)std::ceil(bb.right()));
    int y1 = std::min(sourceBgr_.rows, (int)std::ceil(bb.bottom()));
    if (x1 <= x0 || y1 <= y0) return {};
    cv::Mat crop = sourceBgr_(cv::Rect(x0, y0, x1 - x0, y1 - y0)).clone();

    std::vector<cv::Point> pts;
    for (const QPointF& q : poly)
        pts.emplace_back((int)std::lround(q.x() - x0), (int)std::lround(q.y() - y0));
    cv::Mat mask(crop.size(), CV_8UC1, cv::Scalar(0));
    std::vector<std::vector<cv::Point>> polys{pts};
    cv::fillPoly(mask, polys, cv::Scalar(255));
    cv::Mat out(crop.size(), crop.type(), cv::Scalar(114, 114, 114));
    crop.copyTo(out, mask);
    applyRotation(out);
    return out;
}

void DetectionPage::runDetection() {
    if (models_->isLoading()) {
        QMessageBox::information(this, "Please wait", "The model is still loading.\nCheck status in settings.");
        return;
    }
    if (detecting_){
        QMessageBox::information(this, "Please wait", "Detection already running.");
        return;
    }
    if (!models_->tcgCore()) {
        QMessageBox::information(this, "No model", "Load a model in Settings first."); return;
    }
    if (models_->busy()) {
        QMessageBox::information(this, "please wait", "Model services busy...");
        return;
    }
    if (!models_->indexReady()) {
        QMessageBox::information(this,
                                 "Index required",
                                 "Choose or update a compatible V2 index on the FAISS page.");
        return;
    }
    syncSelections();
    if (sel_.isEmpty()) { QMessageBox::information(this, "No selection", "Select at least one card."); return; }

    bool anyToDetect = false;
    for (int i = 0; i < sel_.size(); ++i) {
        auto &s = sel_[i];
        if (s.confirmed)
            continue;
        s.cands.clear();
        s.cardId.clear();
        s.filterSummary.clear();
        canvas_->setSelectionState(i, false, QString());
        anyToDetect = true;
    }
    if (!anyToDetect) {
        QMessageBox::information(this,
                                 "Nothing to detect",
                                 "All selected cards are already confirmed.");
        return;
    }
    candModel_->clear();
    pushStateToQml();

    forceHandTool();
    detecting_ = true;

    auto crops = std::make_shared<std::vector<cv::Mat>>();
    auto ids = std::make_shared<std::vector<int>>();
    for (int i = 0; i < sel_.size(); ++i) {
        crops->push_back(sel_[i].confirmed ? cv::Mat() : cropForSelection(canvasIndexFor(i)));
        ids->push_back(sel_[i].id);
    }

    QApplication::setOverrideCursor(Qt::WaitCursor);
    auto results = std::make_shared<std::vector<std::vector<Candidate>>>(sel_.size());

    auto errorMsg = std::make_shared<QString>();

    ModelService *models = models_;

    connect(
        &detectWatcher_,
        &QFutureWatcher<void>::finished,
        this,
        [this, results, ids, errorMsg, models] {
            models->setBusy(false);
            QApplication::restoreOverrideCursor();
            detecting_ = false;

            if (!errorMsg->isEmpty()) {
                pushStateToQml();

                QMessageBox::critical(this, "Search Error", *errorMsg);
                return;
            }

            for (size_t k = 0; k < results->size() && k < ids->size(); ++k) {
                if ((*results)[k].empty())
                    continue;
                int id = (*ids)[k];
                for (int j = 0; j < sel_.size(); ++j)
                    if (sel_[j].id == id) {
                        sel_[j].cands = (*results)[k];
                        break;
                    }
            }
            if (!sel_.isEmpty())
                showSelectionResults(0);
            pushStateToQml();
        },
        Qt::SingleShotConnection);

    models->setBusy(true);

    QFuture<void> fut = QtConcurrent::run([models, crops, results, errorMsg] {
        try {
            for (size_t i = 0; i < crops->size(); ++i)
                if (!(*crops)[i].empty())
                    (*results)[i] = models->search((*crops)[i], 500);
        } catch (const std::exception &e) {
            *errorMsg = e.what();
        }
    });
    models->trackSearchTask(fut);
    detectWatcher_.setFuture(fut);
}

void DetectionPage::showSelectionResults(int selIdx)
{
    if (selIdx < 0 || selIdx >= sel_.size())
        return;
    currentSel_ = selIdx;

    int id = sel_[selIdx].id;
    int canvasIdx = -1;
    for (int i = 0; i < canvas_->selectionCount(); ++i)
        if (canvas_->selectionId(i) == id) {
            canvasIdx = i;
            break;
        }
    if (canvasIdx < 0)
        return;

    canvas_->setHighlight(canvasIdx);

    cv::Mat crop = cropForSelection(canvasIdx);
    cropProvider_->setImage(crop.empty() ? QImage() : matToQImage(crop));
    bridge_->bumpCrop();

    candModel_->setCandidates(sel_[selIdx].cands, sel_[selIdx].cardId);
    pushStateToQml();
}

void DetectionPage::rotateSelectionImage(int index, int rot)
{
    if (index+1 > sel_.length() || sel_.isEmpty()) return;
    sel_[index].rotation = sel_[index].rotation + rot;
    showSelectionResults(index); //update image
}

void DetectionPage::confirmCandidate(int candIndex) {
    if (currentSel_ < 0 || currentSel_ >= sel_.size()) return;
    auto& s = sel_[currentSel_];
    if (candIndex < 0 || candIndex >= (int)s.cands.size()) return;

    if (s.confirmed && s.cardId == s.cands[candIndex].card_id) {
        s.confirmed = false;
        s.cardId.clear();

        canvas_->setSelectionState(currentSel_, false, QString());
        candModel_->setConfirmedId("");
        pushStateToQml();
        return;
    }

    s.confirmed = true;
    s.cardId    = s.cands[candIndex].card_id;

    canvas_->setSelectionState(currentSel_, true,
                               QString("%1 x%2").arg(QString::fromStdString(s.cardId)).arg(s.qty));
    candModel_->setConfirmedId(s.cardId);
    pushStateToQml();
}

void DetectionPage::confirmCandidateCode(const QString &code)
{
    if (code.isEmpty() || currentSel_ < 0 || currentSel_ >= sel_.size())
        return;
    auto &s = sel_[currentSel_];

    for (int i = 0; i < (int) s.cands.size(); ++i) {
        if (QString::fromStdString(s.cands[i].card_id).compare(code, Qt::CaseInsensitive) == 0) {
            confirmCandidate(i);
            return;
        }
    }

    s.cands.erase(std::remove_if(s.cands.begin(),
                                 s.cands.end(),
                                 [](const Candidate &c) { return c.score < 0; }),
                  s.cands.end());

    Candidate manual{};
    manual.card_id = code.toStdString();
    manual.score = -1.0f;
    s.cands.insert(s.cands.begin(), manual);

    candModel_->setCandidates(s.cands, s.cardId);
    confirmCandidate(0);
}

void DetectionPage::exportDeck()
{
    exportDeckImpl(false);
}

void DetectionPage::exportDeckImpl(bool simulator, bool png)
{
    QStringList lines;
    int missing = 0;
    for (const auto& s : sel_) {
        if (!s.confirmed) { ++missing; continue; }
        for (int k = 0; k < s.qty; ++k) lines << QString::fromStdString(s.cardId);
    }
    if (lines.isEmpty()) {
        QMessageBox::information(this, "Nothing to export", "Confirm at least one card first.");
        return;
    }
    if (missing > 0 &&
        QMessageBox::question(this, "Unconfirmed cards",
                              QString("%1 selection(s) are not confirmed and will be skipped.\nExport anyway?")
                                  .arg(missing)) != QMessageBox::Yes) return;

    if (png) {
        if (lines.size() > 50) {
            QMessageBox::warning(this, "PNG export", "PNG export supports up to 50 cards.");
            return;
        }
        QHash<QString, int> quantities;
        QStringList order;
        for (const auto &line : lines) {
            const auto code = line.trimmed();
            if (!quantities.contains(code)) order.append(code);
            ++quantities[code];
        }
        QVariantList rows;
        for (const auto &code : order) {
            QVariantMap card = dbUtil_->cardDataFor(code);
            if (card.value("picture").toString().trimmed().isEmpty())
                card.insert("picture", dbUtil_->imageUrlFor(code));
            if (code.isEmpty() || card.value("picture").toString().trimmed().isEmpty()) {
                QMessageBox::warning(this, "PNG export",
                    QString("No image is available for %1. Check the card database and try again.").arg(code));
                return;
            }
            card.insert("cardCode", code);
            card.insert("copies", quantities.value(code));
            rows.append(card);
        }
        emit detectedPngReady(rows);
        return;
    }

    if (simulator) {
        WeissSim::exportDeck(this, Config::instance().getWeissSimRoot(),
                             "Detected cards", lines);
        return;
    }

    QString p = QFileDialog::getSaveFileName(this, "Export deck list", "deck.txt", "Text (*.txt)");
    if (p.isEmpty()) return;
    QFile f(p);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Text)) {
        QMessageBox::warning(this, "Error", "Could not write file."); return;
    }
    const QString edition = Config::instance().getCurDetectLocaleMode()
                                    == Config::DetectLocaleMode::EN
                                ? QStringLiteral("en")
                                : QStringLiteral("jp");
    bool writeOk = false;

    {
        QTextStream out(&f);

        out << "# WSDeckImporter Exported\n"
            << "# name=Detected%20cards\n"
            << "Name: Detected cards\n"
            << "Date: " << QDateTime::currentDateTime().toString("HH:mm  MM/dd/yyyy") << '\n'
            << "Sleeve: \n\n"
            << "Cards:\n";

        for (const QString &code : lines)
            out << code << '\n';

        out.flush();
        writeOk = out.status() == QTextStream::Ok;
    }

    f.close();

    if (!writeOk) {
        QMessageBox::warning(
            this,
            "Export failed",
            "Could not finish writing the deck file. Please try another location.");
        return;
    }

    QMessageBox::information(this,
                             "Exported",
                             QString("Wrote %1 cards to:\n%2").arg(lines.size()).arg(p));
}

void DetectionPage::runFilteredSearch(const QVariantMap &filters, const QString &summary)
{
    if (models_->isLoading() || models_->busy() || !models_->indexReady())
        return;

    if (currentSel_ < 0 || currentSel_ >= sel_.size()) {
        return;
    }

    const QStringList codes = dbUtil_->advancedSearchCodes(filters);
    const QSet<QString> allowedSet(codes.begin(), codes.end());
    if (codes.isEmpty())
        return;

    std::vector<std::string> allowed;
    allowed.reserve(codes.size());
    for (const QString &c : codes)
        allowed.push_back(c.toStdString());

    const cv::Mat crop = cropForSelection(canvasIndexFor(currentSel_));

    std::vector<Candidate> cands;
    try {
        cands = models_->searchFiltered(crop, 500, allowed);
    } catch (const std::exception &e) {
        return;
    }

    auto &s = sel_[currentSel_];
    s.cands = std::move(cands);
    s.filterSummary = summary;
    candModel_->setCandidates(s.cands, s.cardId);
    pushStateToQml();
}

void DetectionPage::clearFilteredSearch()
{
    if (currentSel_ < 0 || currentSel_ >= sel_.size())
        return;
    sel_[currentSel_].filterSummary.clear();
    redetectSelection(currentSel_);
}

void DetectionPage::redetectSelection(int i)
{
    if (models_->isLoading() || models_->busy() || !models_->indexReady())
        return;

    if (i < 0 || i >= sel_.size())
        return;

    const cv::Mat crop = cropForSelection(canvasIndexFor(i));
    std::vector<Candidate> cands = models_->search(crop, 500);

    auto &s = sel_[i];
    s.cands = std::move(cands);
    s.filterSummary.clear();
    if (i == currentSel_)
        candModel_->setCandidates(s.cands, s.cardId);
    pushStateToQml();
}