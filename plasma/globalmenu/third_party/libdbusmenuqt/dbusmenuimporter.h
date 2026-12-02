/* This file is part of the dbusmenu-qt library
    SPDX-FileCopyrightText: 2009 Canonical
    SPDX-FileContributor: Aurelien Gateau <aurelien.gateau@canonical.com>

    Modified by the Platinum theme on 2026-12-01 and 2026-12-02.

    SPDX-License-Identifier: LGPL-2.0-or-later
*/
#pragma once

#include <QObject>

class QAction;
class QDBusPendingCallWatcher;
class QIcon;
class QMenu;

class DBusMenuImporterPrivate;

class DBusMenuImporter : public QObject
{
    Q_OBJECT
public:
    DBusMenuImporter(const QString &service, const QString &path, QObject *parent = nullptr);
    ~DBusMenuImporter() override;

    QAction *actionForId(int id) const;
    QMenu *menu() const;
    bool submenuIsStale(const QAction *heading) const;

public Q_SLOTS:
    void updateMenu();
    void updateMenu(QMenu *menu);
    // Fetch submenus whose items still have IDs from before a renumber.
    void refreshStaleMenus(bool retryFailed = false);

Q_SIGNALS:
    void menuUpdated(QMenu *);
    void actionActivationRequested(QAction *);

protected:
    virtual QMenu *createMenu(QWidget *parent);
    // Around bulk changes to a visible menu, so a subclass can relayout it
    // once (#445). beginMenuChange() returns true if it started a batch, and
    // endMenuChange() is then called with the same menu.
    virtual bool beginMenuChange(QMenu *menu);
    virtual void endMenuChange(QMenu *menu);
    virtual QIcon iconForName(const QString &);
    virtual void actionActivated(int id);
    void sendClickedEvent(int id);

private Q_SLOTS:
    void slotMenuAboutToShow();
    void slotMenuAboutToHide();
    void slotItemActivationRequested(int id, uint timestamp);
    void processPendingLayoutUpdates();
    void slotLayoutUpdated(uint revision, int parentId);

private:
    void requestMenuUpdate(QMenu *menu, QAction *loading);
    void slotAboutToShowDBusCallFinished(QDBusPendingCallWatcher *watcher, QAction *loading);
    void slotGetLayoutFinished(QDBusPendingCallWatcher *watcher, QAction *loading, quint64 requestSequence);
    Q_DISABLE_COPY(DBusMenuImporter)
    DBusMenuImporterPrivate *const d;
    friend class DBusMenuImporterPrivate;

    Q_PRIVATE_SLOT(d, void slotItemsPropertiesUpdated(const DBusMenuItemList &updatedList, const DBusMenuItemKeysList &removedList))
};
