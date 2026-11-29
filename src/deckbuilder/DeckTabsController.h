#pragma once
#include <QObject>
#include <QPointer>
#include <QVariantList>
#include <QVariantMap>
#include <QVector>
#include "DeckBuilderController.h"

class DeckTabsController final : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantList tabs READ tabs NOTIFY tabsChanged)
    Q_PROPERTY(QString activeDeckTabId READ activeDeckTabId NOTIFY tabsChanged)
    Q_PROPERTY(bool tabNavigationEnabled READ tabNavigationEnabled NOTIFY tabsChanged)
public:
    explicit DeckTabsController(DeckBuilderController *builder, QObject *parent = nullptr);
    QVariantList tabs() const;
    QString activeDeckTabId() const;
    bool tabNavigationEnabled() const;
    Q_INVOKABLE QString createDeckTab(const QVariantMap &viewState = {});
    Q_INVOKABLE bool activateDeckTab(const QString &id, const QVariantMap &viewState = {});
    Q_INVOKABLE bool closeDeckTab(const QString &id, const QVariantMap &viewState = {});
    bool confirmAllDeckTabs();
signals:
    void tabsChanged();
    void deckTabAboutToChange();
    void deckTabActivated(const QVariantMap &viewState);
private:
    struct Tab {
        QString id;
        QVariantMap session;
        QVariantMap view;
    };
    QPointer<DeckBuilderController> builder_;
    QVector<Tab> tabs_;
    int active_ = 0;
    quint64 nextId_ = 1;
    bool changing_ = false;
    int indexOf(const QString &id) const;
    void snapshotActive(const QVariantMap &view);
    void loadIndex(int index);
    Tab emptyTab() const;
    bool confirmClose(Tab &tab);
};
