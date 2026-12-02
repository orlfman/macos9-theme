// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
// Added by the Platinum theme on 2026-12-01.

#pragma once

#include <QActionEvent>
#include <QMenu>

// QMenu::actionEvent() calls resize(sizeHint()) + update() on every single
// addAction/removeAction while visible, making bulk action replacements O(N^2)
// in item count (#434, #435). Returning the current size while batching defers
// QMenu::sizeHint() (and its full action-rect recalculation + window resize)
// until the batch finishes, while keeping the popup mapped with its input grab.
class BatchMenu final : public QMenu
{
public:
    using QMenu::QMenu;

    bool isBatching() const
    {
        return m_batching;
    }

    void setBatching(bool batching)
    {
        m_batching = batching;
        if (batching) {
            m_changedDuringBatch = false;
        }
    }

    // Relayout once, and only if an action was added, removed or changed
    // during the batch: refreshing an unchanged visible menu costs nothing
    // (#445).
    void finishBatch()
    {
        if (!m_batching) {
            return;
        }
        m_batching = false;
        if (m_changedDuringBatch && isVisible() && !isEmpty()) {
            resize(sizeHint());
            update();
        }
        m_changedDuringBatch = false;
    }

protected:
    void actionEvent(QActionEvent *event) override
    {
        if (m_batching) {
            m_changedDuringBatch = true;
        }
        QMenu::actionEvent(event);
    }

public:
    QSize sizeHint() const override
    {
        if (m_batching) {
            return size();
        }
        return QMenu::sizeHint();
    }

private:
    bool m_batching = false;
    bool m_changedDuringBatch = false;
};
