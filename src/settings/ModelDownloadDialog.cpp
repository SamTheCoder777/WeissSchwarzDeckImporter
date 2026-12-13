#include "ModelDownloadDialog.h"
#include "../core/Config.h"
#include "../core/IdentifierModelPolicy.h"

#include <QCloseEvent>
#include <QComboBox>
#include <QDir>
#include <QFileInfo>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPainter>
#include <QPen>
#include <QPolygonF>
#include <QProgressBar>
#include <QPushButton>
#include <QSaveFile>
#include <QStandardPaths>
#include <QStyle>
#include <QTimer>
#include <QVBoxLayout>

namespace {
class IdentifierModelComboBox final : public QComboBox
{
public:
    using QComboBox::QComboBox;

protected:
    void paintEvent(QPaintEvent *event) override
    {
        QComboBox::paintEvent(event);

        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(QPen(isEnabled() ? QColor("#cbdaf0") : QColor("#778496"),
                            1.7,
                            Qt::SolidLine,
                            Qt::RoundCap,
                            Qt::RoundJoin));

        const qreal x = width() - 17.0;
        const qreal y = height() / 2.0;

        painter.drawPolyline(
            QPolygonF{QPointF(x - 4.0, y - 2.0), QPointF(x, y + 2.0), QPointF(x + 4.0, y - 2.0)});
    }
};

QString modelDirectory()
{
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)
           + QStringLiteral("/models");
}

QUrl identifierUrl(const QString &kind)
{
    const auto &config = Config::instance();
    if (kind == QStringLiteral("int8"))
        return QUrl(config.CardIdentifierInt8Dl_);
    if (kind == QStringLiteral("fp32"))
        return QUrl(config.CardIdentifierDl_);
    return {};
}

QString detectorPath()
{
    const auto &config = Config::instance();
    if (IdentifierModelPolicy::available(config.getCurYoloModelPath()))
        return IdentifierModelPolicy::absolutePath(config.getCurYoloModelPath());

    const QString legacy = modelDirectory() + QStringLiteral("/card_detector.onnx");
    if (IdentifierModelPolicy::available(legacy))
        return legacy;
    const QString name = IdentifierModelPolicy::downloadFileName(QUrl(config.CardDetectorDl_));
    return name.isEmpty() ? QString() : QDir(modelDirectory()).filePath(name);
}

bool samePath(const QString &a, const QString &b)
{
    if (a.isEmpty() || b.isEmpty())
        return false;
    const QFileInfo left(IdentifierModelPolicy::absolutePath(a));
    const QFileInfo right(IdentifierModelPolicy::absolutePath(b));
    if (left.exists() && right.exists())
        return left == right;
#ifdef Q_OS_WIN
    return left.absoluteFilePath().compare(right.absoluteFilePath(), Qt::CaseInsensitive) == 0;
#else
    return left.absoluteFilePath() == right.absoluteFilePath();
#endif
}
}

QString ModelDownloadDialog::absolutePath(const QString &path)
{
    return IdentifierModelPolicy::absolutePath(path);
}

bool ModelDownloadDialog::modelAvailable(const QString &path)
{
    return IdentifierModelPolicy::available(path);
}

bool ModelDownloadDialog::identifierUsable(const QString &path)
{
    return IdentifierModelPolicy::usable(path);
}

QString ModelDownloadDialog::identifierPath(const QString &kind)
{
    const QString name = IdentifierModelPolicy::downloadFileName(identifierUrl(kind));
    if (!IdentifierModelPolicy::isV2(name))
        return {};
    return QDir(modelDirectory()).filePath(name);
}

QString ModelDownloadDialog::identifierKind(const QString &path)
{
    if (path.isEmpty())
        return QStringLiteral("int8");
    if (samePath(path, identifierPath(QStringLiteral("fp32")))
        || samePath(path, modelDirectory() + QStringLiteral("/card_identifier.onnx")))
        return QStringLiteral("fp32");
    if (samePath(path, identifierPath(QStringLiteral("int8")))
        || samePath(path, modelDirectory() + QStringLiteral("/card_identifier_int8.onnx")))
        return QStringLiteral("int8");
    return QStringLiteral("custom");
}

ModelDownloadDialog::ModelDownloadDialog(QWidget *parent, const QString &initialKind)
    : QDialog(parent)
{
    setObjectName("modelDownloads");
    setWindowTitle("Recognition models");
    setWindowFlag(Qt::WindowContextHelpButtonHint, false);
    setMinimumWidth(600);
    resize(640, 590);
    setStyleSheet(QStringLiteral(R"(
        QDialog#modelDownloads { background: #20242b; }
        #modelDownloads QLabel { color: #e8edf5; background: transparent; border: none; }
        #modelDownloads QLabel#heading { font-size: 21px; font-weight: 600; }
        #modelDownloads QLabel#muted { color: #a3adbd; }
        #modelDownloads QLabel#upgradeWarning {
            color: #f5d7a0; background: #3b3022; border: 1px solid #705732;
            border-radius: 8px; padding: 12px;
        }
        #modelDownloads QFrame#modelCard {
            background: #282e38; border: 1px solid #3c4656; border-radius: 10px;
        }
        #modelDownloads QLabel#cardTitle { font-size: 14px; font-weight: 600; }
        #modelDownloads QLabel#fileName { color: #c6d7ee; font-size: 12px; }
        #modelDownloads QLabel#modelBadge { border-radius: 5px; padding: 5px 9px; font-size: 11px; font-weight: 600; }
        #modelDownloads QLabel#modelBadge[state="ready"] { color: #a7e4be; background: #264434; }
        #modelDownloads QLabel#modelBadge[state="missing"] { color: #efcf94; background: #483d29; }
        #modelDownloads QLabel#modelBadge[state="error"] { color: #ffb3b8; background: #502e38; }
        #modelDownloads QLabel#modelBadge[state="downloading"] { color: #bddaff; background: #2c4466; }
        #modelDownloads QComboBox {
            color: #e8edf5;
            background: #303947;
            border: 1px solid #647a96;
            border-radius: 7px;
            padding: 9px 38px 9px 12px;
        }
        #modelDownloads QComboBox:hover {
            background: #354358;
            border-color: #89baff;
        }
        #modelDownloads QComboBox:focus {
            border-color: #89baff;
        }
        #modelDownloads QComboBox:disabled {
            color: #8994a4;
            background: #2b313b;
            border-color: #414b5a;
        }
        #modelDownloads QComboBox::drop-down {
            subcontrol-origin: padding;
            subcontrol-position: top right;
            width: 30px;
            border: none;
            background: transparent;
        }
        #modelDownloads QComboBox::down-arrow {
            image: none;
            width: 0px;
            height: 0px;
        }
        #modelDownloads QComboBox QAbstractItemView {
            color: #e8edf5;
            background: #303947;
            border: 1px solid #647a96;
            selection-background-color: #405b7a;
            selection-color: #ffffff;
            outline: 0;
        }
        #modelDownloads QPushButton { color: #e8edf5; border: 1px solid #536176; border-radius: 6px; padding: 9px 16px; background: #303947; }
        #modelDownloads QPushButton:hover { background: #3c4a5e; }
        #modelDownloads QPushButton#applyModels { background: #367bd3; border-color: #4c92ed; font-weight: 600; }
        #modelDownloads QPushButton#applyModels:hover { background: #4489e1; }
        #modelDownloads QPushButton:disabled { color: #8994a4; background: #303642; border-color: #424b5a; }
        #modelDownloads QProgressBar { border: none; background: #1d222b; border-radius: 3px; min-height: 6px; max-height: 6px; }
        #modelDownloads QProgressBar::chunk { background: #5c9ded; border-radius: 3px; }
    )"));

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(24, 22, 24, 22);
    layout->setSpacing(14);
    auto *heading = new QLabel("Recognition models", this);
    heading->setObjectName("heading");
    layout->addWidget(heading);
    auto *hint = new QLabel("Choose identifier size to download.", this);
    hint->setObjectName("muted");
    hint->setWordWrap(true);
    layout->addWidget(hint);

    legacyWarning_ = new QLabel(this);
    legacyWarning_->setObjectName("upgradeWarning");
    legacyWarning_->setTextFormat(Qt::PlainText);
    legacyWarning_->setWordWrap(true);
    layout->addWidget(legacyWarning_);

    auto *choiceGroup = new QWidget(this);
    auto *choiceLayout = new QVBoxLayout(choiceGroup);
    choiceLayout->setContentsMargins(0, 0, 0, 0);
    choiceLayout->setSpacing(7);

    auto *choiceHeading = new QHBoxLayout;
    auto *choiceTitle = new QLabel("Identifier model", choiceGroup);
    choiceTitle->setObjectName("cardTitle");

    auto *choiceHint = new QLabel("Click to change", choiceGroup);
    choiceHint->setObjectName("muted");

    choiceHeading->addWidget(choiceTitle);
    choiceHeading->addStretch();
    choiceHeading->addWidget(choiceHint);
    choiceLayout->addLayout(choiceHeading);

    variant_ = new IdentifierModelComboBox(choiceGroup);
    variant_->setMinimumHeight(40);
    variant_->setCursor(Qt::PointingHandCursor);
    variant_->setAccessibleName("Identifier model");
    variant_->addItem("INT8 · Smaller download (~300 MB)", QStringLiteral("int8"));
    variant_->addItem("FP32 · Full precision (~1.2 GB)", QStringLiteral("fp32"));

    const QString current = Config::instance().getCurModelPath();
    if (identifierUsable(current)) {
        variant_->addItem("Use my current V2 identifier", QStringLiteral("custom"));
    }

    QString kind = initialKind.isEmpty() ? identifierKind(current) : initialKind;
    if (kind == QStringLiteral("custom") && !identifierUsable(current))
        kind = QStringLiteral("int8");

    const int index = variant_->findData(kind);
    variant_->setCurrentIndex(index >= 0 ? index : 0);
    choiceLayout->addWidget(variant_);

    auto *precisionHint
        = new QLabel("INT8: Smaller model, however less accurate on hard tasks. "
                     "Recommended if you have older hardware specs. Uses upto 1 GB of ram\n"
                     "FP32 (Recommended): Maximum accuracy. Uses upto 1.5~1.8 GB of ram.",
                     choiceGroup);
    precisionHint->setObjectName("muted");
    precisionHint->setWordWrap(true);
    precisionHint->setTextFormat(Qt::PlainText);
    choiceLayout->addWidget(precisionHint);

    layout->addWidget(choiceGroup);

    identifierCard_ = createCard("Card identifier", "Matches card artwork to your card index. V2 is required.");
    detectorCard_ = createCard("Card detector", "Finds the cards in a photo. Your existing detector can be reused.");
    layout->addWidget(identifierCard_.frame);
    layout->addWidget(detectorCard_.frame);

    status_ = new QLabel(this);
    status_->setWordWrap(true);
    status_->setTextFormat(Qt::PlainText);
    status_->hide();
    layout->addWidget(status_);
    layout->addStretch();
    auto *footnote = new QLabel("Selecting files saves your choice. Use Load models in Settings to activate them.", this);
    footnote->setObjectName("muted");
    footnote->setWordWrap(true);
    layout->addWidget(footnote);
    auto *buttons = new QHBoxLayout;
    buttons->addStretch();
    close_ = new QPushButton("Close", this);
    apply_ = new QPushButton(this);
    apply_->setObjectName("applyModels");
    buttons->addWidget(close_);
    buttons->addWidget(apply_);
    layout->addLayout(buttons);

    connect(variant_, &QComboBox::currentIndexChanged, this, [this](int) { updateSummary(); });
    connect(close_, &QPushButton::clicked, this, &ModelDownloadDialog::reject);
    connect(apply_, &QPushButton::clicked, this, &ModelDownloadDialog::start);
    updateSummary();
}

ModelDownloadDialog::ModelCard ModelDownloadDialog::createCard(const QString &title, const QString &description)
{
    ModelCard card;
    card.frame = new QFrame(this);
    card.frame->setObjectName("modelCard");
    auto *grid = new QGridLayout(card.frame);
    grid->setContentsMargins(16, 14, 16, 14);
    grid->setHorizontalSpacing(12);
    grid->setVerticalSpacing(8);
    grid->setColumnStretch(0, 1);
    const auto label = [&card](const QString &text, const char *name) {
        auto *item = new QLabel(text, card.frame);
        item->setObjectName(QString::fromLatin1(name));
        item->setTextFormat(Qt::PlainText);
        return item;
    };
    card.title = label(title, "cardTitle");
    card.badge = label({}, "modelBadge");
    card.description = label(description, "muted");
    card.description->setWordWrap(true);
    card.fileName = label({}, "fileName");
    card.fileName->setWordWrap(true);
    card.detail = label({}, "muted");
    card.detail->setWordWrap(true);
    card.progress = new QProgressBar(card.frame);
    card.progress->setTextVisible(false);
    card.progress->hide();
    grid->addWidget(card.title, 0, 0);
    grid->addWidget(card.badge, 0, 1, Qt::AlignRight);
    grid->addWidget(card.description, 1, 0, 1, 2);
    grid->addWidget(card.fileName, 2, 0, 1, 2);
    grid->addWidget(card.detail, 3, 0, 1, 2);
    grid->addWidget(card.progress, 4, 0, 1, 2);
    return card;
}

ModelDownloadDialog::~ModelDownloadDialog()
{
    stopDownload();
}

void ModelDownloadDialog::setCardState(ModelCard &card, const QString &text, const QString &state)
{
    card.badge->setText(text);
    card.badge->setProperty("state", state);
    card.badge->style()->unpolish(card.badge);
    card.badge->style()->polish(card.badge);
    card.badge->update();
}

void ModelDownloadDialog::updateSummary()
{
    if (downloading_)
        return;
    const auto &config = Config::instance();
    const QString current = config.getCurModelPath();
    const bool legacy = !current.isEmpty() && !IdentifierModelPolicy::isV2(current);
    legacyWarning_->setVisible(legacy);
    if (legacy)
        legacyWarning_->setText("Update required: your selected identifier ("
                                + QFileInfo(current).fileName()
                                + ") is not V2 and cannot be used. Download a V2 identifier below. "
                                  "Your card detector does not need a V2 upgrade.");

    const QString kind = variant_->currentData().toString();
    selectedIdentifier_ = kind == QStringLiteral("custom") ? absolutePath(current) : identifierPath(kind);
    selectedDetector_ = detectorPath();
    identifierCard_.progress->hide();
    detectorCard_.progress->hide();
    identifierCard_.fileName->setText(selectedIdentifier_.isEmpty() ? "No valid V2 download filename configured"
                                                                  : QFileInfo(selectedIdentifier_).fileName());
    identifierCard_.fileName->setToolTip(selectedIdentifier_);
    detectorCard_.fileName->setText(selectedDetector_.isEmpty() ? "No detector download filename configured"
                                                              : QFileInfo(selectedDetector_).fileName());
    detectorCard_.fileName->setToolTip(selectedDetector_);
    const bool idReady = identifierUsable(selectedIdentifier_);
    const bool detectorReady = modelAvailable(selectedDetector_);
    if (idReady) {
        setCardState(identifierCard_, "Installed · V2", "ready");
        identifierCard_.detail->setText(samePath(current, selectedIdentifier_) ? "Currently selected in Settings."
                                                                            : "Downloaded and ready to select.");
    } else {
        setCardState(identifierCard_, selectedIdentifier_.isEmpty() ? "Check download URL"
                                                                  : legacy ? "V2 update required" : "Not downloaded",
                     selectedIdentifier_.isEmpty() || legacy ? "error" : "missing");
        identifierCard_.detail->setText(selectedIdentifier_.isEmpty()
            ? "The identifier URL must name an ONNX file ending in _v2.onnx."
            : "Download this identifier to enable card recognition.");
    }
    setCardState(detectorCard_, detectorReady ? "Installed" : "Not downloaded",
                 detectorReady ? "ready" : "missing");
    detectorCard_.detail->setText(detectorReady ? "No download needed." : "This model is also required for photo detection.");

    bool valid = !selectedIdentifier_.isEmpty() && !selectedDetector_.isEmpty();
    if (kind != QStringLiteral("custom")) {
        const QString fp32 = identifierPath(QStringLiteral("fp32"));
        const QString int8 = identifierPath(QStringLiteral("int8"));
        if (!fp32.isEmpty() && !int8.isEmpty() && samePath(fp32, int8))
            valid = false;
    }
    if (samePath(selectedIdentifier_, selectedDetector_))
        valid = false;
    apply_->setEnabled(valid);
    apply_->setText(idReady && detectorReady ? "Use selected models"
                       : !idReady && !detectorReady ? "Download both models"
                       : !idReady ? "Download V2 identifier" : "Download detector");
    status_->clear();
    status_->hide();
    if (!valid) {
        status_->setText("Check the configured model URLs. Use distinct ONNX filenames for FP32, INT8 and the detector.");
        status_->show();
    }
}

void ModelDownloadDialog::setDownloading(bool downloading)
{
    downloading_ = downloading;
    variant_->setEnabled(!downloading);
    apply_->setEnabled(!downloading);
    close_->setText(downloading ? "Cancel download" : "Close");
}

void ModelDownloadDialog::start()
{
    if (downloading_)
        return;
    updateSummary();
    if (!apply_->isEnabled())
        return;
    const QString kind = variant_->currentData().toString();
    jobs_.clear();
    jobIndex_ = 0;
    if (!identifierUsable(selectedIdentifier_)) {
        if (kind == QStringLiteral("custom")) {
            fail(IdentifierModelPolicy::upgradeMessage());
            return;
        }
        jobs_.append(Job{identifierUrl(kind), selectedIdentifier_, true});
    }
    if (!modelAvailable(selectedDetector_))
        jobs_.append(Job{QUrl(Config::instance().CardDetectorDl_), selectedDetector_, false});
    for (const auto &job : jobs_) {
        const QString name = IdentifierModelPolicy::downloadFileName(job.url);
        if (name.isEmpty() || (job.identifier && !IdentifierModelPolicy::isV2(name))) {
            fail("A configured download URL does not name a supported model file.");
            return;
        }
    }
    setDownloading(true);
    startNext();
}

void ModelDownloadDialog::startNext()
{
    if (!downloading_)
        return;
    if (jobIndex_ >= jobs_.size()) {
        if (!identifierUsable(selectedIdentifier_) || !modelAvailable(selectedDetector_)) {
            fail("A required model file is missing or the identifier is not V2.");
            return;
        }
        Config::instance().setCurModelPath(selectedIdentifier_);
        Config::instance().setCurYoloModelPath(selectedDetector_);
        setDownloading(false);
        accept();
        return;
    }
    const Job &job = jobs_[jobIndex_];
    if (!QDir().mkpath(QFileInfo(job.path).absolutePath())) {
        fail("Cannot create the model download folder.");
        return;
    }
    file_ = std::make_unique<QSaveFile>(job.path);
    if (!file_->open(QIODevice::WriteOnly)) {
        const QString error = file_->errorString();
        fail("Cannot create the model file: " + error);
        return;
    }
    auto &card = job.identifier ? identifierCard_ : detectorCard_;
    setCardState(card, "Downloading", "downloading");
    card.progress->setRange(0, 0);
    card.progress->show();
    card.detail->setText("Connecting…");
    writeError_.clear();
    QNetworkRequest request(job.url);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setRawHeader("User-Agent", "WSDeckImporter");
    request.setTransferTimeout(60000);
    reply_ = network_.get(request);
    reply_->setReadBufferSize(1024 * 1024);
    connect(reply_, &QNetworkReply::readyRead, this, [this] {
        if (!drainReply() && reply_)
            reply_->abort();
    });
    connect(reply_, &QNetworkReply::downloadProgress, this, [this](qint64 got, qint64 total) {
        auto &card = jobs_[jobIndex_].identifier ? identifierCard_ : detectorCard_;
        const double mb = 1024.0 * 1024.0;
        if (total > 0) {
            card.progress->setRange(0, 100);
            card.progress->setValue(int(100.0 * double(got) / double(total)));
            card.detail->setText(QString("%1 / %2 MB").arg(got / mb, 0, 'f', 1).arg(total / mb, 0, 'f', 1));
        } else {
            card.detail->setText(QString("%1 MB received").arg(got / mb, 0, 'f', 1));
        }
    });
    connect(reply_, &QNetworkReply::finished, this, [this] {
        drainReply();
        auto *finished = reply_;
        reply_ = nullptr;
        const int http = finished->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QString type = finished->header(QNetworkRequest::ContentTypeHeader).toString().toLower();
        QString error = writeError_;
        if (error.isEmpty() && finished->error() != QNetworkReply::NoError)
            error = finished->errorString();
        if (error.isEmpty() && http != 200)
            error = QString("Server returned HTTP %1.").arg(http);
        if (error.isEmpty() && (type.contains("text/html") || type.contains("application/json")))
            error = "The server returned a web page or JSON instead of a model file.";
        if (error.isEmpty() && file_->size() <= 0)
            error = "The downloaded file is empty.";
        finished->deleteLater();
        if (error.isEmpty() && !file_->commit())
            error = file_->errorString();
        if (!error.isEmpty()) {
            fail(error);
            return;
        }
        file_.reset();
        auto &card = jobs_[jobIndex_].identifier ? identifierCard_ : detectorCard_;
        setCardState(card, jobs_[jobIndex_].identifier ? "Installed · V2" : "Installed", "ready");
        card.progress->hide();
        card.detail->setText("Download complete.");
        ++jobIndex_;
        QTimer::singleShot(0, this, &ModelDownloadDialog::startNext);
    });
}

bool ModelDownloadDialog::drainReply()
{
    if (!writeError_.isEmpty())
        return false;
    while (reply_ && reply_->bytesAvailable() > 0) {
        const QByteArray data = reply_->read(256 * 1024);
        if (data.isEmpty())
            break;
        if (file_->write(data) != data.size()) {
            writeError_ = "Cannot write the download: " + file_->errorString();
            return false;
        }
    }
    return true;
}

void ModelDownloadDialog::fail(const QString &message)
{
    const bool jobActive = downloading_ && jobIndex_ < jobs_.size();
    const bool identifier = jobActive && jobs_[jobIndex_].identifier;
    stopDownload();
    setDownloading(false);
    updateSummary();
    if (jobActive) {
        auto &card = identifier ? identifierCard_ : detectorCard_;
        setCardState(card, "Download failed", "error");
        card.detail->setText("Your saved model selection has not changed. You can retry.");
    }
    status_->setText("Download not completed: " + message);
    status_->show();
}

void ModelDownloadDialog::stopDownload()
{
    downloading_ = false;
    if (reply_) {
        disconnect(reply_, nullptr, this, nullptr);
        reply_->abort();
        reply_->deleteLater();
        reply_ = nullptr;
    }
    if (file_) {
        file_->cancelWriting();
        file_.reset();
    }
}

void ModelDownloadDialog::reject()
{
    stopDownload();
    QDialog::reject();
}

void ModelDownloadDialog::closeEvent(QCloseEvent *event)
{
    reject();
    event->accept();
}
