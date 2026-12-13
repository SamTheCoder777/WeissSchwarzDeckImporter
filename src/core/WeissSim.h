#pragma once
#include <QStringList>
#include <functional>
class QWidget;
class QAction;
namespace WeissSim {
void setSettingsAction(QAction *action);
QWidget *settingsRow(QWidget *parent, const QString &root,
                     std::function<void(QString)> save);
bool exportDeck(QWidget *parent, const QString &root, QString name,
                const QStringList &copies);
}
