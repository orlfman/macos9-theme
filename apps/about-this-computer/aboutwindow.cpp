#include "aboutwindow.h"
#include "appcontrol.h"

#include <KIconLoader>
#include "windowtasks.h"
#include <QPluginLoader>
#include <QUuid>

#include <QAbstractTableModel>
#include <QApplication>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QEvent>
#include <QFileInfo>
#include <QFontMetrics>
#include <QGridLayout>
#include <QGroupBox>
#include <QHeaderView>
#include <QIcon>
#include <QLabel>
#include <QLocale>
#include <QMenuBar>
#include <QMessageBox>
#include <QPainter>
#include <QPushButton>
#include <QSizeGrip>
#include <QStandardPaths>
#include <QStyleOptionProgressBar>
#include <QStyledItemDelegate>
#include <QFile>
#include <QTimer>
#include <QTreeView>
#include <QVBoxLayout>
#include <QWindow>
#include <QtConcurrentRun>

#include <algorithm>
#include <limits>
#include <numeric>
#include <unistd.h>

using namespace Qt::StringLiterals;

namespace About
{
namespace
{
constexpr int IconSize = 16;
enum Column { Application, Memory, Share, ColumnCount };
constexpr int ShareRole = Qt::UserRole;

QIcon tuxIcon()
{
    return QIcon(u":/tux/sit3-shine.7.gif"_s);
}

QString textTooltip(const QString &text)
{
    return u"<qt>"_s + text.toHtmlEscaped() + u"</qt>"_s;
}

QString readableSize(quint64 kib)
{
    constexpr quint64 kibPerGiB = 1024 * 1024;
    // Switch units when the one-decimal megabyte value would round to 1024.0.
    const bool gigabytes = kib >= kibPerGiB - 51;
    const double divisor = gigabytes ? 1024.0 * 1024 : 1024.0;
    return gigabytes
        ? QObject::tr("%1 GB").arg(QLocale().toString(kib / divisor, 'f', 1))
        : QObject::tr("%1 MB").arg(QLocale().toString(kib / divisor, 'f', 1));
}

QString swapDescription(const SwapDevice &swap)
{
    const auto size = readableSize(swap.kib);
    const auto device = QFileInfo(swap.path).fileName();
    if (device.startsWith(u"zram"_s) && swap.type == u"partition"_s) {
        return QObject::tr("%1 compressed (zram)").arg(size);
    }
    if (swap.type == u"file"_s) {
        return QObject::tr("%1 swap file").arg(size);
    }
    return QObject::tr("%1 on %2").arg(size, device);
}

QLabel *plainLabel(const QString &text)
{
    auto *label = new QLabel(text);
    label->setTextFormat(Qt::PlainText);
    return label;
}

QLabel *memoryField(QGridLayout *layout, int column, const QString &caption)
{
    layout->setColumnStretch(column, 1);
    layout->addWidget(plainLabel(caption), 0, column);
    auto *value = plainLabel(QObject::tr("Reading…"));
    value->setAccessibleName(caption);
    QFont font = value->font();
    font.setBold(true);
    value->setFont(font);
    layout->addWidget(value, 1, column);
    return value;
}

class ShareDelegate : public QStyledItemDelegate
{
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override
    {
        // Let the item view paint its background and focus before drawing the
        // meter through the active Qt Widgets style.
        QStyledItemDelegate::paint(painter, option, index);
        const auto fraction = index.data(ShareRole);
        if (!fraction.isValid() || !option.widget) {
            return;
        }
        QStyleOptionProgressBar bar;
        bar.initFrom(option.widget);
        bar.rect = option.rect.adjusted(8, 2, -8, -2);
        if (bar.rect.isEmpty()) {
            return;
        }
        bar.state |= QStyle::State_Horizontal;
        bar.minimum = 0;
        bar.maximum = 10000;
        bar.textVisible = false;
        const double share = fraction.toDouble();
        const int trackWidth = std::max(1, bar.rect.width() - 4);
        const int onePixel = (bar.maximum + trackWidth - 1) / trackWidth;
        bar.progress = share > 0 ? std::max(onePixel, qRound(share * bar.maximum)) : 0;
        painter->save();
        painter->setClipRect(bar.rect, Qt::IntersectClip);
        option.widget->style()->drawControl(QStyle::CE_ProgressBar, &bar, painter, option.widget);
        painter->restore();
    }
};
}

class ApplicationMemoryModel : public QAbstractTableModel
{
public:
    explicit ApplicationMemoryModel(QObject *parent)
        : QAbstractTableModel(parent)
    {
        qApp->installEventFilter(this);
        connect(KIconLoader::global(), &KIconLoader::iconChanged, this, &ApplicationMemoryModel::scheduleIconReload);
    }

    void scheduleIconReload()
    {
        if (m_iconReloadPending) {
            return;
        }
        m_iconReloadPending = true;
        QTimer::singleShot(0, this, [this] {
            m_iconReloadPending = false;
            m_fallbackIcon = QIcon::fromTheme(u"application-x-executable"_s);
            QSet<QString> changed;
            for (auto icon = m_icons.begin(); icon != m_icons.end(); ++icon) {
                if (icon->themed) {
                    *icon = loadIcon(icon.key());
                    changed.insert(icon.key());
                }
            }
            for (int row = 0; row < rowCount(); ++row) {
                if (changed.contains(m_rows[row].icon)) {
                    const auto cell = index(row, Application);
                    Q_EMIT dataChanged(cell, cell, {Qt::DecorationRole});
                }
            }
        });
    }

    int rowCount(const QModelIndex &parent = {}) const override { return parent.isValid() ? 0 : int(m_rows.size()); }
    int columnCount(const QModelIndex &parent = {}) const override { return parent.isValid() ? 0 : ColumnCount; }

    QVariant headerData(int section, Qt::Orientation orientation, int role) const override
    {
        if (orientation != Qt::Horizontal) {
            return {};
        }
        if (role == Qt::TextAlignmentRole && section == Memory) {
            return int(Qt::AlignRight | Qt::AlignVCenter);
        }
        if (role != Qt::DisplayRole) {
            return {};
        }
        switch (section) {
        case Application: return tr("Application");
        case Memory: return tr("Memory");
        case Share: return tr("Share of RAM");
        default: return {};
        }
    }

    QVariant data(const QModelIndex &index, int role) const override
    {
        if (!index.isValid() || index.row() >= m_rows.size()) {
            return {};
        }
        const auto &app = m_rows[index.row()];
        switch (role) {
        case Qt::DisplayRole:
            if (index.column() == Application) {
                return app.name;
            }
            if (index.column() == Memory) {
                return app.kib ? readableSize(*app.kib) : tr("Unavailable");
            }
            break;
        case Qt::DecorationRole:
            if (index.column() == Application) {
                return m_icons.value(app.icon).icon;
            }
            break;
        case Qt::TextAlignmentRole:
            if (index.column() == Memory) {
                return int(Qt::AlignRight | Qt::AlignVCenter);
            }
            break;
        case Qt::ToolTipRole:
            if (app.id.isEmpty() && index.column() != Share) {
                return app.partial
                    ? tr("Estimated system memory. Some application processes could not be measured.")
                    : tr("Estimated system memory after subtracting application memory excluding file-backed pages.");
            }
            if (app.partial) {
                return textTooltip(tr("%1: some processes could not be measured.").arg(app.name));
            }
            if (index.column() == Application) {
                return textTooltip(app.name);
            }
            [[fallthrough]];
        case Qt::AccessibleTextRole:
            if (index.column() == Share) {
                const auto share = shareOfTotal(app);
                return share ? tr("%1% of RAM").arg(QLocale().toString(100 * *share, 'f', 1)) : tr("Unavailable");
            }
            break;
        case ShareRole:
            if (const auto share = shareOfTotal(app)) {
                return *share;
            }
            break;
        }
        return {};
    }

    const AppMemory &appAt(int row) const { return m_rows.at(row); }

    void update(QList<AppMemory> rows, std::optional<quint64> total)
    {
        QSet<QString> ids;
        QHash<QString, CachedIcon> icons;
        for (auto &row : rows) {
            ids.insert(row.id);
            // Give the system icon a resource key separate from the generic icon.
            if (row.id.isEmpty()) {
                row.icon = u":/tux/sit3-shine.7.gif"_s;
            }
            if (!icons.contains(row.icon)) {
                icons.insert(row.icon, m_icons.contains(row.icon) ? m_icons.value(row.icon) : loadIcon(row.icon));
            }
        }
        m_icons = std::move(icons);
        const bool totalChanged = m_total != total;
        m_total = total;
        for (int row = rowCount() - 1; row >= 0; --row) {
            if (!ids.contains(m_rows[row].id)) {
                beginRemoveRows({}, row, row);
                m_rows.removeAt(row);
                endRemoveRows();
            }
        }
        for (int row = 0; row < rows.size(); ++row) {
            auto &incoming = rows[row];
            const auto it = std::find_if(m_rows.cbegin() + row, m_rows.cend(),
                                         [&](const auto &existing) { return existing.id == incoming.id; });
            const int oldRow = int(it - m_rows.cbegin());
            if (it == m_rows.cend()) {
                beginInsertRows({}, row, row);
                m_rows.insert(row, std::move(incoming));
                endInsertRows();
                continue;
            }
            if (oldRow != row) {
                beginMoveRows({}, oldRow, oldRow, {}, row);
                m_rows.move(oldRow, row);
                endMoveRows();
            }
            auto &previous = m_rows[row];
            const bool nameChanged = previous.name != incoming.name;
            const bool iconChanged = previous.icon != incoming.icon;
            const bool memoryChanged = previous.kib != incoming.kib;
            const bool partialChanged = previous.partial != incoming.partial;
            previous = std::move(incoming);
            if (nameChanged || iconChanged || partialChanged) {
                Q_EMIT dataChanged(index(row, Application), index(row, Application));
            }
            if (memoryChanged || partialChanged) {
                Q_EMIT dataChanged(index(row, Memory), index(row, Memory));
            }
            if (memoryChanged || partialChanged || totalChanged) {
                Q_EMIT dataChanged(index(row, Share), index(row, Share));
            }
        }
    }

protected:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (watched == qApp && event->type() == QEvent::ThemeChange) {
            scheduleIconReload();
        }
        return QAbstractTableModel::eventFilter(watched, event);
    }

private:
    struct CachedIcon {
        QIcon icon;
        bool themed = false;
    };

    CachedIcon loadIcon(const QString &name) const
    {
        if (name.startsWith(u'/') || name.startsWith(u":/"_s)) {
            const QIcon image(name);
            if (!image.isNull()) {
                return {image, false};
            }
        }
        if (name.isEmpty() || name.startsWith(u'/')) {
            return {m_fallbackIcon, true};
        }
        return {QIcon::fromTheme(name, m_fallbackIcon), true};
    }

    std::optional<double> shareOfTotal(const AppMemory &app) const
    {
        if (!app.kib || m_total.value_or(0) == 0) {
            return std::nullopt;
        }
        return std::min(1.0, double(*app.kib) / *m_total);
    }

    QIcon m_fallbackIcon = QIcon::fromTheme(u"application-x-executable"_s);
    QHash<QString, CachedIcon> m_icons;
    bool m_iconReloadPending = false;
    QList<AppMemory> m_rows;
    std::optional<quint64> m_total;
};

AboutWindow::AboutWindow(SystemPaths paths)
    : m_paths(std::move(paths))
    , m_collector(m_paths)
{
    setWindowTitle(tr("About This Computer"));
    setWindowIcon(tuxIcon());

    auto *body = new QVBoxLayout(this);
    body->setContentsMargins(16, 12, 16, 6);
    body->setSpacing(8);

    auto *banner = new QHBoxLayout;
    m_penguin = new QLabel;
    banner->addWidget(m_penguin);
    banner->setSpacing(12);
    auto *identity = new QVBoxLayout;
    identity->setSpacing(2);
    m_banner = plainLabel(tr("Linux"));
    m_banner->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    identity->addWidget(m_banner);
    m_system = plainLabel(tr("Reading system information…"));
    m_system->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    identity->addWidget(m_system);
    banner->addLayout(identity, 1);
    body->addLayout(banner);

    auto *systemMemory = new QGroupBox(tr("System Memory"));
    m_fields = new QGridLayout(systemMemory);
    m_fields->setHorizontalSpacing(16);
    m_fields->setVerticalSpacing(4);
    m_total = memoryField(m_fields, 0, tr("Total RAM"));
    m_available = memoryField(m_fields, 1, tr("Available RAM"));
    m_swap = memoryField(m_fields, 2, tr("Virtual Memory"));
    m_swap->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    body->addWidget(systemMemory);

    m_apps = new QTreeView;
    m_apps->setAccessibleName(tr("Running Applications"));
    m_apps->setRootIsDecorated(false);
    m_apps->setItemsExpandable(false);
    m_apps->setUniformRowHeights(true);
    m_apps->setAlternatingRowColors(true);
    m_apps->setSelectionMode(QAbstractItemView::SingleSelection);
    m_apps->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_apps->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_apps->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    m_apps->setIconSize(QSize(IconSize, IconSize));
    m_model = new ApplicationMemoryModel(m_apps);
    m_apps->setModel(m_model);
    m_apps->setItemDelegateForColumn(Share, new ShareDelegate(m_apps));
    auto *header = m_apps->header();
    header->setStretchLastSection(false);
    header->setSectionResizeMode(Application, QHeaderView::Stretch);
    header->setSectionResizeMode(Memory, QHeaderView::Fixed);
    header->setSectionResizeMode(Share, QHeaderView::Fixed);
    body->addWidget(m_apps, 1);
    body->addWidget(new QSizeGrip(this), 0, Qt::AlignTrailing);
    createMenus();
    connect(m_apps->selectionModel(), &QItemSelectionModel::selectionChanged,
            this, &AboutWindow::updateApplicationActions);
    setFocusPolicy(Qt::StrongFocus);
    setFocus(Qt::OtherFocusReason);

    connect(&m_watcher, &QFutureWatcher<Refresh>::finished, this, &AboutWindow::updateDisplay);
    m_timer = new QTimer(this);
    m_timer->setInterval(2000);
    connect(m_timer, &QTimer::timeout, this, &AboutWindow::refresh);
    for (auto *label : {m_banner, m_system, m_swap}) {
        label->installEventFilter(this);
    }
    updateLayout();
    resize(width(), 330);
}

void AboutWindow::createMenus()
{
    m_menuBar = new QMenuBar(this);
    layout()->setMenuBar(m_menuBar);

    auto *file = m_menuBar->addMenu(tr("&File"));
    file->addAction(tr("Preferences"))->setEnabled(false);
    auto *quit = file->addAction(tr("Quit"), QKeySequence(QKeySequence::Quit), this, &QWidget::close);
    addAction(quit);

    auto *edit = m_menuBar->addMenu(tr("&Edit"));
    m_closeApplication = edit->addAction(tr("Close Selected Application"), this, &AboutWindow::closeSelectedApplication);
    m_endTask = edit->addAction(tr("End Task"), this, &AboutWindow::endSelectedApplication);
    m_closeApplication->setEnabled(false);
    m_endTask->setEnabled(false);

    auto *view = m_menuBar->addMenu(tr("&View"));
    view->addAction(tr("Take Screenshot"), this, [this] {
        QTimer::singleShot(0, this, &AboutWindow::takeScreenshot);
    });
    auto *toggle = view->addAction(tr("Hide Menu Bar"), QKeySequence(Qt::CTRL | Qt::Key_M),
                                   this, &AboutWindow::toggleMenuBar);
    addAction(toggle);

    auto *help = m_menuBar->addMenu(tr("&Help"));
    help->addAction(tr("GitHub Repository"), this, [this] {
        const auto address = u"https://github.com/orlfman/macos9-theme"_s;
        if (!QDesktopServices::openUrl(QUrl(address))) {
            QMessageBox::information(this, tr("GitHub Repository"), address);
        }
    });

    m_menus = m_menuBar->actions();
}

void AboutWindow::toggleMenuBar()
{
    m_menuShown = !m_menuShown;
    // Removing the top-level actions also updates the exported Plasma menu.
    for (auto *action : m_menus) {
        if (m_menuShown) {
            m_menuBar->addAction(action);
        } else {
            m_menuBar->removeAction(action);
        }
    }
    m_menuBar->setVisible(m_menuShown);
    scheduleLayout();
}

void AboutWindow::takeScreenshot()
{
    const auto image = grab().toImage();
    const auto directory = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
    const auto prefix = u"About This Computer %1 "_s.arg(QDateTime::currentDateTime().toString(u"yyyy-MM-dd HH-mm-ss"_s));
    using SaveResult = std::pair<QString, QString>;
    auto *watcher = new QFutureWatcher<SaveResult>(this);
    connect(watcher, &QFutureWatcherBase::finished, this, [this, watcher, directory] {
        const auto [path, error] = watcher->result();
        watcher->deleteLater();
        auto *message = new QMessageBox(error.isEmpty() ? QMessageBox::Information : QMessageBox::Warning,
            tr("Take Screenshot"), QString(), QMessageBox::Ok, this);
        message->setTextFormat(Qt::PlainText);
        message->setText(error.isEmpty() ? tr("Saved screenshot to %1").arg(path)
                                        : tr("Could not save a screenshot in %1.\n%2").arg(directory, error));
        message->setAttribute(Qt::WA_DeleteOnClose);
        message->open();
    });
    watcher->setFuture(QtConcurrent::run([image, directory, prefix]() -> SaveResult {
        if (directory.isEmpty()) {
            return {{}, tr("The Pictures directory is unavailable.")};
        }
        if (!QDir().mkpath(directory)) {
            return {{}, tr("The Pictures directory could not be created.")};
        }
        QFile file(QDir(directory).filePath(prefix + QUuid::createUuid().toString(QUuid::WithoutBraces) + u".png"_s));
        if (!file.open(QIODevice::WriteOnly | QIODevice::NewOnly)) {
            return {{}, file.errorString()};
        }
        if (!image.save(&file, "PNG") || !file.flush()) {
            const auto error = file.error() == QFileDevice::NoError ? tr("PNG encoding failed.") : file.errorString();
            file.close();
            QFile::remove(file.fileName());
            return {{}, error};
        }
        const auto path = file.fileName();
        file.close();
        if (file.error() != QFileDevice::NoError) {
            const auto error = file.errorString();
            QFile::remove(path);
            return {{}, error};
        }
        return {path, {}};
    }));
}

const AppMemory *AboutWindow::selectedApplication() const
{
    const auto rows = m_apps->selectionModel()->selectedRows();
    if (rows.isEmpty()) {
        return nullptr;
    }
    const auto &app = m_model->appAt(rows.front().row());
    if (app.id.isEmpty() || app.id == u"platinum.about"_s || m_paths.root != u"/"_s) {
        return nullptr;
    }
    return &app;
}

QModelIndexList AboutWindow::applicationWindows(const AppMemory &app) const
{
    QModelIndexList windows;
    if (!m_tasks) {
        return windows;
    }
    for (int row = 0; row < m_tasks->rowCount(); ++row) {
        const auto index = m_tasks->index(row, 0);
        const auto pid = index.data(m_taskPlugin->pid).toUInt();
        if (pid > 1 && pid != uint(getpid()) && app.pids.contains(QString::number(pid))
            && index.data(m_taskPlugin->appId).toString() == app.id) {
            windows.append(index);
        }
    }
    return windows;
}

void AboutWindow::updateApplicationActions()
{
    const auto *app = m_timer && m_timer->isActive() ? selectedApplication() : nullptr;
    if (!app && m_tasks) {
        m_tasks->disconnect(this);
        m_tasks->deleteLater();
        m_tasks = nullptr;
    }
    if (app && !m_tasks) {
        if (!m_taskPlugin) {
            QPluginLoader loader(QCoreApplication::applicationDirPath() + u"/libplatinum-about-tasks.so"_s);
            m_taskPlugin = qobject_cast<WindowTasks *>(loader.instance());
            if (!m_taskPlugin) {
                qWarning() << loader.errorString();
                return;
            }
        }
        m_tasks = m_taskPlugin->create(this);
        connect(m_tasks, &QAbstractItemModel::rowsInserted, this, &AboutWindow::updateApplicationActions);
        connect(m_tasks, &QAbstractItemModel::rowsRemoved, this, &AboutWindow::updateApplicationActions);
        connect(m_tasks, &QAbstractItemModel::dataChanged, this,
                [this](const QModelIndex &, const QModelIndex &, const QList<int> &roles) {
            if (roles.isEmpty() || roles.contains(m_taskPlugin->pid) || roles.contains(m_taskPlugin->appId)
                || roles.contains(m_taskPlugin->closable)) {
                updateApplicationActions();
            }
        });
        connect(m_tasks, &QAbstractItemModel::modelReset, this, &AboutWindow::updateApplicationActions);
    }
    const auto windows = app ? applicationWindows(*app) : QModelIndexList();
    m_closeApplication->setEnabled(!m_endingTask && std::ranges::any_of(windows, [this](const auto &index) {
        return index.data(m_taskPlugin->closable).toBool();
    }));
    m_endTask->setEnabled(!m_endingTask && app && std::ranges::any_of(windows, [this, app](const auto &index) {
        const auto pid = index.data(m_taskPlugin->pid).toString();
        return app->controlExecutables.contains(pid) || app->scopes.contains(pid);
    }));
}

void AboutWindow::closeSelectedApplication()
{
    if (const auto *app = selectedApplication()) {
        for (const auto &window : applicationWindows(*app)) {
            if (window.data(m_taskPlugin->closable).toBool()) {
                m_taskPlugin->closeWindow(m_tasks, window);
            }
        }
    }
}

void AboutWindow::endSelectedApplication()
{
    const auto *app = selectedApplication();
    if (!app || m_endingTask) {
        return;
    }
    QSet<QString> pids;
    for (const auto &window : applicationWindows(*app)) {
        pids.insert(window.data(m_taskPlugin->pid).toString());
    }

    const QByteArray key = QGuiApplication::platformName().startsWith(u"wayland"_s) ? "WAYLAND_DISPLAY" : "DISPLAY";
    const auto display = graphicalDisplay(key, key + '=' + qgetenv(key) + '\0'
                                          + "XDG_RUNTIME_DIR=" + qgetenv("XDG_RUNTIME_DIR"));
    m_endingTask = true;
    updateApplicationActions();
    auto *watcher = new QFutureWatcher<std::shared_ptr<const EndTargets>>(this);
    connect(watcher, &QFutureWatcherBase::finished, this, [this, watcher, name = app->name] {
        const auto targets = watcher->result();
        watcher->deleteLater();
        if (hasEndTargets(*targets)) {
            confirmEndTask(name, targets);
            return;
        }
        auto *message = new QMessageBox(QMessageBox::Information, tr("End Task"), QString(), QMessageBox::Ok, this);
        message->setTextFormat(Qt::PlainText);
        message->setText(tr("No running processes for %1 could be verified in this session.").arg(name));
        message->setAttribute(Qt::WA_DeleteOnClose);
        message->open();
        m_endingTask = false;
        updateApplicationActions();
    });
    watcher->setFuture(QtConcurrent::run(prepareEndTask, *app, pids, key, display));
}

void AboutWindow::confirmEndTask(const QString &name, std::shared_ptr<const EndTargets> targets)
{
    auto *confirm = new QMessageBox(QMessageBox::Warning, tr("End Task"), QString(),
                                    QMessageBox::Cancel, this);
    confirm->setAttribute(Qt::WA_DeleteOnClose);
    confirm->setTextFormat(Qt::PlainText);
    confirm->setText(tr("End %1?\n\nAll verified instances will be forced to quit. Unsaved work may be lost.").arg(name));
    auto *end = confirm->addButton(tr("End Task"), QMessageBox::DestructiveRole);
    confirm->setDefaultButton(QMessageBox::Cancel);
    connect(confirm, &QDialog::finished, this, [this, confirm, end, targets] {
        if (confirm->clickedButton() != end) {
            m_endingTask = false;
            updateApplicationActions();
            return;
        }
        auto *watcher = new QFutureWatcher<EndResult>(this);
        connect(watcher, &QFutureWatcherBase::finished, this, [this, watcher] {
            const auto result = watcher->result();
            watcher->deleteLater();
            if (result.failed) {
                QMessageBox::warning(this, tr("End Task"),
                    tr("Termination requested for %1 processes. Could not end %2 processes.")
                        .arg(result.ended).arg(result.failed));
            } else if (!result.ended) {
                QMessageBox::information(this, tr("End Task"), tr("The verified processes have already exited."));
            }
            m_endingTask = false;
            updateApplicationActions();
            refresh();
        });
        watcher->setFuture(QtConcurrent::run([targets] { return endTask(*targets); }));
    });
    confirm->open();
}

AboutWindow::~AboutWindow()
{
    m_stop.request_stop();
    m_watcher.waitForFinished();
}

bool AboutWindow::event(QEvent *ev)
{
    const bool handled = QWidget::event(ev);
    if (!m_timer) {
        return handled;
    }
    switch (ev->type()) {
    case QEvent::Show:
    case QEvent::Hide:
    case QEvent::WindowStateChange:
        updateSampling();
        break;
    case QEvent::FontChange:
    case QEvent::ApplicationFontChange:
    case QEvent::DevicePixelRatioChange:
        scheduleLayout();
        break;
    case QEvent::StyleChange:
        scheduleLayout();
        m_model->scheduleIconReload();
        break;
    case QEvent::ThemeChange:
        m_model->scheduleIconReload();
        break;
    default:
        break;
    }
    return handled;
}

bool AboutWindow::eventFilter(QObject *watched, QEvent *ev)
{
    if (watched == windowHandle() && ev->type() == QEvent::Expose) {
        updateSampling();
    } else if (ev->type() == QEvent::Resize || ev->type() == QEvent::DevicePixelRatioChange) {
        scheduleLayout();
    }
    return QWidget::eventFilter(watched, ev);
}

void AboutWindow::showEvent(QShowEvent *ev)
{
    QWidget::showEvent(ev);
    if (auto *handle = windowHandle()) {
        handle->installEventFilter(this);
    }
    scheduleLayout();
}

void AboutWindow::updateSampling()
{
    const auto *handle = windowHandle();
    const bool exposed = !handle || handle->isExposed();
    if (isVisible() && !isMinimized() && exposed) {
        if (!m_timer->isActive()) {
            m_timer->start();
            updateApplicationActions();
            refresh();
        }
    } else {
        m_timer->stop();
        if (m_tasks) {
            updateApplicationActions();
        }
        m_stop.request_stop();
    }
}

void AboutWindow::scheduleLayout()
{
    if (!m_layoutPending) {
        m_layoutPending = true;
        QTimer::singleShot(0, this, &AboutWindow::updateLayout);
    }
}

void AboutWindow::updateLayout()
{
    m_layoutPending = false;
    QFont bold = font();
    bold.setBold(true);
    for (auto *label : {m_total, m_available, m_swap}) {
        if (label->font() != bold) {
            label->setFont(bold);
        }
    }
    const auto typicalZram = tr("%1 compressed (zram)").arg(readableSize(999ULL * 1024 * 1024));
    m_fields->setColumnMinimumWidth(2, QFontMetrics(bold).horizontalAdvance(typicalZram) + 2);
    auto *header = m_apps->header();
    const QFontMetrics metrics(header->font());
    header->resizeSection(Memory, metrics.horizontalAdvance(tr("Unavailable")) + 24);
    header->resizeSection(Share, std::max(164, metrics.horizontalAdvance(tr("Share of RAM")) + 24));
    const int neededWidth = std::max({548, layout()->minimumSize().width(),
                                    header->sectionSize(Memory) + header->sectionSize(Share)
                                        + metrics.horizontalAdvance(tr("Application")) * 2 + 40});
    if (minimumWidth() != neededWidth) {
        setFixedWidth(neededWidth);
    }
    const qreal ratio = windowHandle() ? windowHandle()->devicePixelRatio() : devicePixelRatioF();
    if (m_penguin->pixmap().isNull() || !qFuzzyCompare(m_penguin->pixmap().devicePixelRatio(), ratio)) {
        m_penguin->setPixmap(windowIcon().pixmap(QSize(48, 48), ratio));
    }
    layout()->activate();
    if (m_machine) {
        QFont bannerFont = font();
        bannerFont.setFamily(u"serif"_s);
        bannerFont.setStyleHint(QFont::Serif);
        bannerFont.setPointSizeF(std::max(20.0, bannerFont.pointSizeF() + 9));
        bannerFont.setStretch(QFont::SemiCondensed);
        const int available = m_banner->contentsRect().width();
        const int textWidth = QFontMetrics(bannerFont).horizontalAdvance(m_machine->bannerName);
        if (textWidth > available && available > 0) {
            bannerFont.setStretch(std::max(1, bannerFont.stretch() * available / textWidth));
        }
        if (m_banner->font() != bannerFont) {
            m_banner->setFont(bannerFont);
        }
        m_banner->setText(m_banner->fontMetrics().elidedText(m_machine->bannerName, Qt::ElideRight, available));
        m_system->setText(m_system->fontMetrics().elidedText(m_systemText, Qt::ElideRight, m_system->contentsRect().width()));
    }
    if (!m_swapText.isEmpty()) {
        m_swap->setText(m_swap->fontMetrics().elidedText(m_swapText, Qt::ElideRight, m_swap->contentsRect().width()));
    }
}

void AboutWindow::refresh()
{
    if (m_refreshActive || !m_timer->isActive()) {
        return;
    }
    m_refreshActive = true;
    m_stop = std::stop_source();
    m_watcher.setFuture(QtConcurrent::run([this, current = m_machine, stop = m_stop.get_token()] {
        auto machine = current ? *current : readMachineInfo(m_paths, stop);
        auto memory = stop.stop_requested() ? MemorySnapshot{} : m_collector.read(machine.prettyName, stop);
        return Refresh{std::move(machine), std::move(memory)};
    }));
}

void AboutWindow::updateDisplay()
{
    auto result = m_watcher.result();
    m_refreshActive = false;
    if (m_stop.stop_requested()) {
        refresh();
        return;
    }
    if (!m_machine) {
        m_machine = result.machine;
        const auto kernel = m_machine->kernelRelease.isEmpty() ? tr("Linux")
                                                               : tr("Linux %1").arg(m_machine->kernelRelease);
        m_systemText = m_machine->plasmaVersion.isEmpty() ? kernel
            : tr("%1   •   KDE Plasma %2").arg(kernel, m_machine->plasmaVersion);
        m_banner->setToolTip(textTooltip(m_machine->bannerName));
        m_system->setToolTip(textTooltip(m_systemText));
    }
    const auto &memory = result.memory;
    m_total->setText(memory.total ? readableSize(*memory.total) : tr("Unavailable"));
    m_available->setText(memory.available ? readableSize(*memory.available) : tr("Unavailable"));
    QString swapDetails;
    if (!memory.swaps) {
        m_swapText = tr("Unavailable");
    } else if (memory.swaps->isEmpty()) {
        m_swapText = tr("Off");
    } else if (memory.swaps->size() == 1) {
        m_swapText = swapDescription(memory.swaps->front());
        swapDetails = textTooltip(memory.swaps->front().path);
    } else {
        const quint64 total = std::accumulate(memory.swaps->cbegin(), memory.swaps->cend(), quint64(0),
            [](quint64 sum, const SwapDevice &swap) {
                constexpr quint64 maxKib = std::numeric_limits<quint64>::max();
                return swap.kib > maxKib - sum ? maxKib : sum + swap.kib;
            });
        QStringList breakdown;
        for (const auto &swap : *memory.swaps) {
            breakdown.append(tr("%1 · %2").arg(swap.path, swapDescription(swap)).toHtmlEscaped());
        }
        m_swapText = tr("%1 on %n devices", nullptr, int(memory.swaps->size())).arg(readableSize(total));
        swapDetails = u"<qt>"_s + breakdown.join(u"<br>"_s) + u"</qt>"_s;
    }
    m_swap->setToolTip(swapDetails);
    const auto selected = m_apps->selectionModel()->selectedRows();
    const QPersistentModelIndex previous = selected.isEmpty() ? QModelIndex() : selected.front();
    m_model->update(std::move(result.memory.apps), memory.total);
    if (!selected.isEmpty() && !previous.isValid()) {
        // The view can advance to the next row when the selected app exits.
        m_apps->selectionModel()->clearSelection();
    }
    if (m_tasks) {
        updateApplicationActions();
    }
    scheduleLayout();
}
}
