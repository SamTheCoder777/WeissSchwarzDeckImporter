#include "CompareDialog.h"

#include <QApplication>
#include <QDesktopServices>
#include <QElapsedTimer>
#include <QFutureWatcher>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QMessageBox>
#include <QPaintEvent>
#include <QPainter>
#include <QPushButton>
#include <QResizeEvent>
#include <QSaveFile>
#include <QScopeGuard>
#include <QShowEvent>
#include <QSqlQuery>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>
#include <QtConcurrent>

#include "../database/DatabaseUtil.h"
#include "../images/CardImageProvider.h"
#include "../network/NetGuard.h"

class CompareImageLabel final : public QLabel
{
public:
    explicit CompareImageLabel(QWidget *parent = nullptr)
        : QLabel(parent)
    {
        setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
    }
    void setImage(const QImage &image)
    {
        if (image_.cacheKey() == image.cacheKey())
            return;
        image_ = image;
        scaled_ = QImage();
        update();
    }
    QSize sizeHint() const override { return QSize(360, 500); }

protected:
    void paintEvent(QPaintEvent *event) override
    {
        if (image_.isNull()) {
            QLabel::paintEvent(event);
            return;
        }
        const qreal dpr = devicePixelRatioF();
        const QSize pixels(qMax(1, qRound(width() * dpr)), qMax(1, qRound(height() * dpr)));
        if (scaled_.isNull() || pixels != cachedPixels_) {
            scaled_ = image_.scaled(pixels, Qt::KeepAspectRatio, Qt::SmoothTransformation);
            cachedPixels_ = pixels;
        }
        const QSizeF logical(scaled_.width() / dpr, scaled_.height() / dpr);
        const QRectF target((width() - logical.width()) / 2,
                            (height() - logical.height()) / 2,
                            logical.width(),
                            logical.height());
        QPainter painter(this);
        painter.fillRect(rect(), QColor("#111318"));
        painter.setRenderHint(QPainter::SmoothPixmapTransform);
        painter.drawImage(target, scaled_);
    }

private:
    QImage image_, scaled_;
    QSize cachedPixels_;
};

CompareDialog::CompareDialog(const QImage& crop,
                             const std::vector<Candidate>& candidates,
                             int startIndex, QSqlDatabase& db, DatabaseUtil* dbUtil, QWidget* parent)
    : QDialog(parent), crop_(crop), cands_(candidates), db_(db), dbUtil_(dbUtil) {

    setWindowTitle("Compare & Confirm");
    setModal(true);
    resize(900, 800);
    QPalette dialogPalette = palette();
    dialogPalette.setColor(QPalette::Window, QColor("#1b1d21"));
    setPalette(dialogPalette);
    setAutoFillBackground(true);

    setStyleSheet("QLabel { color: #e8eaed; }");

    auto* root = new QVBoxLayout(this);

    auto* row = new QHBoxLayout;

    auto* leftCol = new QVBoxLayout;
    cropCaption_ = new QLabel("Your crop");
    cropCaption_->setAlignment(Qt::AlignCenter);
    cropCaption_->setStyleSheet("font-size:14px; color:#9aa0a6;");
    cropLabel_ = new CompareImageLabel;
    cropLabel_->setAlignment(Qt::AlignCenter);
    cropLabel_->setMinimumSize(360, 500);
    cropLabel_->setStyleSheet("background:#111318; border-radius:8px;");
    leftCol->addWidget(cropCaption_);
    leftCol->addWidget(cropLabel_, 1);

    auto* rightCol = new QVBoxLayout;
    candCaption_ = new QLabel;
    candCaption_->setAlignment(Qt::AlignCenter);
    candCaption_->setStyleSheet("font-size:14px; color:#e8eaed; font-weight:bold;");
    candLabel_ = new CompareImageLabel;
    candLabel_->setAlignment(Qt::AlignCenter);
    candLabel_->setMinimumSize(360, 500);
    candLabel_->setStyleSheet("background:#111318; border-radius:8px;");

    candStack_ = new QStackedWidget;
    candStack_->addWidget(candLabel_);

    QWidget *busyPage = new QWidget;
    auto *bl = new QVBoxLayout(busyPage);
    bl->addStretch();

    busyBar_ = new QProgressBar;
    busyBar_->setRange(0, 0);
    busyBar_->setTextVisible(false);
    busyBar_->setFixedHeight(4);
    busyBar_->setMinimumWidth(200);
    busyBar_->setMaximumWidth(400);
    busyBar_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);

    auto *barRow = new QHBoxLayout;
    barRow->addStretch();
    barRow->addWidget(busyBar_, 1);
    barRow->addStretch();

    bl->addLayout(barRow);
    bl->addStretch();
    candStack_->addWidget(busyPage);
    officialPage_ = new QWidget(candStack_);

    auto *officialLayout = new QVBoxLayout(officialPage_);
    officialLayout->setContentsMargins(24, 24, 24, 24);
    officialLayout->setSpacing(16);

    officialLayout->addStretch();

    officialPageLabel_ = new QLabel(officialPage_);
    officialPageLabel_->setTextFormat(Qt::PlainText);
    officialPageLabel_->setWordWrap(true);
    officialPageLabel_->setAlignment(Qt::AlignCenter);
    officialPageLabel_->setStyleSheet("color:#9aa0a6;"
                                      "font-size:14px;");

    officialLayout->addWidget(officialPageLabel_);

    officialPageButton_ = new QPushButton("Open official page", officialPage_);

    officialPageButton_->setCursor(Qt::PointingHandCursor);
    officialPageButton_->setMinimumHeight(36);
    officialPageButton_->setAutoDefault(false);
    officialPageButton_->setDefault(false);

    officialPageButton_->setStyleSheet("QPushButton {"
                                       " background:#2e3238;"
                                       " color:#e8eaed;"
                                       " border:none;"
                                       " border-radius:7px;"
                                       " padding:10px 18px;"
                                       "}"
                                       "QPushButton:hover { background:#3a3f46; }"
                                       "QPushButton:disabled { color:#737983; }");

    officialLayout->addWidget(officialPageButton_, 0, Qt::AlignHCenter);

    officialLayout->addStretch();

    candStack_->addWidget(officialPage_);

    connect(officialPageButton_, &QPushButton::clicked, this, [this] {
        if (!officialPageUrl_.isValid() || officialPageUrl_.host().isEmpty()
            || (officialPageUrl_.scheme() != QStringLiteral("https")
                && officialPageUrl_.scheme() != QStringLiteral("http"))) {
            return;
        }

        if (!QDesktopServices::openUrl(officialPageUrl_)) {
            QMessageBox::warning(this, "Official card page", "Could not open your web browser.");
        }
    });

    rightCol->addWidget(candCaption_);
    rightCol->addWidget(candStack_, 1);

    row->addLayout(leftCol, 1);
    row->addLayout(rightCol, 1);
    root->addLayout(row, 1);

    auto* bar = new QHBoxLayout;
    auto* prevBtn = new QPushButton("◀  Prev  (←)");
    auto* nextBtn = new QPushButton("Next  (→)  ▶");
    counterLabel_ = new QLabel;
    counterLabel_->setAlignment(Qt::AlignCenter);
    counterLabel_->setStyleSheet("color:#9aa0a6;");
    confirmBtn_ = new QPushButton("Confirm this card  (Enter)");
    confirmBtn_->setStyleSheet(
        "QPushButton{background:#3ecf7a;color:white;font-weight:bold;"
        "border-radius:7px;padding:10px 18px;}"
        "QPushButton:hover{background:#4ad885;}");

    auto* btnStyle =
        "QPushButton{background:#2e3238;color:#e8eaed;border-radius:7px;padding:10px 16px;}"
        "QPushButton:hover{background:#3a3f46;}";
    prevBtn->setStyleSheet(btnStyle);
    nextBtn->setStyleSheet(btnStyle);

    bar->addWidget(prevBtn);
    bar->addWidget(counterLabel_, 1);
    bar->addWidget(nextBtn);
    bar->addSpacing(20);
    bar->addWidget(confirmBtn_);
    root->addLayout(bar);

    prevBtn->setFocusPolicy(Qt::NoFocus);
    nextBtn->setFocusPolicy(Qt::NoFocus);
    confirmBtn_->setFocusPolicy(Qt::NoFocus);

    confirmBtn_->setAutoDefault(false);
    confirmBtn_->setDefault(false);

    connect(prevBtn, &QPushButton::clicked, this, [this]{ showCandidate(cur_ - 1); });
    connect(nextBtn, &QPushButton::clicked, this, [this]{ showCandidate(cur_ + 1); });
    connect(confirmBtn_, &QPushButton::clicked, this, [this]{
        confirmed_ = cur_;
        accept();
    });

    if (dbUtil_) {
        auto *refresh = new QTimer(this);
        refresh->setSingleShot(true);
        refresh->setInterval(50);
        connect(dbUtil_, &DatabaseUtil::cardDataChanged, refresh, [refresh] { refresh->start(); });
        connect(refresh, &QTimer::timeout, this, [this] {
            if (isVisible() && !cands_.empty())
                showCandidate(cur_);
        });
    }

    connect(this, &QDialog::finished, this, [this](int) {
        ++imageGeneration_;
        cancelImageRequest();
    });

    qApp->installEventFilter(this);
    const int firstCandidate = startIndex >= 0 && startIndex < int(cands_.size()) ? startIndex : 0;

    if (!cands_.empty()) {
        cur_ = firstCandidate;
        showLoading(true);

        const auto openingGeneration = imageGeneration_;
        QTimer::singleShot(0, this, [this, firstCandidate, openingGeneration] {
            if (isVisible() && imageGeneration_ == openingGeneration)
                showCandidate(firstCandidate);
        });
    }

    setFocusPolicy(Qt::StrongFocus);
    setFocus();
}

CompareDialog::~CompareDialog()
{
    qApp->removeEventFilter(this);
    ++imageGeneration_;
    cancelImageRequest();
}

void CompareDialog::cancelImageRequest()
{
    const quint64 id = imageRequestId_;
    imageRequestId_ = 0;

    if (id)
        NetGuard::instance().cancel(id);
}

void CompareDialog::tryNextImage(const QStringList &urls, int index, quint64 generation)
{
    if (generation != imageGeneration_ || !dbUtil_ || cur_ < 0 || cur_ >= int(cands_.size())) {
        return;
    }

    const QString requestedCode = QString::fromStdString(cands_[cur_].card_id);

    const int revision = dbUtil_->dataRevision();
    const QString context = dbUtil_->imageContext();

    if (index >= urls.size()) {
        showOfficialPage(requestedCode);
        return;
    }

    const QString url = urls.at(index++);
    if (!dbUtil_->hasExactImageUrl(requestedCode, url)) {
        showOfficialPage(requestedCode);
        return;
    }

    const QString cachePath = CardImageProvider::cacheFilePath(url);
    showLoading(true);

    auto *cacheRead = new QFutureWatcher<QImage>(this);
    connect(
        cacheRead,
        &QFutureWatcher<QImage>::finished,
        this,
        [this, cacheRead, urls, index, generation, revision, context, requestedCode, url, cachePath] {
            cacheRead->deleteLater();

            if (generation != imageGeneration_ || !dbUtil_ || revision != dbUtil_->dataRevision()
                || context != dbUtil_->imageContext()) {
                return;
            }

            const QImage cached = cacheRead->result();
            if (!cached.isNull()) {
                dbUtil_->reportLoadedImage(requestedCode, url);
                CardImageProvider::rememberImage(requestedCode, cached);
                showLoadedImage(requestedCode, cached);
                return;
            }

            if (dbUtil_->imageRetryBlocked(url)) {
                tryNextImage(urls, index, generation);
                return;
            }

            NetRequest request;
            request.url = QUrl(url);
            request.key = QStringLiteral("card-image:") + url;
            request.useCache = false;
            request.timeoutMs = 15000;
            request.maxBodyBytes = 15LL * 1024 * 1024;
            request.retries = 0;

            imageRequestId_ = NetGuard::instance().get(
                request,
                this,
                [this, urls, index, generation, revision, context, requestedCode, url, cachePath](
                    const NetResult &result) {
                    if (generation != imageGeneration_ || !dbUtil_
                        || revision != dbUtil_->dataRevision()
                        || context != dbUtil_->imageContext()) {
                        return;
                    }

                    imageRequestId_ = 0;

                    if (result.status == NetResult::Cancelled)
                        return;

                    QImage image;

                    if (result.ok())
                        image.loadFromData(result.body);

                    if (!image.isNull()) {
                        CardImageProvider::rememberImage(requestedCode, image);

                        dbUtil_->reportLoadedImage(requestedCode, url);

                        QSaveFile file(cachePath);

                        if (!file.open(QIODevice::WriteOnly)) {
                            qWarning()
                                << "Image cache open failed:" << cachePath << file.errorString();
                        } else if (file.write(result.body) != result.body.size()) {
                            file.cancelWriting();

                            qWarning()
                                << "Image cache write failed:" << cachePath << file.errorString();
                        } else if (!file.commit()) {
                            qWarning()
                                << "Image cache commit failed:" << cachePath << file.errorString();
                        }

                        imageMessage_.clear();
                        showLoadedImage(requestedCode, image);
                        return;
                    }

                    if (!result.blocked && result.status == NetResult::ClientError
                        && (result.http == 404 || result.http == 410)) {
                        dbUtil_->recordImageFailure(url, result.http);
                    }

                    imageMessage_ = result.ok() ? QStringLiteral("Invalid image data.")
                                                : result.message;

                    qWarning() << "[IMAGE][Compare][FAILED]" << requestedCode << url
                               << imageMessage_;

                    tryNextImage(urls, index, generation);
                });
        });

    cacheRead->setFuture(QtConcurrent::run([cachePath] { return QImage(cachePath); }));
}

void CompareDialog::showCandidate(int i)
{
    QElapsedTimer timer;
    timer.start();
    // const auto timing = qScopeGuard([&timer] {
    //     qInfo() << "[Compare] image scaling" << timer.nsecsElapsed() / 1'000'000.0 << "ms";
    //     qInfo() << "[Compare] candidate preparation took" << timer.elapsed() << "ms";
    // });
    if (cands_.empty())
        return;

    if (i < 0)
        i = int(cands_.size()) - 1;

    if (i >= int(cands_.size()))
        i = 0;

    cur_ = i;

    const quint64 generation = ++imageGeneration_;
    cancelImageRequest();

    imageMessage_.clear();
    curCandImage_ = QImage();
    candLabel_->setImage(QImage());
    candLabel_->clear();

    const Candidate &candidate = cands_[cur_];
    const QString code = QString::fromStdString(candidate.card_id);
    candCaption_->setTextFormat(Qt::PlainText);

    QString caption = QString("%1   ·   score %2   ·   rank %3/%4")
                          .arg(code)
                          .arg(candidate.score, 0, 'f', 4)
                          .arg(cur_ + 1)
                          .arg(cands_.size());

    candCaption_->setText(caption);

    counterLabel_->setText(QString("Candidate %1 of %2").arg(cur_ + 1).arg(cands_.size()));

    if (requiresOfficialData(code)) {
        showOfficialPage(code);
        return;
    }

    if (dbUtil_) {
        CardImageProvider::setCacheNamespace(dbUtil_->imageContext() + QChar(0x1f)
                                             + QString::number(dbUtil_->dataRevision()));
    }

    const QImage memory = CardImageProvider::memoryImage(code);

    if (!memory.isNull()) {
        showLoadedImage(code, memory);
        return;
    }

    const QStringList urls = dbUtil_ ? dbUtil_->imageUrlsFor(code) : QStringList();

    tryNextImage(urls, 0, generation);
}

void CompareDialog::rescale()
{
    cropLabel_->setImage(crop_);
    candLabel_->setImage(curCandImage_);
    if (curCandImage_.isNull() && !loading_)
        candLabel_->setText(imageMessage_.isEmpty() ? QStringLiteral("(no master image)")
                                                    : imageMessage_);
}

void CompareDialog::resizeEvent(QResizeEvent *e)
{
    QDialog::resizeEvent(e);
    rescale();
}

void CompareDialog::showLoading(bool on)
{
    loading_ = on;
    candStack_->setCurrentIndex(on ? 1 : 0);
}

bool CompareDialog::requiresOfficialData(const QString &code) const
{
    if (!dbUtil_)
        return true;

    const QVariantMap data = dbUtil_->cardDataFor(code);

    return data.isEmpty() || data.value("dataFallbackUsed").toBool();
}

void CompareDialog::showOfficialPage(const QString &code)
{
    loading_ = false;
    curCandImage_ = QImage();

    officialPageUrl_ = dbUtil_ ? QUrl(dbUtil_->officialCardPageUrl(code)) : QUrl();

    const bool validUrl = officialPageUrl_.isValid() && !officialPageUrl_.host().isEmpty()
                          && (officialPageUrl_.scheme() == QStringLiteral("https")
                              || officialPageUrl_.scheme() == QStringLiteral("http"));

    officialPageLabel_->setText(validUrl ? QString("An exact card image is unavailable.\n\n"
                                                   "Open the official page to inspect %1.")
                                               .arg(code)
                                         : QString("An exact card image and official page URL "
                                                   "are unavailable for %1.")
                                               .arg(code));

    officialPageButton_->setEnabled(validUrl);
    candStack_->setCurrentWidget(officialPage_);
}

void CompareDialog::showLoadedImage(const QString &code, const QImage &image)
{
    if (dbUtil_ && dbUtil_->imageUsesOtherRarity(code)) {
        showOfficialPage(code);
        return;
    }

    curCandImage_ = image;
    showLoading(false);
    rescale();
}

bool CompareDialog::eventFilter(QObject *watched, QEvent *event)
{
    if (event->type() != QEvent::ShortcutOverride && event->type() != QEvent::KeyPress)
        return QDialog::eventFilter(watched, event);
    auto *widget = qobject_cast<QWidget *>(watched);
    if (!isVisible() || !isActiveWindow() || !widget || (widget != this && !isAncestorOf(widget)))
        return QDialog::eventFilter(watched, event);

    auto *key = static_cast<QKeyEvent *>(event);

    if (key->modifiers() != Qt::NoModifier)
        return QDialog::eventFilter(watched, event);

    if (key->key() != Qt::Key_Left && key->key() != Qt::Key_Right && key->key() != Qt::Key_Escape) {
        return QDialog::eventFilter(watched, event);
    }

    key->accept();

    if (event->type() == QEvent::KeyPress) {
        if (key->key() == Qt::Key_Escape)
            reject();
        else
            showCandidate(cur_ + (key->key() == Qt::Key_Right ? 1 : -1));
    }

    return true;
}

void CompareDialog::keyPressEvent(QKeyEvent *e)
{
    switch (e->key()) {
    case Qt::Key_Left:
    case Qt::Key_A:
        showCandidate(cur_ - 1);
        return;
    case Qt::Key_Right:
    case Qt::Key_D:
        showCandidate(cur_ + 1);
        return;
    case Qt::Key_Return:
    case Qt::Key_Enter:
        confirmed_ = cur_;
        accept();
        return;
    case Qt::Key_Escape:
        reject();
        return;
    }
    QDialog::keyPressEvent(e);
}

void CompareDialog::showEvent(QShowEvent *e)
{
    QDialog::showEvent(e);
    rescale();
}
