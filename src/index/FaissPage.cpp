#include "FaissPage.h"

#include "../core/Config.h"

#include <QMessageBox>
#include <QQmlContext>
#include <QQmlEngine>
#include <QVBoxLayout>

FaissPage::FaissPage(ModelService *models, IndexCatalog *catalog, QWidget *parent): QWidget(parent),
    catalog_(catalog), models_(models) {
    searchProxy_ = new IndexSearchProxy(this);
    searchProxy_->setSourceModel(catalog_);

    buildUi();

}

void FaissPage::buildUi()
{
    auto *qw = new QQuickWidget(this);
    qw->rootContext()->setContextProperty("catalog", catalog_);
    qw->rootContext()->setContextProperty("indexList", searchProxy_);
    qw->rootContext()->setContextProperty("config", &Config::instance());
    qw->rootContext()->setContextProperty("modelService", models_);
    qw->setResizeMode(QQuickWidget::SizeRootObjectToView);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(qw);

    connect(catalog_, &IndexCatalog::useIndexRequested, models_, &ModelService::changeIndex);

    connect(models_,
            &ModelService::indexChangeFinished,
            this,
            [this](const QString &directory, bool ok, const QString &message) {
                if (ok)
                    catalog_->confirmUse(directory, models_->isLoaded());
                else
                    QMessageBox::warning(this, "Index not loaded", message);
            });
    connect(catalog_,
            &IndexCatalog::compatibilityChecked,
            models_,
            &ModelService::refreshIndexCompatibility);
    connect(catalog_, &IndexCatalog::errorOccurred, this, [this](const QString &message) {
        QMessageBox::warning(this, "Index catalogue", message);
    });
    qw->setSource(QUrl("qrc:/qml/DownloadPage.qml"));
}
