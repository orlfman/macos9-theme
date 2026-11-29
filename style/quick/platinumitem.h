// The Platinum Qt Quick Controls style's one C++ piece: an item that paints
// a control part with the application's QStyle, so Qt Quick menus, menu
// bars, tooltips and switch indicators are the same pixels as the widget
// ones (PLAN.md "Plan: Qt Quick menus, tooltips and switches"; public Qt
// API only, PLAN.md decision 13).
// SPDX-License-Identifier: BSD-2-Clause
#pragma once
#include <QIcon>
#include <QQuickPaintedItem>
#include <QUrl>

class PlatinumItem : public QQuickPaintedItem
{
    Q_OBJECT
    // What to draw: menu, menuitem, separator, menubar, menubaritem,
    // tooltip, checkbox, dialog, drawer, slidergroove, sliderthumb, tabclose,
    // frame, groupframe, toolseparator, buttonbevel.
    Q_PROPERTY(QString elementType MEMBER m_type NOTIFY elementTypeChanged)
    Q_PROPERTY(QString text MEMBER m_text NOTIFY textChanged)
    Q_PROPERTY(QString shortcut MEMBER m_shortcut NOTIFY shortcutChanged)
    Q_PROPERTY(bool selected MEMBER m_selected NOTIFY selectedChanged)
    Q_PROPERTY(bool pressed MEMBER m_pressed NOTIFY pressedChanged)
    Q_PROPERTY(bool hovered MEMBER m_hovered NOTIFY hoveredChanged)
    // Keyboard focus (shown only for focus moved by the keyboard).
    Q_PROPERTY(bool keyboardFocus MEMBER m_keyboardFocus NOTIFY keyboardFocusChanged)
    // A menu row's icon: a theme icon name, or a file or qrc: URL.
    Q_PROPERTY(QString iconName MEMBER m_iconName NOTIFY iconNameChanged)
    Q_PROPERTY(QUrl iconSource MEMBER m_iconSource NOTIFY iconSourceChanged)
    Q_PROPERTY(bool checkable MEMBER m_checkable NOTIFY checkableChanged)
    Q_PROPERTY(bool checked MEMBER m_checked NOTIFY checkedChanged)
    Q_PROPERTY(bool subMenu MEMBER m_subMenu NOTIFY subMenuChanged)
    // Where a menu row is, passed to the style (it can't see a QMenu here).
    Q_PROPERTY(bool first MEMBER m_first NOTIFY firstChanged)
    Q_PROPERTY(bool last MEMBER m_last NOTIFY lastChanged)
    Q_PROPERTY(bool combo MEMBER m_combo NOTIFY comboChanged)
    // The menu's shortcut column (its widest shortcut), as QMenu adds it to
    // every row; and this row's own shortcut width, to find it.
    Q_PROPERTY(int shortcutColumn MEMBER m_shortcutColumn NOTIFY shortcutColumnChanged)
    Q_PROPERTY(int shortcutWidth READ shortcutWidth NOTIFY shortcutChanged)
    // The whole menu panel in this row's coordinates: the row paints its
    // slice of the panel first, as QMenu paints rows over its panel (the
    // text then blends with the same pixels).
    Q_PROPERTY(QRectF panel MEMBER m_panel NOTIFY panelChanged)
    // Group box title bounds in the frame item's coordinates.
    Q_PROPERTY(QRectF titleRect MEMBER m_titleRect NOTIFY titleRectChanged)
    // Sliders and tool separators: orientation.
    Q_PROPERTY(bool horizontal MEMBER m_horizontal NOTIFY horizontalChanged)
    // Drawers: the window edge it slides from (Qt::Edge); its other sides
    // lie outside the window, so only the open side's frame is drawn.
    Q_PROPERTY(int edge MEMBER m_edge NOTIFY edgeChanged)
    // True while the application's QStyle is Platinum: the controls fall
    // back to KDE's own look otherwise (another style, or a Qt Quick app
    // without widgets).
    Q_PROPERTY(bool active READ active NOTIFY activeChanged)
    // Tooltips: true when the text is plain, so the item draws it as
    // QTipLabel does (rich text is left to KDE's label, inside `margin`).
    Q_PROPERTY(bool drawsText READ drawsText NOTIFY drawsTextChanged)
    Q_PROPERTY(int margin READ margin NOTIFY activeChanged)
public:
    explicit PlatinumItem(QQuickItem *parent = nullptr);
    void paint(QPainter *painter) override;
    bool active() const { return m_active; }
    int shortcutWidth() const;
    bool drawsText() const;
    int margin() const;
    // For dev/ test scenes only (does nothing unless M9_QUICK_TEST is set):
    // switches the application's QStyle.
    Q_INVOKABLE static void setApplicationStyle(const QString &name);
    // A combo box's width hint for these item texts, as QComboBox works it
    // out (its widest text through the style's CT_ComboBox): its open list
    // is at least that wide (finding 53).
    Q_INVOKABLE int comboWidthHint(const QStringList &texts) const;

Q_SIGNALS:
    void elementTypeChanged();
    void textChanged();
    void shortcutChanged();
    void selectedChanged();
    void pressedChanged();
    void hoveredChanged();
    void keyboardFocusChanged();
    void iconNameChanged();
    void iconSourceChanged();
    void checkableChanged();
    void checkedChanged();
    void subMenuChanged();
    void firstChanged();
    void lastChanged();
    void comboChanged();
    void shortcutColumnChanged();
    void panelChanged();
    void titleRectChanged();
    void horizontalChanged();
    void edgeChanged();
    void drawsTextChanged();
    void activeChanged();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void updateActive();
    void updateImplicitSize();
    QString m_type, m_text, m_shortcut;
    QString m_iconName;
    QUrl m_iconSource;
    QIcon icon() const;
    bool m_keyboardFocus = false, m_hovered = false;
    bool m_selected = false, m_pressed = false, m_checkable = false, m_checked = false, m_subMenu = false;
    bool m_first = false, m_last = false, m_combo = false, m_active = false;
    int m_shortcutColumn = 0;
    QRectF m_panel;
    QRectF m_titleRect;
    bool m_horizontal = true;
    int m_edge = Qt::LeftEdge;
};
