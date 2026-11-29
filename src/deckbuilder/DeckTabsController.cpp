#include "DeckTabsController.h"
#include <QMessageBox>
#include <QScopeGuard>
#include <QWidget>

DeckTabsController::DeckTabsController(DeckBuilderController *builder, QObject *parent)
    : QObject(parent), builder_(builder)
{
    Q_ASSERT(builder_);
    Tab first;
    first.id = QString::number(nextId_++);
    first.session = builder_->captureSession();
    tabs_.append(first);
    connect(builder_, &DeckBuilderController::stateChanged, this, &DeckTabsController::tabsChanged);
    connect(builder_, &DeckBuilderController::deckChanged, this, &DeckTabsController::tabsChanged);
}

QVariantList DeckTabsController::tabs() const
{
    QVariantList result;
    for (int i = 0; i < tabs_.size(); ++i) {
        const auto &tab = tabs_[i];
        const bool current = builder_ && i == active_;
        result.append(QVariantMap{
            {"id", tab.id},
            {"name", current ? builder_->deckName() : tab.session.value("name").toString()},
            {"dirty", current ? builder_->dirty() : tab.session.value("dirty").toBool()}});
    }
    return result;
}

QString DeckTabsController::activeDeckTabId() const
{
    return tabs_.isEmpty() ? QString() : tabs_[active_].id;
}

bool DeckTabsController::tabNavigationEnabled() const
{
    return builder_ && !changing_ && !builder_->exporting() && !builder_->editionChangePending();
}

int DeckTabsController::indexOf(const QString &id) const
{
    for (int i = 0; i < tabs_.size(); ++i)
        if (tabs_[i].id == id) return i;
    return -1;
}

void DeckTabsController::snapshotActive(const QVariantMap &view)
{
    auto &tab = tabs_[active_];
    tab.session = builder_->captureSession();
    if (!view.isEmpty()) tab.view = view;
}

void DeckTabsController::loadIndex(int index)
{
    active_ = index;
    const Tab tab = tabs_[index];
    builder_->restoreSession(tab.session);
    emit deckTabActivated(tab.view);
}

DeckTabsController::Tab DeckTabsController::emptyTab() const
{
    const QVariantMap current = builder_->captureSession();
    Tab tab;
    tab.session = {{"name", "My Deck"}, {"edition", builder_->edition()},
                   {"language", builder_->language()}, {"titles", builder_->titles()},
                   {"catalogueNotice", builder_->catalogueNotice()},
                   {"cataloguePending", current.value("cataloguePending")}};
    return tab;
}

QString DeckTabsController::createDeckTab(const QVariantMap &viewState)
{
    if (!tabNavigationEnabled()) return {};
    changing_ = true;
    const auto finish = qScopeGuard([this] { changing_ = false; emit tabsChanged(); });
    snapshotActive(viewState);
    Tab tab = emptyTab();
    tab.id = QString::number(nextId_++);
    tab.session["name"] = QStringLiteral("Deck %1").arg(tab.id);
    emit deckTabAboutToChange();
    tabs_.append(tab);
    loadIndex(int(tabs_.size()) - 1);
    return tab.id;
}

bool DeckTabsController::activateDeckTab(const QString &id, const QVariantMap &viewState)
{
    const int index = indexOf(id);
    if (index < 0 || !tabNavigationEnabled()) return false;
    if (index == active_) return true;
    changing_ = true;
    const auto finish = qScopeGuard([this] { changing_ = false; emit tabsChanged(); });
    snapshotActive(viewState);
    emit deckTabAboutToChange();
    loadIndex(index);
    return true;
}

bool DeckTabsController::confirmClose(Tab &tab)
{
    if (!tab.session.value("dirty").toBool() || tab.session.value("entries").toList().isEmpty())
        return true;
    auto *dialogParent = qobject_cast<QWidget *>(parent());
    QMessageBox box(QMessageBox::Warning, "Close deck",
                    QStringLiteral("Save changes to '%1' before closing?")
                        .arg(tab.session.value("name").toString()),
                    QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel, dialogParent);
    box.setDefaultButton(QMessageBox::Save);
    box.setEscapeButton(QMessageBox::Cancel);
    const int answer = box.exec();
    if (answer == QMessageBox::Discard) return true;
    if (answer != QMessageBox::Save) return false;
    if (!builder_->saveSession(tab.session, tab.id == activeDeckTabId())) return false;
    tab.session["dirty"] = false;
    return true;
}

bool DeckTabsController::closeDeckTab(const QString &id, const QVariantMap &viewState)
{
    const int index = indexOf(id);
    if (index < 0 || !tabNavigationEnabled()) return false;
    changing_ = true;
    emit tabsChanged();
    const auto finish = qScopeGuard([this] { changing_ = false; emit tabsChanged(); });
    snapshotActive(viewState);
    if (!confirmClose(tabs_[index])) return false;
    if (index != active_) {
        tabs_.removeAt(index);
        if (index < active_) --active_;
        return true;
    }
    emit deckTabAboutToChange();
    tabs_.removeAt(index);
    if (tabs_.isEmpty()) {
        Tab tab = emptyTab();
        tab.id = QString::number(nextId_++);
        tabs_.append(tab);
    }
    loadIndex(qMin(index, int(tabs_.size()) - 1));
    return true;
}

bool DeckTabsController::confirmAllDeckTabs()
{
    if (!tabNavigationEnabled()) {
        QMessageBox::information(qobject_cast<QWidget *>(parent()), "Deck builder",
                                 "Finish or cancel the current deck operation first.");
        return false;
    }
    changing_ = true;
    emit tabsChanged();
    const auto finish = qScopeGuard([this] { changing_ = false; emit tabsChanged(); });
    snapshotActive({});
    for (auto &tab : tabs_)
        if (!confirmClose(tab)) return false;
    return true;
}
