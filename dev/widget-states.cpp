// Exercises QWidget painting and interaction outside the reference crops.
// SPDX-License-Identifier: BSD-2-Clause
#include <QApplication>
#include <QDockWidget>
#include <QImage>
#include <QLabel>
#include <QMainWindow>
#include <QMenu>
#include <QPainter>
#include <QProgressBar>
#include <QSlider>
#include <QSignalSpy>
#include <QSizeGrip>
#include <QSpinBox>
#include <QSplitter>
#include <QStatusBar>
#include <QStyleOptionDockWidget>
#include <QStyleOptionSizeGrip>
#include <QStyleOptionSpinBox>
#include <QTabBar>
#include <QTest>
#include <QTimer>
#include "../style/platinum/platinumstyle.h"

namespace
{
int failures = 0;

void check(const char *name, bool ok)
{
    qInfo().noquote() << (ok ? "ok     " : "FAIL   ") << name;
    failures += !ok;
}

QImage capture(QWidget &widget)
{
    return widget.grab().toImage();
}

class SpinBox : public QSpinBox
{
public:
    QImage buttons(QStyle::SubControl part)
    {
        QStyleOptionSpinBox option;
        initStyleOption(&option);
        return capture(*this).copy(style()->subControlRect(QStyle::CC_SpinBox, &option, part, this));
    }
};

class DockWidget : public QDockWidget
{
public:
    using QDockWidget::QDockWidget;
    using QDockWidget::initStyleOption;
};

void checkMenu()
{
    QMenu menu;
    menu.addAction("Before");
    QAction *separator = menu.addSeparator();
    QAction *section = menu.addSection("File operations");
    QAction *action = menu.addAction("HgÅyj");
    menu.popup(QPoint(10, 10));
    QTest::qWait(40);
    const QRect first = menu.actionGeometry(section);
    const QImage heading = capture(menu).copy(first);
    section->setText("Edit operations");
    const QImage renamed = capture(menu).copy(menu.actionGeometry(section));
    check("menu section renders its label and reacts to renames", first.height() >= 16 && heading != renamed);
    check("plain menu separator stays six pixels high", menu.actionGeometry(separator).height() == 6);

    QFont font = menu.font();
    font.setPixelSize(28);
    menu.setFont(font);
    const QFontMetrics metrics(font);
    check("large menu text fits its action and section rows",
          menu.actionGeometry(action).height() >= metrics.boundingRect(action->text()).height()
          && menu.actionGeometry(section).height() >= metrics.height());
}

void checkProgress()
{
    QProgressBar bar;
    bar.resize(200, 24);
    bar.setRange(0, 100);
    bar.setValue(25);
    bar.show();
    const QRect track(2, 5, 196, 14);
    const QImage ltr = capture(bar).copy(track);
    bar.setInvertedAppearance(true);
    const QImage inverted = capture(bar).copy(track);
    bar.setLayoutDirection(Qt::RightToLeft);
    const QImage invertedRtl = capture(bar).copy(track);
    bar.setInvertedAppearance(false);
    check("progress fill and divider mirror in RTL and inverted LTR",
          ltr != inverted && inverted == ltr.flipped(Qt::Horizontal)
          && capture(bar).copy(track) == inverted && invertedRtl == ltr);

    bar.setRange(0, 0);
    capture(bar);
    const auto *timer = bar.findChild<QTimer *>("platinum-barber-pole");
    check("zero-to-zero range starts the barber-pole timer", timer && timer->isActive());

    bar.setRange(5, 5);
    const QImage reset = capture(bar).copy(track);
    bar.setValue(5);
    const QImage singleValue = capture(bar).copy(track);
    check("single-value range starts empty and finishes full without animation",
          timer && !timer->isActive() && singleValue != reset && bar.text() == "100%");
    bar.setRange(0, 100);
    bar.setValue(100);
    check("single-value completion matches a fully filled progress bar", capture(bar).copy(track) == singleValue);
}

void checkTicks(Qt::Orientation orientation)
{
    const bool horizontal = orientation == Qt::Horizontal;
    QSlider slider(orientation);
    slider.resize(horizontal ? QSize(200, 34) : QSize(34, 200));
    slider.setRange(0, 100);
    slider.setValue(50);
    slider.setTickInterval(10);
    const auto band = [horizontal](int at) {
        return horizontal ? QRect(0, at, 200, 7) : QRect(at, 0, 7, 200);
    };

    const int base = horizontal ? slider.sizeHint().height() : slider.sizeHint().width();
    const QImage noLeadingTicks = capture(slider).copy(band(0));
    slider.setTickPosition(QSlider::TicksAbove);
    const QImage leading = capture(slider).copy(band(0));
    slider.setTickPosition(QSlider::TicksBelow);
    const QImage trailing = capture(slider).copy(band(16));
    slider.setTickPosition(QSlider::TicksBothSides);
    const QImage both = capture(slider);
    const int thick = horizontal ? slider.sizeHint().height() : slider.sizeHint().width();
    check(horizontal ? "horizontal slider paints above and below" : "vertical slider paints left and right",
          leading != noLeadingTicks && leading == both.copy(band(0))
          && trailing == both.copy(band(23)) && thick == base + 14);
}

void checkSpin()
{
    SpinBox spin;
    spin.setRange(0, 2);
    spin.resize(108, 26);
    spin.setValue(1);
    const QImage up = spin.buttons(QStyle::SC_SpinBoxUp);
    const QImage down = spin.buttons(QStyle::SC_SpinBoxDown);
    spin.setValue(0);
    check("spin box lower bound disables only the down button",
          spin.buttons(QStyle::SC_SpinBoxUp) == up && spin.buttons(QStyle::SC_SpinBoxDown) != down);
    spin.setValue(2);
    check("spin box upper bound disables only the up button",
          spin.buttons(QStyle::SC_SpinBoxUp) != up && spin.buttons(QStyle::SC_SpinBoxDown) == down);
    spin.setValue(1);
    spin.setButtonSymbols(QAbstractSpinBox::PlusMinus);
    check("spin box draws plus and minus in their respective halves",
          spin.buttons(QStyle::SC_SpinBoxUp) != up && spin.buttons(QStyle::SC_SpinBoxDown) != down);
}

void checkSplitter(Qt::Orientation orientation)
{
    QSplitter splitter(orientation);
    splitter.resize(160, 120);
    splitter.setHandleWidth(4);
    splitter.addWidget(new QWidget);
    splitter.addWidget(new QWidget);
    splitter.setSizes({60, 60});
    splitter.show();
    auto *handle = splitter.handle(1);
    const bool horizontal = orientation == Qt::Horizontal;
    const QImage image = capture(*handle);
    const QPoint across = horizontal ? QPoint(1, 0) : QPoint(0, 1);
    check(horizontal ? "horizontal splitter paints its vertical etched edge" : "vertical splitter paints its horizontal etched edge",
          image.pixelColor(across) == QColor("#888888") && image.pixelColor(across * 2) == Qt::white);

    const int paneSize = splitter.sizes().first();
    const QPoint start = handle->rect().center();
    QTest::mousePress(handle, Qt::LeftButton, Qt::NoModifier, start);
    const QPoint end = start + across * 18;
    QTest::mouseMove(handle, end);
    QTest::mouseRelease(handle, Qt::LeftButton, Qt::NoModifier, end);
    check(horizontal ? "horizontal splitter still drags" : "vertical splitter still drags",
          splitter.sizes().first() > paneSize);
}

void checkDockAndStatus()
{
    QMainWindow window;
    window.resize(320, 200);
    window.setCentralWidget(new QWidget);
    auto *dock = new DockWidget("A long dock title for elision", &window);
    dock->setWidget(new QLabel("Dock contents"));
    window.addDockWidget(Qt::LeftDockWidgetArea, dock);
    auto *bar = window.statusBar();
    bar->showMessage("Ready");
    window.show();
    const auto *grip = bar->findChild<QSizeGrip *>();
    const QImage status = capture(*bar);
    check("status bar draws an etched edge and keeps the resize grip",
          grip && grip->isVisible() && status.pixelColor(8, 0) == QColor("#888888")
          && status.pixelColor(8, 1) == Qt::white && status.pixelColor(8, 2) == bar->palette().color(QPalette::Window));

    for (bool vertical : {false, true}) {
        dock->setFeatures(vertical ? dock->features() | QDockWidget::DockWidgetVerticalTitleBar
                                   : dock->features() & ~QDockWidget::DockWidgetVerticalTitleBar);
        QApplication::processEvents();
        QStyleOptionDockWidget title;
        dock->initStyleOption(&title);
        const QPoint edge = vertical ? QPoint(title.rect.left(), title.rect.center().y())
                                    : QPoint(title.rect.center().x(), title.rect.top());
        const QImage first = capture(*dock);
        dock->setWindowTitle("Updated title");
        QApplication::processEvents();
        const QImage renamed = capture(*dock).copy(title.rect);
        check(vertical ? "vertical dock title retains its label and bevel" : "horizontal dock title retains its label and bevel",
              first.pixelColor(edge) == QColor("#666666") && first.copy(title.rect) != renamed);
        dock->setWindowTitle("A long dock title for elision");
    }
}

void checkTabClose()
{
    QTabBar tabs;
    tabs.setTabsClosable(true);
    tabs.addTab("Current");
    tabs.addTab("Other");
    tabs.addTab("Disabled");
    tabs.show();
    const auto side = QTabBar::ButtonPosition(tabs.style()->styleHint(QStyle::SH_TabBar_CloseButtonPosition, nullptr, &tabs));
    auto *current = tabs.tabButton(0, side);
    auto *other = tabs.tabButton(1, side);
    auto *disabled = tabs.tabButton(2, side);
    disabled->setEnabled(false);
    const auto ink = [](QWidget *button) { return capture(*button).pixelColor(button->rect().center()); };
    check("widget tab close preserves the selected and disabled cues",
          ink(current) == QColor("#333399") && ink(other) == QColor("#777777") && ink(disabled) == QColor("#aaaaaa"));
    QSignalSpy requested(&tabs, &QTabBar::tabCloseRequested);
    QTest::mouseClick(other, Qt::LeftButton);
    check("widget tab close still requests the intended tab",
          requested.size() == 1 && requested.first().first().toInt() == 1);
}

void checkFractionalAntialiasing()
{
    QWidget host;
    QStyle *style = QApplication::style();
    auto ignoresAA = [](auto drawFn) {
        auto render = [&](bool aa) {
            QImage img(90, 90, QImage::Format_ARGB32_Premultiplied);
            img.fill(Qt::transparent);
            QPainter p(&img);
            p.scale(1.5, 1.5);
            p.setRenderHint(QPainter::Antialiasing, aa);
            drawFn(&p);
            return img;
        };
        return render(false) == render(true);
    };
    const bool ok =
        ignoresAA([&](QPainter *p) {
            QStyleOption o;
            o.initFrom(&host);
            o.rect = QRect(10, 10, 4, 40);
            o.state |= QStyle::State_Horizontal;
            style->drawControl(QStyle::CE_Splitter, &o, p, &host);
        })
        && ignoresAA([&](QPainter *p) {
            QStyleOptionSizeGrip o;
            o.initFrom(&host);
            o.rect = QRect(10, 10, 13, 13);
            o.corner = Qt::BottomRightCorner;
            style->drawControl(QStyle::CE_SizeGrip, &o, p, &host);
        })
        && ignoresAA([&](QPainter *p) {
            QStyleOptionDockWidget o;
            o.initFrom(&host);
            o.rect = QRect(5, 5, 50, 18);
            o.title = "Dock";
            style->drawControl(QStyle::CE_DockWidgetTitle, &o, p, &host);
        })
        && ignoresAA([&](QPainter *p) {
            QStyleOption o;
            o.initFrom(&host);
            o.rect = QRect(10, 10, 14, 14);
            o.state |= QStyle::State_Enabled | QStyle::State_Selected;
            style->drawPrimitive(QStyle::PE_IndicatorTabClose, &o, p, &host);
        })
        && ignoresAA([&](QPainter *p) {
            QStyleOption o;
            o.initFrom(&host);
            o.rect = QRect(5, 5, 50, 20);
            style->drawPrimitive(QStyle::PE_PanelStatusBar, &o, p, &host);
        })
        && ignoresAA([&](QPainter *p) {
            Platinum::GroupFrameOption o;
            o.initFrom(&host);
            o.rect = QRect(5, 10, 50, 40);
            o.titleRect = QRect(12, 2, 20, 8);
            style->drawPrimitive(Platinum::PE_PlatinumGroupFrame, &o, p, &host);
        });
    check("new widget primitives ignore an antialiasing painter at 1.5x", ok);
}
}

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    checkMenu();
    checkProgress();
    checkTicks(Qt::Horizontal);
    checkTicks(Qt::Vertical);
    checkSpin();
    checkSplitter(Qt::Horizontal);
    checkSplitter(Qt::Vertical);
    checkDockAndStatus();
    checkTabClose();
    checkFractionalAntialiasing();
    return failures != 0;
}
