#pragma once

#include <QHash>
#include <QList>
#include <QMap>
#include <QSet>
#include <QStringList>

#include <optional>
#include <stop_token>

namespace About
{
struct SystemPaths {
    QString root = QStringLiteral("/");
    QStringList dataDirs;
    QStringList desktops;
    uint uid = 0;
    QString plasmaShell;

    QString path(const QString &relative) const;
};

struct MachineInfo {
    QString bannerName;
    QString prettyName;
    QString kernelRelease;
    QString plasmaVersion;
};

struct SwapDevice {
    QString path;
    QString type;
    quint64 kib = 0;
};

struct AppMemory {
    QString id;
    QString name;
    QString icon;
    std::optional<quint64> kib;
    bool partial = false;
    QSet<QString> pids;
    QHash<QString, QString> scopes;
    QHash<QString, QString> controlExecutables; // Verified executable by PID for unscoped processes.
};

struct MemorySnapshot {
    std::optional<quint64> total;
    std::optional<quint64> available;
    // A missing value means the swap table was unreadable.
    std::optional<QList<SwapDevice>> swaps;
    QList<AppMemory> apps;
};

QString normalizedProcessExe(QString target);
SystemPaths systemPaths();
MachineInfo readMachineInfo(const SystemPaths &paths, std::stop_token stop = {});
MemorySnapshot readMemory(const SystemPaths &paths, const QString &prettyName, std::stop_token stop = {});

class MemoryCollector
{
public:
    explicit MemoryCollector(SystemPaths paths) : m_paths(std::move(paths)) {}
    MemorySnapshot read(const QString &prettyName, std::stop_token stop = {});

private:
    struct DesktopEntry {
        QByteArray nativePath;
        qint64 mtimeSec = 0;
        qint64 mtimeNsec = 0;
        qint64 ctimeSec = 0;
        qint64 ctimeNsec = 0;
        qint64 size = -1;
        quint64 ino = 0;
        QString name;
        QString icon;
        QString exe;
        QString wrapperDir;
    };

    struct WatchedDir {
        QByteArray nativePath;
        bool exists = false;
        qint64 mtimeSec = 0;
        qint64 mtimeNsec = 0;
        qint64 ctimeSec = 0;
        qint64 ctimeNsec = 0;
        quint64 ino = 0;
        quint64 nlink = 0;
    };

    struct WatchedLink {
        QByteArray nativePath;
        bool hasFile;
    };

    bool desktopFilesChanged() const;
    void refreshDesktopFiles();
    void refreshDesktopEntry(const QString &id, const QByteArray &nativePath);
    bool ensureProcessIndex(std::stop_token stop);

    SystemPaths m_paths;
    QList<WatchedDir> m_watchedDirs;
    QList<WatchedLink> m_watchedLinks;
    QMap<QString, QByteArray> m_files;
    QHash<QString, DesktopEntry> m_entries;
    QHash<QString, QSet<QString>> m_launchers;
    QHash<QString, QSet<QString>> m_wrapperDirs;
    QByteArray m_readBuffer;
    bool m_filesLoaded = false;
    bool m_indexValid = false;
};
}
