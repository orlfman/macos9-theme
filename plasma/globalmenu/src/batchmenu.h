// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
// Added by the Platinum theme on 2026-12-01.

#pragma once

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
    }

    void finishBatch()
    {
        if (!m_batching) {
            return;
        }
        m_batching = false;
        if (isVisible() && !isEmpty()) {
            resize(sizeHint());
            update();
        }
    }

    QSize sizeHint() const override
    {
        if (m_batching) {
            return size();
        }
        return QMenu::sizeHint();
    }

private:
    bool m_batching = false;
};
