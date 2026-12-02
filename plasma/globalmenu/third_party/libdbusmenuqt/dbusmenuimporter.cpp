/* This file is part of the dbusmenu-qt library
    SPDX-FileCopyrightText: 2009 Canonical
    SPDX-FileContributor: Aurelien Gateau <aurelien.gateau@canonical.com>

    Modified by the Platinum theme on 2026-11-30, 2026-12-01 and 2026-12-02.

    SPDX-License-Identifier: LGPL-2.0-or-later
*/
#include "dbusmenuimporter.h"

#include "debug.h"

#include <KLocalizedString>

#include <QActionGroup>
#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusError>
#include <QDBusInterface>
#include <QDBusReply>
#include <QDBusVariant>
#include <QDeadlineTimer>
#include <QDebug>
#include <QFont>
#include <QMenu>
#include <QPointer>
#include <QSet>
#include <QTime>
#include <QTimer>
#include <QToolButton>
#include <QWidgetAction>
#include <algorithm>
#include <array>
#include <utility>
#include <vector>

#include "dbusmenushortcut_p.h"
#include "dbusmenutypes_p.h"
#include "utils_p.h"

#include "dbusmenu_interface.h"

#ifdef BENCHMARK
static QTime sChrono;
#endif

#define DMRETURN_IF_FAIL(cond) \
    if (!(cond)) { \
        qCWarning(DBUSMENUQT) << "Condition failed: " #cond; \
        return; \
    }

static constexpr const char *DBUSMENU_PROPERTY_ID = "_dbusmenu_id";
static constexpr const char *DBUSMENU_PROPERTY_ICON_NAME = "_dbusmenu_icon_name";
static constexpr const char *DBUSMENU_PROPERTY_ICON_DATA = "_dbusmenu_icon_data";

// Platinum (#440): some exporters, such as Firefox through libdbusmenu-glib,
// rebuild their whole tree with new IDs when a folder is first filled. Items
// whose IDs vanish are matched to the incoming unknown IDs and kept, so open
// menus and borrowed popup actions survive the renumber.
static constexpr int RENUMBER_WAIT_MS = 250;

static QString plainMenuLabel(const QString &text)
{
    if (!text.contains(QLatin1Char('&'))) {
        return text;
    }
    QString plain;
    plain.reserve(text.size());
    for (qsizetype i = 0; i < text.size(); ++i) {
        if (text.at(i) != QLatin1Char('&')) {
            plain.append(text.at(i));
        } else if (i + 1 < text.size() && text.at(i + 1) == QLatin1Char('&')) {
            plain.append(QLatin1Char('&'));
            ++i;
        }
    }
    return plain;
}

// libdbusmenu-glib's reply for an ID that is not (or no longer) in its tree.
static bool isUnknownIdError(const QDBusError &error)
{
    return error.isValid() && error.message().contains(QLatin1String("does not refer to a menu item"));
}

// Match the explicit action types first (#451). A known folder whose
// "children-display" libdbusmenu-glib dropped can match in a second pass.
struct ItemSignature {
    QString label;
    bool separator = false;
    bool submenu = false;
    int toggle = 0; // 0 none, 1 checkmark, 2 radio
    bool operator==(const ItemSignature &other) const
    {
        return separator == other.separator && submenu == other.submenu && toggle == other.toggle && label == other.label;
    }
};

static size_t qHash(const ItemSignature &signature, size_t seed = 0)
{
    return qHashMulti(seed, signature.label, signature.separator, signature.submenu, signature.toggle);
}

// Pairs each incoming signature with an unused previous item that has the same
// signature, the k-th occurrence with the k-th occurrence. Items keep their
// identity when they move or the whole list is reordered, duplicates keep
// their order, and it costs O(n + m) time and memory (#445).
static std::vector<std::pair<qsizetype, qsizetype>> alignSignatures(const QList<ItemSignature> &incoming,
                                                                    const QList<ItemSignature> &previous)
{
    std::vector<std::pair<qsizetype, qsizetype>> pairs;
    if (incoming.isEmpty() || previous.isEmpty()) {
        return pairs;
    }
    if (incoming == previous) {
        // Unchanged order, as in every logged Firefox renumber: no hashing.
        pairs.reserve(static_cast<size_t>(incoming.size()));
        for (qsizetype i = 0; i < incoming.size(); ++i) {
            pairs.emplace_back(i, i);
        }
        return pairs;
    }
    QHash<ItemSignature, QList<qsizetype>> positions;
    positions.reserve(previous.size());
    for (qsizetype j = 0; j < previous.size(); ++j) {
        positions[previous.at(j)].append(j);
    }
    QHash<ItemSignature, qsizetype> used;
    pairs.reserve(static_cast<size_t>(std::min(incoming.size(), previous.size())));
    for (qsizetype i = 0; i < incoming.size(); ++i) {
        const auto found = positions.constFind(incoming.at(i));
        if (found == positions.constEnd()) {
            continue;
        }
        qsizetype &next = used[incoming.at(i)];
        if (next < found->size()) {
            pairs.emplace_back(i, found->at(next++));
        }
    }
    return pairs;
}

static QAction *createKdeTitle(QAction *action, QWidget *parent)
{
    auto *titleWidget = new QToolButton(nullptr);
    QFont font = titleWidget->font();
    font.setBold(true);
    titleWidget->setFont(font);
    titleWidget->setText(action->text());
    titleWidget->setDown(true);
    titleWidget->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);

    auto *titleAction = new QWidgetAction(parent);
    titleAction->setDefaultWidget(titleWidget);
    titleAction->setProperty(DBUSMENU_PROPERTY_ICON_NAME, action->property(DBUSMENU_PROPERTY_ICON_NAME));
    titleAction->setProperty(DBUSMENU_PROPERTY_ICON_DATA, action->property(DBUSMENU_PROPERTY_ICON_DATA));
    QObject::connect(titleAction, &QAction::changed, titleWidget, [titleAction, titleWidget] {
        titleWidget->setIcon(titleAction->icon());
    });
    titleAction->setIcon(action->icon());
    return titleAction;
}

class DBusMenuImporterPrivate
{
public:
    DBusMenuImporter *q;

    DBusMenuInterface *m_interface;
    QMenu *m_menu = nullptr;
    using ActionForId = QMap<int, QAction *>;
    ActionForId m_actionForId;
    // A heading may temporarily present the applet's shared popup. Ownership
    // always follows the original exported submenu.
    QHash<int, QMenu *> m_ownedSubmenus;
    QHash<int, QPointer<QAction>> m_loadingActions;
    struct AppliedLayout {
        quint32 revision = 0;
        quint64 sequence = 0;
    };
    QHash<int, AppliedLayout> m_appliedLayouts;
    quint64 m_layoutRequestSequence = 0;
    QTimer m_pendingLayoutUpdateTimer;

    QSet<int> m_pendingLayoutUpdates;

    // A visible "Loading…" submenu whose ID the exporter no longer knows.
    // It stays open until a renumber moves it to its new ID (#440).
    struct RenumberWait {
        QPointer<QAction> loading;
        QDeadlineTimer deadline;
    };
    QHash<int, RenumberWait> m_renumberWaits;
    QTimer m_renumberWaitTimer;
    // Loaded submenus whose children still carry pre-renumber IDs (#441).
    // An ID stays here until a layout for it is applied (#444).
    QSet<int> m_staleSubmenus;
    // Submenus that have had a layout applied, tracked explicitly because an
    // open heading's items live in the applet's shared popup (#443).
    QSet<int> m_loadedSubmenus;
    // Submenus with a GetLayout in flight. A renumber drops its reply, so the
    // submenu must be fetched again under the new ID (#443).
    // Maps to the request sequence of the newest GetLayout in flight.
    QHash<int, quint64> m_inFlightLayouts;
    // A Search prefetch or an open without a successful refresh leaves a
    // layout to fetch the next time the submenu opens.
    QSet<int> m_refreshOnOpen;
    // For opens that require a layout, only a request issued after this
    // sequence can satisfy the open (#450, #452).
    QHash<int, quint64> m_openedSequence;
    // Failed fetches are retried on a new Search or when the submenu opens.
    QSet<int> m_staleFetchFailed;
    QDeadlineTimer m_eagerStaleRefresh; // default: already expired
    // A disabled "(Empty)" line in a visible submenu that loaded no items.
    QHash<int, QPointer<QAction>> m_emptyActions;

    void showEmptyPlaceholder(int id, QMenu *menu)
    {
        if (id == 0 || !menu->isVisible() || !menu->isEmpty()) {
            return;
        }
        // Owned by the exported submenu, not by whichever menu shows it (the
        // applet's long-lived shared popup for an open heading) (#446).
        QObject *owner = m_ownedSubmenus.value(id);
        auto *empty = new QAction(i18nd("plasma_applet_platinum.globalmenu", "(Empty)"), owner ? owner : menu);
        empty->setEnabled(false);
        menu->addAction(empty);
        m_emptyActions.insert(id, empty);
    }

    void removeEmptyPlaceholder(int id, QMenu *menu)
    {
        if (const QPointer<QAction> empty = m_emptyActions.take(id)) {
            menu->removeAction(empty);
            empty->deleteLater();
        }
    }

    ItemSignature signatureForLayout(const QVariantMap &map) const
    {
        ItemSignature signature;
        signature.separator = map.value(QStringLiteral("type")).toString() == QLatin1String("separator");
        if (!signature.separator) {
            signature.label = plainMenuLabel(swapMnemonicChar(map.value(QStringLiteral("label")).toString(), u'_', u'&'));
        }
        const QString toggleType = map.value(QStringLiteral("toggle-type")).toString();
        signature.toggle = toggleType.isEmpty() ? 0 : (toggleType == QLatin1String("radio") ? 2 : 1);
        signature.submenu = map.value(QStringLiteral("children-display")).toString() == QLatin1String("submenu");
        return signature;
    }

    ItemSignature signatureForAction(int id, const QAction *action) const
    {
        ItemSignature signature;
        signature.separator = action->isSeparator();
        if (!signature.separator) {
            signature.label = plainMenuLabel(action->text());
        }
        signature.submenu = m_ownedSubmenus.contains(id);
        signature.toggle = !action->isCheckable() ? 0 : (action->actionGroup() ? 2 : 1);
        return signature;
    }

    // Moves an action to the exporter's new ID. Returns true when its submenu
    // must be fetched under that ID now: it is visible (or holds a visible
    // submenu), loading or waiting. A hidden submenu that was loaded, stale or
    // fetching is only marked stale and is fetched when next opened or
    // searched (#441), so a renumber costs one GetLayout per visible submenu.
    bool rekeyAction(int oldId, int newId, QAction *action)
    {
        m_actionForId.remove(oldId);
        m_actionForId.insert(newId, action);
        action->setProperty(DBUSMENU_PROPERTY_ID, newId);
        m_appliedLayouts.remove(oldId);
        m_pendingLayoutUpdates.remove(oldId);
        const bool loaded = m_loadedSubmenus.remove(oldId);
        const bool stale = m_staleSubmenus.remove(oldId);
        const bool inFlight = m_inFlightLayouts.remove(oldId) > 0; // its reply will be dropped
        if (m_openedSequence.contains(oldId)) {
            m_openedSequence.insert(newId, m_openedSequence.take(oldId));
        }
        m_staleFetchFailed.remove(oldId);
        m_refreshOnOpen.remove(oldId);
        bool needsLayoutNow = false;
        if (QMenu *owned = m_ownedSubmenus.take(oldId)) {
            m_ownedSubmenus.insert(newId, owned);
        }
        if (const auto loading = m_loadingActions.take(oldId)) {
            m_loadingActions.insert(newId, loading);
            needsLayoutNow = true;
        }
        if (m_renumberWaits.remove(oldId) > 0) {
            needsLayoutNow = true;
        }
        if (const auto empty = m_emptyActions.take(oldId)) {
            m_emptyActions.insert(newId, empty);
        }
        if (!m_ownedSubmenus.contains(newId)) {
            return false;
        }
        if (loaded) {
            m_loadedSubmenus.insert(newId);
        }
        const bool hasContent = loaded || stale || inFlight;
        // Stays stale until a layout for the new ID is applied, even when it
        // is fetched right away, so a failed fetch is retried on reopen (#448).
        if (hasContent || needsLayoutNow) {
            m_staleSubmenus.insert(newId);
        }
        if (needsLayoutNow || isShowing(newId)) {
            return true;
        }
        if (hasContent && !m_eagerStaleRefresh.hasExpired()) {
            m_refreshOnOpen.insert(newId);
            return true;
        }
        return false;
    }

    // True when the submenu, or any submenu nested in it, is on screen: the
    // open path must reach its new IDs even if a parent is hidden.
    bool isShowing(int id) const
    {
        const QMenu *shown = menuForId(id);
        if (shown && shown->isVisible()) {
            return true;
        }
        const QMenu *owned = m_ownedSubmenus.value(id);
        if (!owned) {
            return false;
        }
        const auto nested = owned->findChildren<QMenu *>();
        return std::any_of(nested.cbegin(), nested.cend(), [](const QMenu *menu) {
            return menu->isVisible();
        });
    }

    // Fetches every stale submenu now, and for a short while also the stale
    // submenus their replies uncover, so Search triggers current IDs.
    void refreshStaleSubmenus(bool retryFailed)
    {
        if (retryFailed) {
            m_staleFetchFailed.clear();
        }
        if (m_staleSubmenus.isEmpty()) {
            return;
        }
        m_eagerStaleRefresh = QDeadlineTimer(250);
        // IDs stay stale until their layout is applied, so a failed fetch is
        // retried later (#444). Skip ones already being fetched.
        const QSet<int> stale = m_staleSubmenus;
        for (int id : stale) {
            if (m_ownedSubmenus.contains(id) && !m_inFlightLayouts.contains(id) && !m_staleFetchFailed.contains(id)) {
                if (!isShowing(id)) {
                    m_refreshOnOpen.insert(id);
                }
                refresh(id, m_loadingActions.value(id));
            }
        }
    }

    // Rekeys the parent's actions whose IDs are absent from the incoming
    // layout to incoming IDs that are unknown, when their signatures align.
    // Exporters with stable IDs return before doing any work.
    QList<int> rekeyRenumberedChildren(int parentId, QMenu *menu, QMenu *owner, const QList<DBusMenuLayoutItem> &children, const QSet<int> &incomingIds)
    {
        QList<qsizetype> unknown;
        QList<ItemSignature> unknownSignatures;
        QSet<int> seen;
        for (qsizetype i = 0; i < children.size(); ++i) {
            const DBusMenuLayoutItem &item = children.at(i);
            // Malformed layouts: child ID 0 is the root and IDs must be unique
            // (#447). KDE titles are always recreated (actionNeedsRecreate).
            if (item.id <= 0 || seen.contains(item.id)) {
                continue;
            }
            seen.insert(item.id);
            if (!m_actionForId.contains(item.id) && !item.properties.value(QStringLiteral("x-kde-title")).toBool()) {
                unknown.append(i);
                unknownSignatures.append(signatureForLayout(item.properties));
            }
        }
        if (unknown.isEmpty()) {
            return {};
        }

        QList<QAction *> candidates;
        QList<int> candidateIds;
        QList<ItemSignature> candidateSignatures;
        const QAction *loading = m_loadingActions.value(parentId);
        const auto actions = menu->actions();
        for (QAction *action : actions) {
            const int id = action->property(DBUSMENU_PROPERTY_ID).toInt();
            if (action == loading || incomingIds.contains(id) || m_actionForId.value(id) != action || action->parent() != owner
                || qobject_cast<QWidgetAction *>(action)) {
                continue;
            }
            candidates.append(action);
            candidateIds.append(id);
            candidateSignatures.append(signatureForAction(id, action));
        }
        if (candidates.isEmpty()) {
            return {};
        }

        auto pairs = alignSignatures(unknownSignatures, candidateSignatures);
        if (pairs.size() < static_cast<size_t>(unknown.size()) && pairs.size() < static_cast<size_t>(candidates.size())) {
            std::vector<bool> incomingMatched(unknown.size(), false);
            std::vector<bool> candidateMatched(candidates.size(), false);
            const auto incomingId = [&](qsizetype i) {
                return children.at(unknown.at(i)).id;
            };
            const int idShift = pairs.empty() ? 0 : incomingId(pairs.front().first) - candidateIds.at(pairs.front().second);
            bool consistentShift = pairs.size() >= 2;
            for (const auto &[incomingIndex, candidateIndex] : pairs) {
                incomingMatched[incomingIndex] = true;
                candidateMatched[candidateIndex] = true;
                consistentShift &= incomingId(incomingIndex) - candidateIds.at(candidateIndex) == idShift;
            }
            QList<qsizetype> looseIncoming;
            QList<ItemSignature> looseIncomingSignatures;
            for (qsizetype i = 0; i < unknown.size(); ++i) {
                if (!incomingMatched[i] && !unknownSignatures.at(i).submenu) {
                    looseIncoming.append(i);
                    looseIncomingSignatures.append(unknownSignatures.at(i));
                }
            }
            QList<qsizetype> looseCandidates;
            QList<ItemSignature> looseCandidateSignatures;
            QList<qsizetype> unloadedFolders;
            for (qsizetype j = 0; j < candidates.size(); ++j) {
                if (candidateMatched[j] || !candidateSignatures.at(j).submenu) {
                    continue;
                }
                const int id = candidateIds.at(j);
                // The cached contents can still be populated when the
                // exporter drops the marker for a newly emptied folder.
                if (m_loadedSubmenus.contains(id) || m_loadingActions.contains(id) || isShowing(id)) {
                    ItemSignature relaxed = candidateSignatures.at(j);
                    relaxed.submenu = false;
                    looseCandidates.append(j);
                    looseCandidateSignatures.append(relaxed);
                } else if (consistentShift) {
                    unloadedFolders.append(j);
                }
            }
            for (const auto &[i, j] : alignSignatures(looseIncomingSignatures, looseCandidateSignatures)) {
                const qsizetype incomingIndex = looseIncoming.at(i);
                incomingMatched[incomingIndex] = true;
                pairs.emplace_back(incomingIndex, looseCandidates.at(j));
            }
            // For an unopened folder, a same-named plain item is ambiguous.
            // Reuse the folder only if its ID moved by the same amount as the
            // explicitly matched siblings (#442, #456).
            if (!unloadedFolders.isEmpty()) {
                QHash<qint64, qsizetype> remainingIds;
                for (qsizetype i : looseIncoming) {
                    if (!incomingMatched[i]) {
                        remainingIds.insert(incomingId(i), i);
                    }
                }
                for (qsizetype j : unloadedFolders) {
                    const auto i = remainingIds.constFind(static_cast<qint64>(candidateIds.at(j)) + idShift);
                    ItemSignature relaxed = candidateSignatures.at(j);
                    relaxed.submenu = false;
                    if (i != remainingIds.constEnd() && relaxed == unknownSignatures.at(i.value())) {
                        pairs.emplace_back(i.value(), j);
                    }
                }
            }
        }

        QList<int> needsLayout;
        for (const auto &[incomingIndex, candidateIndex] : pairs) {
            const int newId = children.at(unknown.at(incomingIndex)).id;
            if (rekeyAction(candidateIds.at(candidateIndex), newId, candidates.at(candidateIndex))) {
                needsLayout.append(newId);
            }
        }
        return needsLayout;
    }

    bool beginRenumberWait(int id, QAction *loading)
    {
        if (!loading || m_loadingActions.value(id) != loading) {
            return false;
        }
        m_renumberWaits.insert(id, {loading, QDeadlineTimer(RENUMBER_WAIT_MS)});
        scheduleRenumberWaitTimer();
        return true;
    }

    void scheduleRenumberWaitTimer()
    {
        if (m_renumberWaits.isEmpty()) {
            m_renumberWaitTimer.stop();
            return;
        }
        qint64 next = RENUMBER_WAIT_MS;
        for (const RenumberWait &wait : std::as_const(m_renumberWaits)) {
            next = std::min(next, wait.deadline.remainingTime());
        }
        m_renumberWaitTimer.start(static_cast<int>(std::max<qint64>(0, next)));
    }

    // No renumber arrived: behave as for any failed load.
    void expireRenumberWaits()
    {
        QList<std::pair<int, QPointer<QAction>>> expired;
        for (auto it = m_renumberWaits.begin(); it != m_renumberWaits.end();) {
            if (it->deadline.hasExpired()) {
                expired.append({it.key(), it->loading});
                it = m_renumberWaits.erase(it);
            } else {
                ++it;
            }
        }
        for (const auto &[id, loading] : std::as_const(expired)) {
            if (QMenu *menu = menuForId(id)) {
                finishLoading(id, menu, loading);
                Q_EMIT q->menuUpdated(menu);
            }
        }
        scheduleRenumberWaitTimer();
    }

    static bool isOlderRevision(quint32 incoming, quint32 applied)
    {
        return incoming != applied && static_cast<quint32>(applied - incoming) < 0x80000000u;
    }

    bool isStaleLayout(int id, quint32 revision, quint64 sequence) const
    {
        const auto it = m_appliedLayouts.constFind(id);
        if (it == m_appliedLayouts.constEnd()) {
            return false;
        }
        return isOlderRevision(revision, it->revision) || (revision == it->revision && sequence < it->sequence);
    }

    QDBusPendingCallWatcher *refresh(int id, QPointer<QAction> loading = {})
    {
        const quint64 sequence = ++m_layoutRequestSequence;
        auto call = m_interface->GetLayout(id, 1, QStringList());
        auto *watcher = new QDBusPendingCallWatcher(call, q);
        watcher->setProperty(DBUSMENU_PROPERTY_ID, id);
        QPointer<QAction> heading = m_actionForId.value(id);
        if (id != 0) {
            m_inFlightLayouts.insert(id, sequence);
        }
        QObject::connect(watcher, &QDBusPendingCallWatcher::finished, q, [this, id, heading, watcher, loading, sequence] {
            if (id == 0 || (heading && m_actionForId.value(id) == heading)) {
                if (m_inFlightLayouts.value(id) == sequence) {
                    m_inFlightLayouts.remove(id);
                }
                q->slotGetLayoutFinished(watcher, loading, sequence);
            } else {
                watcher->deleteLater();
            }
        });
        return watcher;
    }

    void forgetAction(int id, QAction *action)
    {
        if (m_actionForId.value(id) == action) {
            m_actionForId.remove(id);
            m_ownedSubmenus.remove(id);
            m_loadingActions.remove(id);
            m_appliedLayouts.remove(id);
            m_renumberWaits.remove(id);
            if (const QPointer<QAction> empty = m_emptyActions.take(id)) {
                empty->deleteLater();
            }
            m_staleSubmenus.remove(id);
            m_loadedSubmenus.remove(id);
            m_inFlightLayouts.remove(id);
            m_refreshOnOpen.remove(id);
            m_openedSequence.remove(id);
            m_staleFetchFailed.remove(id);
        }
    }

    void retireAction(int id, QAction *action)
    {
        if (m_actionForId.value(id) == action) {
            if (QMenu *owned = m_ownedSubmenus.value(id)) {
                const auto descendants = owned->findChildren<QAction *>();
                for (QAction *child : descendants) {
                    forgetAction(child->property(DBUSMENU_PROPERTY_ID).toInt(), child);
                }
                owned->deleteLater();
            }
            forgetAction(id, action);
        }
        action->deleteLater();
    }

    bool actionNeedsRecreate(int id, QAction *action, const QVariantMap &map) const
    {
        const bool wantSeparator = map.value(QStringLiteral("type")).toString() == QLatin1String("separator");
        if (wantSeparator != action->isSeparator()) {
            return true;
        }

        // An item that gains a submenu is recreated with one. An existing
        // folder keeps its submenu when "children-display" disappears, which
        // libdbusmenu-glib does whenever a folder becomes empty.
        const bool wantSubmenu = map.value(QStringLiteral("children-display")).toString() == QLatin1String("submenu");
        if (wantSubmenu && !m_ownedSubmenus.contains(id)) {
            return true;
        }

        const QString toggleType = map.value(QStringLiteral("toggle-type")).toString();
        const bool wantCheckable = !toggleType.isEmpty();
        const bool wantRadio = toggleType == QLatin1String("radio");
        if (wantCheckable != action->isCheckable() || wantRadio != (action->actionGroup() != nullptr)) {
            return true;
        }

        const bool wantKdeTitle = map.value(QStringLiteral("x-kde-title")).toBool();
        const bool isKdeTitle = qobject_cast<QWidgetAction *>(action) != nullptr;
        return wantKdeTitle || isKdeTitle;
    }

    void syncActionFromLayout(QAction *action, const QVariantMap &map)
    {
        static constexpr std::array<QLatin1StringView, 7> mutableProperties = {
            QLatin1StringView("label"),
            QLatin1StringView("enabled"),
            QLatin1StringView("toggle-state"),
            QLatin1StringView("icon-name"),
            QLatin1StringView("icon-data"),
            QLatin1StringView("visible"),
            QLatin1StringView("shortcut"),
        };

        bool iconSourcesChanged = false;
        for (const QLatin1StringView key : mutableProperties) {
            const QString keyStr(key);
            if (!map.contains(keyStr)) {
                updateActionProperty(action, keyStr, QVariant(), iconSourcesChanged);
            }
        }

        for (auto it = map.constBegin(); it != map.constEnd(); ++it) {
            const QString &key = it.key();
            if (key == QLatin1String("type") || key == QLatin1String("toggle-type")
                || key == QLatin1String("children-display") || key == QLatin1String("x-kde-title")) {
                continue;
            }
            updateActionProperty(action, key, it.value(), iconSourcesChanged);
        }
        if (iconSourcesChanged) {
            resolveActionIcon(action);
        }
    }

    // A failed load closes an empty submenu. A successful empty layout keeps
    // it open with "(Empty)" instead (hideIfEmpty false).
    void finishLoading(int id, QMenu *menu, QAction *loading, bool hideIfEmpty = true)
    {
        if (loading && m_loadingActions.value(id) == loading) {
            m_loadingActions.remove(id);
            menu->removeAction(loading);
            loading->deleteLater();
            if (hideIfEmpty && menu->isEmpty()) {
                menu->hide();
            }
        }
    }

    QMenu *createMenu(QWidget *parent)
    {
        return q->createMenu(parent);
    }

    QAction *createAction(int id, const QVariantMap &_map, QWidget *parent)
    {
        QVariantMap map = _map;
        auto *action = new QAction(parent);
        action->setProperty(DBUSMENU_PROPERTY_ID, id);

        QString type = map.take(QStringLiteral("type")).toString();
        if (type == QLatin1String("separator")) {
            action->setSeparator(true);
        }

        if (map.take(QStringLiteral("children-display")).toString() == QLatin1String("submenu")) {
            QMenu *menu = createMenu(parent);
            action->setMenu(menu);
        }

        QString toggleType = map.take(QStringLiteral("toggle-type")).toString();
        if (!toggleType.isEmpty()) {
            action->setCheckable(true);
            if (toggleType == QLatin1String("radio")) {
                auto *group = new QActionGroup(action);
                group->addAction(action);
            }
        }

        bool isKdeTitle = map.take(QStringLiteral("x-kde-title")).toBool();
        syncActionFromLayout(action, map);

        if (isKdeTitle) {
            QAction *title = createKdeTitle(action, parent);
            title->setProperty(DBUSMENU_PROPERTY_ID, id);
            delete action;
            action = title;
        }

        return action;
    }

    void updateActionProperty(QAction *action, const QString &key, const QVariant &value, bool &iconSourcesChanged)
    {
        if (key == QLatin1String("label")) {
            updateActionLabel(action, value);
        } else if (key == QLatin1String("enabled")) {
            updateActionEnabled(action, value);
        } else if (key == QLatin1String("toggle-state")) {
            updateActionChecked(action, value);
        } else if (key == QLatin1String("icon-name")) {
            iconSourcesChanged |= storeIconSource(action, DBUSMENU_PROPERTY_ICON_NAME, value);
        } else if (key == QLatin1String("icon-data")) {
            iconSourcesChanged |= storeIconSource(action, DBUSMENU_PROPERTY_ICON_DATA, value);
        } else if (key == QLatin1String("visible")) {
            updateActionVisible(action, value);
        } else if (key == QLatin1String("shortcut")) {
            updateActionShortcut(action, value);
        } else {
            qDebug(DBUSMENUQT) << "Unhandled property update" << key;
        }
    }

    void updateActionLabel(QAction *action, const QVariant &value)
    {
        QString text = swapMnemonicChar(value.toString(), u'_', u'&');
        action->setText(text);
    }

    void updateActionEnabled(QAction *action, const QVariant &value)
    {
        action->setEnabled(value.isValid() ? value.toBool() : true);
    }

    void updateActionChecked(QAction *action, const QVariant &value)
    {
        if (action->isCheckable()) {
            const bool checked = value.isValid() && value.toInt() == 1;
            if (!checked && action->actionGroup() && action->actionGroup()->isExclusive()) {
                action->actionGroup()->setExclusive(false);
                action->setChecked(false);
                action->actionGroup()->setExclusive(true);
            } else {
                action->setChecked(checked);
            }
        }
    }

    bool storeIconSource(QAction *action, const char *property, const QVariant &value)
    {
        if (action->property(property) == value) {
            return false;
        }
        action->setProperty(property, value);
        return true;
    }

    void resolveActionIcon(QAction *action)
    {
        const QString name = action->property(DBUSMENU_PROPERTY_ICON_NAME).toString();
        QIcon icon = name.isEmpty() ? QIcon() : q->iconForName(name);
        if (icon.isNull()) {
            const QByteArray data = action->property(DBUSMENU_PROPERTY_ICON_DATA).toByteArray();
            if (!data.isEmpty()) {
                QPixmap pixmap;
                if (pixmap.loadFromData(data)) {
                    icon = QIcon(pixmap);
                } else {
                    qDebug(DBUSMENUQT) << "Failed to decode icon-data property for action" << action->text();
                }
            }
        }
        action->setIcon(icon);
    }

    void updateActionVisible(QAction *action, const QVariant &value)
    {
        action->setVisible(value.isValid() ? value.toBool() : true);
    }

    void updateActionShortcut(QAction *action, const QVariant &value)
    {
        if (!value.isValid()) {
            action->setShortcut(QKeySequence());
            return;
        }
        auto arg = value.value<QDBusArgument>();
        DBusMenuShortcut dmShortcut;
        arg >> dmShortcut;
        QKeySequence keySequence = dmShortcut.toKeySequence();
        action->setShortcut(keySequence);
    }

    QMenu *menuForId(int id) const
    {
        if (id == 0) {
            return q->menu();
        }
        QAction *action = m_actionForId.value(id);
        if (!action) {
            return nullptr;
        }
        return action->menu();
    }

    void slotItemsPropertiesUpdated(const DBusMenuItemList &updatedList, const DBusMenuItemKeysList &removedList);

    void sendEvent(int id, const QString &eventId)
    {
        m_interface->Event(id, eventId, QDBusVariant(QString()), 0u);
    }
};

DBusMenuImporter::DBusMenuImporter(const QString &service, const QString &path, QObject *parent)
    : QObject(parent)
    , d(new DBusMenuImporterPrivate)
{
    DBusMenuTypes_register();

    d->q = this;
    d->m_interface = new DBusMenuInterface(service, path, QDBusConnection::sessionBus(), this);

    d->m_pendingLayoutUpdateTimer.setSingleShot(true);
    connect(&d->m_pendingLayoutUpdateTimer, &QTimer::timeout, this, &DBusMenuImporter::processPendingLayoutUpdates);
    d->m_renumberWaitTimer.setSingleShot(true);
    connect(&d->m_renumberWaitTimer, &QTimer::timeout, this, [this] {
        d->expireRenumberWaits();
    });

    connect(d->m_interface, &DBusMenuInterface::LayoutUpdated, this, &DBusMenuImporter::slotLayoutUpdated);
    connect(d->m_interface, &DBusMenuInterface::ItemActivationRequested, this, &DBusMenuImporter::slotItemActivationRequested);
    connect(d->m_interface,
            &DBusMenuInterface::ItemsPropertiesUpdated,
            this,
            [this](const DBusMenuItemList &updatedList, const DBusMenuItemKeysList &removedList) {
                d->slotItemsPropertiesUpdated(updatedList, removedList);
            });

    d->refresh(0);
}

DBusMenuImporter::~DBusMenuImporter()
{
    if (d->m_menu) {
        d->m_menu->deleteLater();
    }
    delete d;
}

void DBusMenuImporter::slotLayoutUpdated(uint revision, int parentId)
{
    Q_UNUSED(revision)
    // AboutToShow refreshes do not identify the revision of a future signal.
    // Never discard the next LayoutUpdated: it can be a genuine later removal.
    d->m_pendingLayoutUpdates << parentId;
    if (!d->m_pendingLayoutUpdateTimer.isActive()) {
        d->m_pendingLayoutUpdateTimer.start();
    }
}

void DBusMenuImporter::processPendingLayoutUpdates()
{
    const QSet<int> ids = d->m_pendingLayoutUpdates;
    d->m_pendingLayoutUpdates.clear();
    for (int id : ids) {
        // Keep any active Loading placeholder open across intermediate empty
        // LayoutUpdated signals while AboutToShow is still pending (#430);
        // slotGetLayoutFinished clears it immediately once children arrive.
        d->refresh(id);
    }
}

QMenu *DBusMenuImporter::menu() const
{
    if (!d->m_menu) {
        d->m_menu = d->createMenu(nullptr);
        connect(d->m_menu, &QMenu::aboutToShow, this, [this] {
            d->sendEvent(0, QStringLiteral("opened"));
        });
        connect(d->m_menu, &QMenu::aboutToHide, this, &DBusMenuImporter::slotMenuAboutToHide);
    }
    return d->m_menu;
}

void DBusMenuImporterPrivate::slotItemsPropertiesUpdated(const DBusMenuItemList &updatedList, const DBusMenuItemKeysList &removedList)
{
    QSet<int> changedIconIds;
    for (const DBusMenuItem &item : updatedList) {
        QAction *action = m_actionForId.value(item.id);
        if (!action) {
            continue;
        }

        bool iconSourcesChanged = false;
        QVariantMap::ConstIterator it = item.properties.constBegin(), end = item.properties.constEnd();
        for (; it != end; ++it) {
            updateActionProperty(action, it.key(), it.value(), iconSourcesChanged);
        }
        if (iconSourcesChanged) {
            changedIconIds.insert(item.id);
        }
    }

    for (const DBusMenuItemKeys &item : removedList) {
        QAction *action = m_actionForId.value(item.id);
        if (!action) {
            continue;
        }

        bool iconSourcesChanged = false;
        const auto properties{item.properties};
        for (const QString &key : properties) {
            updateActionProperty(action, key, QVariant(), iconSourcesChanged);
        }
        if (iconSourcesChanged) {
            changedIconIds.insert(item.id);
        }
    }

    // An item can have a changed source and a removed source in the same signal.
    for (int id : std::as_const(changedIconIds)) {
        if (QAction *action = m_actionForId.value(id)) {
            resolveActionIcon(action);
        }
    }
}

void DBusMenuImporter::refreshStaleMenus(bool retryFailed)
{
    d->refreshStaleSubmenus(retryFailed);
}

bool DBusMenuImporter::submenuIsStale(const QAction *heading) const
{
    return d->m_staleSubmenus.contains(heading->property(DBUSMENU_PROPERTY_ID).toInt());
}

QAction *DBusMenuImporter::actionForId(int id) const
{
    return d->m_actionForId.value(id);
}

void DBusMenuImporter::slotItemActivationRequested(int id, uint /*timestamp*/)
{
    QAction *action = d->m_actionForId.value(id);
    DMRETURN_IF_FAIL(action);
    actionActivationRequested(action);
}

void DBusMenuImporter::slotGetLayoutFinished(QDBusPendingCallWatcher *watcher, QAction *loading, quint64 requestSequence)
{
    int parentId = watcher->property(DBUSMENU_PROPERTY_ID).toInt();
    watcher->deleteLater();

    QMenu *menu = d->menuForId(parentId);

    QDBusPendingReply<uint, DBusMenuLayoutItem> reply = *watcher;
    if (!reply.isValid()) {
        qDebug(DBUSMENUQT) << reply.error().message();
        if (d->m_staleSubmenus.contains(parentId)) {
            d->m_staleFetchFailed.insert(parentId);
        }
        if (menu && isUnknownIdError(reply.error()) && d->beginRenumberWait(parentId, loading)) {
            return; // A renumber is likely on its way (#440).
        }
        if (menu) {
            d->finishLoading(parentId, menu, loading);
            Q_EMIT menuUpdated(menu);
        }
        return;
    }

#ifdef BENCHMARK
    qDebug() << "- items received:" << sChrono.elapsed() << "ms";
#endif
    const quint32 revision = reply.argumentAt<0>();
    DBusMenuLayoutItem rootItem = reply.argumentAt<1>();

    if (!menu) {
        qDebug(DBUSMENUQT) << "No menu for id" << parentId;
        return;
    }

    if (d->isStaleLayout(parentId, revision, requestSequence)) {
        // Keep the newer layout intact, while still finishing the active
        // loading request if no newer populated reply already cleared it (#431).
        // Like a valid empty layout, an open empty submenu shows "(Empty)".
        d->finishLoading(parentId, menu, loading, false);
        d->showEmptyPlaceholder(parentId, menu);
        return;
    }

    // Child ID 0 is the root and IDs must be unique; skip malformed ones (#447).
    QSet<int> newDBusMenuItemIds;
    newDBusMenuItemIds.reserve(rootItem.children.count());
    for (const DBusMenuLayoutItem &item : std::as_const(rootItem.children)) {
        if (item.id > 0) {
            newDBusMenuItemIds << item.id;
        }
    }

    QMenu *owner = parentId == 0 ? menu : d->m_ownedSubmenus.value(parentId);
    if (!owner) {
        return;
    }
    d->m_appliedLayouts.insert(parentId, {revision, requestSequence});
    d->m_staleSubmenus.remove(parentId);
    d->m_staleFetchFailed.remove(parentId);
    const auto opened = d->m_openedSequence.constFind(parentId);
    if (opened != d->m_openedSequence.constEnd() && requestSequence > opened.value()) {
        d->m_openedSequence.remove(parentId);
    }
    if (parentId != 0) {
        d->m_loadedSubmenus.insert(parentId);
    }
    // Relayout a visible menu once, not after every insert or remove (#445).
    const bool batched = menu->isVisible() && beginMenuChange(menu);
    const QList<int> renumberedSubmenus = d->rekeyRenumberedChildren(parentId, menu, owner, rootItem.children, newDBusMenuItemIds);
    if (!newDBusMenuItemIds.isEmpty()) {
        d->removeEmptyPlaceholder(parentId, menu);
    }
    // Actions about to be removed, and the placeholders, are skipped when
    // placing the others, so removing one item does not move every item
    // after it (#445).
    QSet<QAction *> skipWhenPlacing;
    {
        const auto existing = menu->actions();
        for (QAction *action : existing) {
            if (action == d->m_loadingActions.value(parentId) || action == d->m_emptyActions.value(parentId)
                || !newDBusMenuItemIds.contains(action->property(DBUSMENU_PROPERTY_ID).toInt())) {
                skipWhenPlacing.insert(action);
            }
        }
    }
    QSet<int> placedIds;
    int position = 0;
    for (const DBusMenuLayoutItem &dbusMenuItem : std::as_const(rootItem.children)) {
        if (dbusMenuItem.id <= 0 || placedIds.contains(dbusMenuItem.id)) {
            continue;
        }
        placedIds.insert(dbusMenuItem.id);
        DBusMenuImporterPrivate::ActionForId::Iterator it = d->m_actionForId.find(dbusMenuItem.id);
        if (it != d->m_actionForId.end() && d->actionNeedsRecreate(dbusMenuItem.id, *it, dbusMenuItem.properties)) {
            d->retireAction(dbusMenuItem.id, *it);
            it = d->m_actionForId.end();
        }
        QAction *action = nullptr;
        if (it == d->m_actionForId.end()) {
            int id = dbusMenuItem.id;
            action = d->createAction(id, dbusMenuItem.properties, owner);
            d->m_actionForId.insert(id, action);

            // Read the ID when needed: a renumber can change it (#440).
            connect(action, &QObject::destroyed, this, [this, action]() {
                d->forgetAction(action->property(DBUSMENU_PROPERTY_ID).toInt(), action);
            });

            connect(action, &QAction::triggered, this, [this, action]() {
                actionActivated(action->property(DBUSMENU_PROPERTY_ID).toInt());
            });

            if (QMenu *menuAction = action->menu()) {
                d->m_ownedSubmenus.insert(id, menuAction);
                connect(menuAction, &QMenu::aboutToShow, this, &DBusMenuImporter::slotMenuAboutToShow, Qt::UniqueConnection);
                connect(menuAction, &QMenu::aboutToHide, this, &DBusMenuImporter::slotMenuAboutToHide, Qt::UniqueConnection);
            }
        } else {
            action = *it;
            if (action->parent() != owner) {
                action->setParent(owner);
                if (QMenu *submenu = d->m_ownedSubmenus.value(dbusMenuItem.id)) {
                    submenu->setParent(owner, submenu->windowFlags());
                }
            }
            d->syncActionFromLayout(action, dbusMenuItem.properties);
        }
        const auto current = menu->actions();
        while (position < current.size() && skipWhenPlacing.contains(current.at(position))) {
            ++position;
        }
        QAction *atPosition = current.value(position);
        if (atPosition != action) {
            menu->insertAction(atPosition, action);
        }
        ++position;
    }

    // Remove outdated actions after inserting replacements so reloading a
    // visible QMenu never drops its action count to zero mid-update, while a
    // genuinely emptied menu still becomes empty before menuUpdated() fires.
    const auto currentActions = menu->actions();
    for (QAction *action : currentActions) {
        int id = action->property(DBUSMENU_PROPERTY_ID).toInt();
        if (action != d->m_loadingActions.value(parentId) && action != d->m_emptyActions.value(parentId)
            && (!newDBusMenuItemIds.contains(id) || d->m_actionForId.value(id) != action)) {
            menu->removeAction(action);
            if (action->parent() != owner) {
                continue; // The exporter moved this ID to another branch.
            }
            d->retireAction(id, action);
        }
    }
    if (batched) {
        endMenuChange(menu);
    }

    // A populated layout can arrive ahead of the AboutToShow reply.
    d->finishLoading(parentId, menu, newDBusMenuItemIds.isEmpty() ? loading : d->m_loadingActions.value(parentId).data(), false);
    // An open submenu that loaded no items stays open with "(Empty)", like
    // the app's own menus, instead of closing right after "Loading…".
    d->showEmptyPlaceholder(parentId, menu);
    // Children of renumbered submenus still carry old IDs. Fetch each loaded,
    // loading or waiting one once under its new ID, without AboutToShow or
    // "opened", which is what makes Firefox renumber (#440).
    for (int id : renumberedSubmenus) {
        if (d->m_ownedSubmenus.contains(id)) {
            d->refresh(id, d->m_loadingActions.value(id));
        }
    }
    Q_EMIT menuUpdated(menu);
}

void DBusMenuImporter::actionActivated(int id)
{
    sendClickedEvent(id);
}

void DBusMenuImporter::sendClickedEvent(int id)
{
    d->sendEvent(id, QStringLiteral("clicked"));
}

void DBusMenuImporter::updateMenu()
{
    updateMenu(DBusMenuImporter::menu());
}

void DBusMenuImporter::updateMenu(QMenu *menu)
{
    requestMenuUpdate(menu, nullptr);
}

void DBusMenuImporter::requestMenuUpdate(QMenu *menu, QAction *loading)
{
    Q_ASSERT(menu);

    QAction *action = menu->menuAction();
    Q_ASSERT(action);

    int id = action->property(DBUSMENU_PROPERTY_ID).toInt();

    auto call = d->m_interface->AboutToShow(id);
    auto *watcher = new QDBusPendingCallWatcher(call, this);
    watcher->setProperty(DBUSMENU_PROPERTY_ID, id);
    QPointer<QAction> heading = d->m_actionForId.value(id);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, id, heading, watcher, pending = QPointer(loading)] {
        if (id == 0 || (heading && d->m_actionForId.value(id) == heading)) {
            slotAboutToShowDBusCallFinished(watcher, pending);
        } else {
            watcher->deleteLater();
        }
    });
}

void DBusMenuImporter::slotAboutToShowDBusCallFinished(QDBusPendingCallWatcher *watcher, QAction *loading)
{
    int id = watcher->property(DBUSMENU_PROPERTY_ID).toInt();
    watcher->deleteLater();

    QMenu *menu = d->menuForId(id);
    if (!menu) {
        return;
    }

    QDBusPendingReply<bool> reply = *watcher;
    if (reply.isError()) {
        qDebug(DBUSMENUQT) << "Call to AboutToShow() failed:" << reply.error().message();
        if (isUnknownIdError(reply.error()) && d->beginRenumberWait(id, loading)) {
            return; // A renumber is likely on its way (#440).
        }
        d->finishLoading(id, menu, loading);
        Q_EMIT menuUpdated(menu);
        return;
    }

    bool needRefresh = reply.argumentAt<0>();
    // A prefetch may have repaired the stale IDs while AboutToShow was
    // pending. The open still needs a request issued after "opened" (#452).
    const quint64 inFlight = d->m_inFlightLayouts.value(id);
    const bool needsOpenLayout = (d->m_openedSequence.contains(id) || d->m_staleSubmenus.contains(id))
        && inFlight <= d->m_openedSequence.value(id);
    if (needsOpenLayout) {
        d->m_staleFetchFailed.remove(id);
    }
    if (needRefresh || needsOpenLayout || menu->isEmpty() || (loading && d->m_loadingActions.value(id) == loading)) {
        d->refresh(id, loading);
    } else {
        Q_EMIT menuUpdated(menu);
    }
}

void DBusMenuImporter::slotMenuAboutToHide()
{
    auto *menu = qobject_cast<QMenu *>(sender());
    Q_ASSERT(menu);

    QAction *action = menu->menuAction();
    Q_ASSERT(action);

    int id = action->property(DBUSMENU_PROPERTY_ID).toInt();
    d->m_renumberWaits.remove(id);
    if (d->m_openedSequence.remove(id) > 0) {
        d->m_refreshOnOpen.insert(id);
    }
    d->removeEmptyPlaceholder(id, menu);
    if (auto loading = d->m_loadingActions.take(id)) {
        menu->removeAction(loading);
        loading->deleteLater();
    }
    d->sendEvent(id, QStringLiteral("closed"));
}

void DBusMenuImporter::slotMenuAboutToShow()
{
    auto *menu = qobject_cast<QMenu *>(sender());
    Q_ASSERT(menu);
    const int id = menu->menuAction()->property(DBUSMENU_PROPERTY_ID).toInt();
    if (menu->isEmpty()) {
        // Keep a dismissible popup for the current input grab while the
        // exporter answers. An empty reply closes it. A late reply after
        // dismissal only updates the source.
        auto *loading = menu->addAction(i18nd("plasma_applet_platinum.globalmenu", "Loading…"));
        loading->setEnabled(false);
        d->m_loadingActions.insert(id, loading);
    }
    const bool refreshOnOpen = d->m_refreshOnOpen.remove(id);
    if (refreshOnOpen || d->m_staleSubmenus.contains(id)) {
        d->m_openedSequence.insert(id, d->m_layoutRequestSequence);
    }
    d->sendEvent(id, QStringLiteral("opened"));
    requestMenuUpdate(menu, d->m_loadingActions.value(id));
}

QMenu *DBusMenuImporter::createMenu(QWidget *parent)
{
    return new QMenu(parent);
}

bool DBusMenuImporter::beginMenuChange(QMenu *menu)
{
    Q_UNUSED(menu)
    return false;
}

void DBusMenuImporter::endMenuChange(QMenu *menu)
{
    Q_UNUSED(menu)
}

QIcon DBusMenuImporter::iconForName(const QString &name)
{
    return QIcon::fromTheme(name);
}

#include "moc_dbusmenuimporter.cpp"
