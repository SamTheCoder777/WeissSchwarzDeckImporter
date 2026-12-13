#pragma once

#include <QDialog>
#include <QNetworkAccessManager>
#include <QString>
#include <QUrl>
#include <QVector>
#include <memory>

class QComboBox;
class QFrame;
class QLabel;
class QNetworkReply;
class QProgressBar;
class QPushButton;
class QSaveFile;

class ModelDownloadDialog : public QDialog
{
    Q_OBJECT

public:
    explicit ModelDownloadDialog(QWidget *parent = nullptr,
                                 const QString &initialKind = {});
    ~ModelDownloadDialog() override;

    static QString absolutePath(const QString &path);
    static bool modelAvailable(const QString &path);
    static bool identifierUsable(const QString &path);
    static QString identifierPath(const QString &kind);
    static QString identifierKind(const QString &path);

protected:
    void reject() override;
    void closeEvent(QCloseEvent *event) override;

private:
    struct ModelCard {
        QFrame *frame = nullptr;
        QLabel *title = nullptr;
        QLabel *badge = nullptr;
        QLabel *description = nullptr;
        QLabel *fileName = nullptr;
        QLabel *detail = nullptr;
        QProgressBar *progress = nullptr;
    };
    struct Job {
        QUrl url;
        QString path;
        bool identifier = false;
    };

    ModelCard createCard(const QString &title, const QString &description);
    void setCardState(ModelCard &card, const QString &text, const QString &state);
    void updateSummary();
    void start();
    void startNext();
    bool drainReply();
    void fail(const QString &message);
    void stopDownload();
    void setDownloading(bool downloading);

    QNetworkAccessManager network_;
    QNetworkReply *reply_ = nullptr;
    std::unique_ptr<QSaveFile> file_;
    QVector<Job> jobs_;
    int jobIndex_ = 0;
    bool downloading_ = false;
    QString writeError_;
    QString selectedIdentifier_;
    QString selectedDetector_;

    QComboBox *variant_ = nullptr;
    QLabel *legacyWarning_ = nullptr;
    QLabel *status_ = nullptr;
    QPushButton *apply_ = nullptr;
    QPushButton *close_ = nullptr;
    ModelCard identifierCard_;
    ModelCard detectorCard_;
};
