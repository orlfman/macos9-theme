#include "systemdata.h"

#include <KConfigGroup>
#include <KDesktopFile>
#include <KOSRelease>
#include <KShell>

#include <QDate>
#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QMap>
#include <QProcess>
#include <QRegularExpression>
#include <QSet>
#include <QStandardPaths>

#include <algorithm>
#include <sys/stat.h>
#include <unistd.h>

using namespace Qt::StringLiterals;

namespace About
{
namespace
{
std::optional<QByteArray> readFile(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return std::nullopt;
    }
    const auto bytes = file.readAll();
    return file.error() == QFileDevice::NoError ? std::optional(bytes) : std::nullopt;
}

bool readFileInto(const QString &path, QByteArray &out)
{
    out.truncate(0);
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return false;
    }
    char chunk[4096];
    for (;;) {
        const qint64 n = file.read(chunk, sizeof(chunk));
        if (n > 0) {
            out.append(chunk, qsizetype(n));
        } else if (n == 0) {
            break;
        } else {
            return false;
        }
    }
    return file.error() == QFileDevice::NoError;
}

std::optional<quint64> parseKibLine(QByteArrayView line, QByteArrayView key)
{
    if (line.size() <= key.size() || !line.startsWith(key) || line[key.size()] != ':') {
        return std::nullopt;
    }
    const auto isSpace = [](char ch) { return ch == ' ' || ch == '\t' || ch == '\r'; };
    qsizetype pos = key.size() + 1;
    while (pos < line.size() && isSpace(line[pos])) {
        ++pos;
    }
    const qsizetype numStart = pos;
    while (pos < line.size() && line[pos] >= '0' && line[pos] <= '9') {
        ++pos;
    }
    if (pos == numStart) {
        return std::nullopt;
    }
    const auto numView = line.sliced(numStart, pos - numStart);
    const qsizetype unitSpaceStart = pos;
    while (pos < line.size() && isSpace(line[pos])) {
        ++pos;
    }
    if (pos == unitSpaceStart || line.size() - pos < 2 || line.sliced(pos, 2) != "kB") {
        return std::nullopt;
    }
    pos += 2;
    while (pos < line.size() && isSpace(line[pos])) {
        ++pos;
    }
    if (pos != line.size()) {
        return std::nullopt;
    }
    bool ok = false;
    const auto value = numView.toULongLong(&ok);
    return ok ? std::optional(value) : std::nullopt;
}

template <typename Callback>
void forEachLine(QByteArrayView bytes, Callback &&callback)
{
    qsizetype start = 0;
    while (start < bytes.size()) {
        const qsizetype end = bytes.indexOf('\n', start);
        const qsizetype length = (end < 0 ? bytes.size() : end) - start;
        if (!callback(bytes.sliced(start, length))) {
            return;
        }
        if (end < 0) {
            return;
        }
        start = end + 1;
    }
}

struct MeminfoSummary {
    std::optional<quint64> total;
    std::optional<quint64> available;
};

MeminfoSummary parseMeminfo(QByteArrayView bytes)
{
    MeminfoSummary summary;
    forEachLine(bytes, [&](QByteArrayView line) {
        if (!summary.total) {
            summary.total = parseKibLine(line, "MemTotal");
        }
        if (!summary.available) {
            summary.available = parseKibLine(line, "MemAvailable");
        }
        return !(summary.total && summary.available);
    });
    return summary;
}

struct PssReading {
    std::optional<quint64> pss;
    std::optional<quint64> pssFile;
};

PssReading parsePss(QByteArrayView bytes)
{
    PssReading reading;
    forEachLine(bytes, [&](QByteArrayView line) {
        if (!reading.pss) {
            reading.pss = parseKibLine(line, "Pss");
        }
        if (!reading.pssFile) {
            reading.pssFile = parseKibLine(line, "Pss_File");
        }
        return !(reading.pss && reading.pssFile);
    });
    return reading;
}

QString decodeSwapPath(const QByteArray &encoded)
{
    QByteArray decoded;
    for (qsizetype i = 0; i < encoded.size(); ++i) {
        if (encoded[i] == '\\' && i + 3 < encoded.size()) {
            const auto digits = encoded.mid(i + 1, 3);
            bool ok = false;
            const int value = digits.toInt(&ok, 8);
            if (ok && value > 0 && value <= 255
                && std::ranges::all_of(digits, [](char digit) { return digit >= '0' && digit <= '7'; })) {
                decoded.append(char(value));
                i += 3;
                continue;
            }
        }
        decoded.append(encoded[i]);
    }
    return QFile::decodeName(decoded);
}

std::optional<QList<SwapDevice>> readSwaps(const QString &path)
{
    const auto bytes = readFile(path);
    if (!bytes || !bytes->startsWith("Filename")) {
        return std::nullopt;
    }
    QList<SwapDevice> devices;
    for (const auto &line : bytes->split('\n').sliced(1)) {
        if (line.trimmed().isEmpty()) {
            continue;
        }
        const auto columns = line.simplified().split(' ');
        if (columns.size() != 5) {
            return std::nullopt;
        }
        bool ok = false;
        const auto kib = columns[2].toULongLong(&ok);
        if (!ok) {
            return std::nullopt;
        }
        devices.append({decodeSwapPath(columns[0]), QString::fromLatin1(columns[1]), kib});
    }
    return devices;
}

using DesktopFiles = QMap<QString, QByteArray>;
using ProcessGroups = QMap<QString, QSet<QString>>;

bool visibleApp(const KDesktopFile &file, const QStringList &desktops)
{
    const auto group = file.desktopGroup();
    if (!file.hasApplicationType() || file.readName().isEmpty()
        || group.readEntry("Hidden", false) || group.readEntry("NoDisplay", false)) {
        return false;
    }
    const auto only = group.readXdgListEntry("OnlyShowIn");
    const auto exclude = group.readXdgListEntry("NotShowIn");
    return (only.isEmpty() || std::ranges::any_of(desktops, [&](const auto &name) { return only.contains(name); }))
        && std::ranges::none_of(desktops, [&](const auto &name) { return exclude.contains(name); });
}

bool excludedUnit(const QString &unit)
{
    return unit.endsWith(u"@autostart.service"_s) || unit.startsWith(u"app-dbus"_s);
}

QString unescapeUnit(QStringView id)
{
    auto input = id.toUtf8();
    QByteArray decoded;
    for (qsizetype i = 0; i < input.size(); ++i) {
        if (i + 3 < input.size() && input[i] == '\\' && input[i + 1] == 'x') {
            const auto digits = input.mid(i + 2, 2);
            bool ok = false;
            const auto byte = digits.toUInt(&ok, 16);
            if (ok && byte && std::ranges::all_of(digits, [](char c) {
                    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
                })) {
                decoded.append(char(byte));
                i += 3;
                continue;
            }
        }
        decoded.append(input[i]);
    }
    return QString::fromUtf8(decoded);
}

// An empty ID denotes a recognized app unit without a desktop entry.
std::optional<QString> appId(const QString &unit, const DesktopFiles &files)
{
    static const auto uuid = u"[a-fA-F0-9]{8}(?:-[a-fA-F0-9]{4}){3}-[a-fA-F0-9]{12}"_s;
    static const QRegularExpression unitPattern(
        uR"(^(?:app-(.+?)(?:@[^@]+)?\.service|app-(.+?)-(?:%1|[A-Za-z0-9]+)\.scope|(snap\..+)[.-]%1\.scope)$)"_s.arg(uuid));
    const auto match = unitPattern.match(unit);
    if (!match.hasMatch()) {
        return std::nullopt;
    }
    const auto id = match.captured(1) + match.captured(2) + match.captured(3);
    QStringList candidates{id};
    if (!match.captured(3).isEmpty()) {
        auto exported = id.mid(5);
        candidates.append(exported.replace(u'.', u'_'));
    } else {
        // Split launcher prefixes before decoding escaped dashes inside IDs.
        for (auto separator = id.indexOf(u'-'); separator >= 0; separator = id.indexOf(u'-', separator + 1)) {
            candidates.append(id.mid(separator + 1));
        }
    }
    for (auto candidate : candidates) {
        candidate = unescapeUnit(candidate);
        if (candidate.endsWith(u".desktop"_s)) {
            candidate.chop(QStringView(u".desktop").size());
        }
        if (!candidate.isEmpty() && files.contains(candidate)) {
            return candidate;
        }
    }
    return QString();
}

void collectPids(const QString &path, QSet<QString> &pids)
{
    if (const auto bytes = readFile(QDir(path).filePath(u"cgroup.procs"_s))) {
        for (const auto &line : bytes->split('\n')) {
            bool ok = false;
            const uint pid = line.toUInt(&ok);
            if (ok && pid > 0) {
                pids.insert(QString::number(pid));
            }
        }
    }
}

void cgroupApps(const QDir &slice, const DesktopFiles &files, ProcessGroups &groups,
                QSet<QString> &unmatched, QSet<QString> &excluded,
                QHash<QString, QString> &scopes, const QString &cgroupRoot)
{
    for (const auto &unit : slice.entryList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks)) {
        const auto root = slice.filePath(unit);
        const bool ignored = excludedUnit(unit);
        if (!ignored && unit.endsWith(u".slice"_s)) {
            cgroupApps(QDir(root), files, groups, unmatched, excluded, scopes, cgroupRoot);
            continue;
        }
        const auto id = ignored ? std::nullopt : appId(unit, files);
        QSet<QString> pids;
        collectPids(root, pids);
        QDirIterator children(root, QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks,
                              QDirIterator::Subdirectories);
        while (children.hasNext()) {
            collectPids(children.next(), pids);
        }
        if (!id) {
            excluded.unite(pids);
        } else if (id->isEmpty()) {
            unmatched.unite(pids);
        } else {
            const auto scope = root.mid(cgroupRoot.size());
            for (const auto &pid : pids) {
                if (scopes.contains(pid)) {
                    scopes[pid].clear();
                } else {
                    scopes.insert(pid, scope);
                }
            }
            groups[*id].unite(pids);
        }
    }
}

QString desktopExecutable(const KDesktopFile &file)
{
    const auto words = KShell::splitArgs(file.desktopGroup().readEntry("Exec"));
    qsizetype at = 0;
    if (!words.isEmpty() && QFileInfo(words.front()).fileName() == u"env"_s) {
        for (++at; at < words.size(); ++at) {
            const auto &word = words[at];
            if (word == u"--"_s) {
                ++at;
                break;
            }
            if (word == u"-u"_s || word == u"--unset"_s || word == u"-C"_s || word == u"--chdir"_s) {
                ++at;
            } else if (!word.startsWith(u'-') && !word.contains(u'=')) {
                break;
            }
        }
    }
    if (at >= words.size()) {
        return {};
    }
    const auto &exe = words[at];
    const auto absolute = QDir::isAbsolutePath(exe) ? exe : QStandardPaths::findExecutable(exe);
    if (absolute.isEmpty()) {
        return exe;
    }
    const auto canonical = QFileInfo(absolute).canonicalFilePath();
    return canonical.isEmpty() ? absolute : canonical;
}

struct ProcessStat {
    QByteArray state;
    QString parent;
};

ProcessStat processStat(const QDir &process)
{
    const auto stat = readFile(process.filePath(u"stat"_s)).value_or(QByteArray());
    const auto endOfName = stat.lastIndexOf(')');
    const auto parts = stat.mid(endOfName + 1).simplified().split(' ');
    return endOfName >= 0 && parts.size() >= 2 ? ProcessStat{parts[0], QString::fromLatin1(parts[1])} : ProcessStat{};
}

QString processExe(const QDir &process)
{
    return normalizedProcessExe(QFileInfo(process.filePath(u"exe"_s)).symLinkTarget());
}

QString wrapperDirectory(const QString &exe)
{
    const auto dir = QFileInfo(exe).path();
    // Match alternatives only next to a script in a private package
    // directory. Shared executable directories would mix unrelated apps.
    if (!(dir.startsWith(u"/usr/lib/"_s) || dir.startsWith(u"/usr/lib64/"_s)
          || dir.startsWith(u"/usr/local/lib/"_s) || dir.startsWith(u"/opt/"_s))
        || QFileInfo(dir).fileName() == u"bin"_s) {
        return {};
    }
    QFile file(exe);
    return file.open(QIODevice::ReadOnly) && file.read(2) == "#!" ? dir : QString();
}

using IdsByPath = QHash<QString, QSet<QString>>;

QString uniqueId(const QSet<QString> &ids)
{
    return ids.size() == 1 ? *ids.begin() : QString();
}

void attributeProcesses(const SystemPaths &paths, const IdsByPath &launchers, const IdsByPath &wrapperDirs,
                        const QSet<QString> &unmatched, const QSet<QString> &excluded,
                        bool fallback, ProcessGroups &groups, std::stop_token stop)
{
    if (!fallback && unmatched.isEmpty()) {
        return;
    }
    const QDir proc(paths.path(u"proc"_s));
    QHash<QString, QString> known;
    for (auto group = groups.cbegin(); group != groups.cend(); ++group) {
        for (const auto &pid : *group) {
            known.insert(pid, group.key());
        }
    }

    struct ProcessIdentity {
        QString parent;
        QString app;
    };
    QHash<QString, ProcessIdentity> identities;
    const auto identityFor = [&](const QString &pid) {
        if (const auto found = identities.constFind(pid); found != identities.cend()) {
            return *found;
        }
        ProcessIdentity identity;
        const QDir process(proc.filePath(pid));
        if (QFileInfo(process.path()).ownerId() == paths.uid) {
            identity.parent = processStat(process).parent;
            const auto exe = processExe(process);
            if (!exe.isEmpty()) {
                const QFileInfo file(exe);
                identity.app = uniqueId(launchers.value(exe));
                if (identity.app.isEmpty()) {
                    identity.app = uniqueId(launchers.value(file.fileName()));
                }
                if (identity.app.isEmpty()) {
                    identity.app = uniqueId(wrapperDirs.value(file.path()));
                }
            }
        }
        identities.insert(pid, identity);
        return identity;
    };
    const auto resolve = [&](const QString &pid) {
        QString id;
        QSet<QString> seen;
        for (auto ancestor = pid; !ancestor.isEmpty() && !seen.contains(ancestor);) {
            if (stop.stop_requested() || excluded.contains(ancestor)) {
                return QString();
            }
            if (known.contains(ancestor)) {
                return known.value(ancestor);
            }
            seen.insert(ancestor);
            const auto identity = identityFor(ancestor);
            if (!identity.app.isEmpty()) {
                id = identity.app;
            }
            ancestor = identity.parent;
        }
        return id;
    };
    auto candidates = unmatched;
    if (fallback) {
        for (const auto &pid : proc.entryList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks)) {
            bool ok = false;
            if (pid.toUInt(&ok) > 0 && ok) {
                candidates.insert(pid);
            }
        }
    }
    for (const auto &pid : candidates) {
        if (stop.stop_requested()) {
            return;
        }
        if (known.contains(pid)) {
            continue;
        }
        const auto id = resolve(pid);
        if (!id.isEmpty()) {
            groups[id].insert(pid);
        }
    }
}

QString plasmaVersion(const SystemPaths &paths, std::stop_token stop)
{
    for (const auto &dataDir : paths.dataDirs) {
        for (const auto &session : {u"wayland-sessions/plasma.desktop"_s,
                                    u"xsessions/plasmax11.desktop"_s, u"xsessions/plasma.desktop"_s}) {
            const auto file = QDir(dataDir).filePath(session);
            if (QFileInfo(file).isFile()) {
                const auto version = KDesktopFile(file).desktopGroup().readEntry("X-KDE-PluginInfo-Version");
                if (!version.isEmpty()) {
                    return version;
                }
            }
        }
    }
    if (paths.plasmaShell.isEmpty() || stop.stop_requested()) {
        return {};
    }
    QProcess process;
    process.start(paths.plasmaShell, {u"--version"_s});
    QElapsedTimer elapsed;
    elapsed.start();
    while (process.state() != QProcess::NotRunning && !stop.stop_requested() && elapsed.elapsed() < 500) {
        process.waitForFinished(40);
    }
    if (process.state() != QProcess::NotRunning) {
        process.kill();
        process.waitForFinished();
        return {};
    }
    if (stop.stop_requested() || process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0) {
        return {};
    }
    const auto output = QString::fromLocal8Bit(process.readAllStandardOutput()).trimmed();
    const auto prefix = u"plasmashell "_s;
    return output.startsWith(prefix) ? output.mid(prefix.size()) : QString();
}
}

QString normalizedProcessExe(QString exe)
{
    if (exe.endsWith(u" (deleted)"_s)) {
        exe.chop(QStringView(u" (deleted)").size());
    }
    return exe;
}

QString SystemPaths::path(const QString &relative) const
{
    return QDir(root).filePath(relative);
}

SystemPaths systemPaths()
{
    SystemPaths paths;
    paths.dataDirs = QStandardPaths::standardLocations(QStandardPaths::GenericDataLocation);
    paths.dataDirs.append(QDir(paths.dataDirs.front()).filePath(u"flatpak/exports/share"_s));
    paths.dataDirs.append({u"/var/lib/flatpak/exports/share"_s, u"/var/lib/snapd/desktop"_s});
    paths.dataDirs.removeDuplicates();
    paths.desktops = qEnvironmentVariable("XDG_CURRENT_DESKTOP").split(u':', Qt::SkipEmptyParts);
    paths.uid = getuid();
    paths.plasmaShell = QStandardPaths::findExecutable(u"plasmashell"_s);
    return paths;
}

MachineInfo readMachineInfo(const SystemPaths &paths, std::stop_token stop)
{
    MachineInfo result{u"Linux"_s, u"Linux"_s, {}, {}};
    for (const auto &relative : {u"etc/os-release"_s, u"usr/lib/os-release"_s}) {
        const auto path = paths.path(relative);
        if (!QFileInfo(path).isReadable()) {
            continue;
        }
        const KOSRelease release(path);
        const auto version = release.versionId();
        static const QRegularExpression releaseNumber(uR"(^[0-9]+(?:\.[0-9]+)*$)"_s);
        static const QRegularExpression nameSeparator(uR"([^\p{L}\p{N}.]+)"_s);
        result.bannerName = release.name();
        result.prettyName = release.prettyName();
        const auto nameWords = result.bannerName.split(nameSeparator, Qt::SkipEmptyParts);
        if (release.buildId().compare(u"rolling"_s, Qt::CaseInsensitive) != 0
            && releaseNumber.match(version).hasMatch()
            && !nameWords.contains(version) && !nameWords.contains(u'v' + version, Qt::CaseInsensitive)
            && !QDate::fromString(version, u"yyyyMMdd"_s).isValid()
            && !QDate::fromString(version, u"yyyy.MM.dd"_s).isValid()) {
            result.bannerName += u' ' + version;
        }
        break;
    }
    result.kernelRelease = QString::fromLatin1(readFile(paths.path(u"proc/sys/kernel/osrelease"_s))
                                                  .value_or(QByteArray()).trimmed());
    result.plasmaVersion = plasmaVersion(paths, stop);
    return result;
}

MemorySnapshot readMemory(const SystemPaths &paths, const QString &prettyName, std::stop_token stop)
{
    MemoryCollector collector(paths);
    return collector.read(prettyName, stop);
}

bool MemoryCollector::desktopFilesChanged() const
{
    if (!m_filesLoaded) {
        return true;
    }
    for (const auto &dir : m_watchedDirs) {
        struct stat st {};
        const bool exists = ::stat(dir.nativePath.constData(), &st) == 0 && S_ISDIR(st.st_mode);
        if (exists != dir.exists) {
            return true;
        }
        if (exists
            && (qint64(st.st_mtim.tv_sec) != dir.mtimeSec || qint64(st.st_mtim.tv_nsec) != dir.mtimeNsec
                || qint64(st.st_ctim.tv_sec) != dir.ctimeSec || qint64(st.st_ctim.tv_nsec) != dir.ctimeNsec
                || quint64(st.st_ino) != dir.ino || quint64(st.st_nlink) != dir.nlink)) {
            return true;
        }
    }
    for (const auto &link : m_watchedLinks) {
        struct stat st {};
        const bool hasFile = ::stat(link.nativePath.constData(), &st) == 0 && S_ISREG(st.st_mode);
        if (hasFile != link.hasFile) {
            return true;
        }
    }
    return false;
}

void MemoryCollector::refreshDesktopFiles()
{
    m_files.clear();
    m_watchedDirs.clear();
    m_watchedLinks.clear();
    const auto watchDir = [&](const QString &path) {
        const QByteArray native = QFile::encodeName(path);
        struct stat st {};
        const bool exists = ::stat(native.constData(), &st) == 0 && S_ISDIR(st.st_mode);
        m_watchedDirs.append({native, exists,
                              exists ? qint64(st.st_mtim.tv_sec) : 0,
                              exists ? qint64(st.st_mtim.tv_nsec) : 0,
                              exists ? qint64(st.st_ctim.tv_sec) : 0,
                              exists ? qint64(st.st_ctim.tv_nsec) : 0,
                              exists ? quint64(st.st_ino) : 0,
                              exists ? quint64(st.st_nlink) : 0});
        return exists;
    };
    for (const auto &dir : m_paths.dataDirs) {
        const QDir applications(QDir(dir).filePath(u"applications"_s));
        if (!watchDir(applications.path())) {
            continue;
        }
        QDirIterator subdirs(applications.path(), QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks,
                             QDirIterator::Subdirectories);
        while (subdirs.hasNext()) {
            watchDir(subdirs.next());
        }
        // System includes dangling symlinks. Their targets can change elsewhere
        // without changing any of the applications directory timestamps.
        QDirIterator it(applications.path(), {u"*.desktop"_s}, QDir::Files | QDir::System, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            const auto info = it.nextFileInfo();
            const auto path = info.filePath();
            const bool hasFile = info.isFile();
            const auto nativePath = QFile::encodeName(path);
            if (info.isSymLink()) {
                m_watchedLinks.append({nativePath, hasFile});
            }
            if (!hasFile) {
                continue;
            }
            auto id = applications.relativeFilePath(path);
            id.chop(QStringView(u".desktop").size());
            id.replace(u'/', u'-');
            if (!id.isEmpty() && !m_files.contains(id)) {
                m_files.insert(id, nativePath);
            }
        }
    }
    for (auto it = m_entries.begin(); it != m_entries.end();) {
        it = m_files.contains(it.key()) ? ++it : m_entries.erase(it);
    }
    m_filesLoaded = true;
    m_indexValid = false;
}

void MemoryCollector::refreshDesktopEntry(const QString &id, const QByteArray &nativePath)
{
    auto &entry = m_entries[id];
    struct stat st {};
    if (nativePath.isEmpty() || ::stat(nativePath.constData(), &st) != 0 || !S_ISREG(st.st_mode)) {
        if (!entry.nativePath.isEmpty()) {
            entry = {};
            m_indexValid = false;
        }
        return;
    }
    if (entry.nativePath != nativePath || entry.mtimeSec != qint64(st.st_mtim.tv_sec)
        || entry.mtimeNsec != qint64(st.st_mtim.tv_nsec)
        || entry.ctimeSec != qint64(st.st_ctim.tv_sec)
        || entry.ctimeNsec != qint64(st.st_ctim.tv_nsec)
        || entry.size != qint64(st.st_size) || entry.ino != quint64(st.st_ino)) {
        const KDesktopFile file(QFile::decodeName(nativePath));
        entry = {nativePath, qint64(st.st_mtim.tv_sec), qint64(st.st_mtim.tv_nsec),
                 qint64(st.st_ctim.tv_sec), qint64(st.st_ctim.tv_nsec),
                 qint64(st.st_size), quint64(st.st_ino), {}, {}, {}, {}};
        if (visibleApp(file, m_paths.desktops)) {
            entry.name = file.readName();
            entry.icon = file.readIcon();
            entry.exe = desktopExecutable(file);
            entry.wrapperDir = wrapperDirectory(entry.exe);
        }
        m_indexValid = false;
    }
}

bool MemoryCollector::ensureProcessIndex(std::stop_token stop)
{
    // Desktop files can be edited in place or become contenders for the
    // same executable without changing a directory's listing.
    for (auto it = m_files.cbegin(); it != m_files.cend(); ++it) {
        if (stop.stop_requested()) {
            return false;
        }
        refreshDesktopEntry(it.key(), it.value());
    }
    if (m_indexValid) {
        return true;
    }
    m_launchers.clear();
    m_wrapperDirs.clear();
    for (auto it = m_entries.cbegin(); it != m_entries.cend(); ++it) {
        if (stop.stop_requested()) {
            return false;
        }
        const auto &entry = it.value();
        if (!entry.exe.isEmpty()) {
            m_launchers[entry.exe].insert(it.key());
        }
        if (!entry.wrapperDir.isEmpty()) {
            m_wrapperDirs[entry.wrapperDir].insert(it.key());
        }
    }
    m_indexValid = true;
    return true;
}

MemorySnapshot MemoryCollector::read(const QString &prettyName, std::stop_token stop)
{
    if (stop.stop_requested()) {
        return {};
    }
    const auto &paths = m_paths;
    if (m_readBuffer.capacity() < 4096) {
        m_readBuffer.reserve(4096);
    }
    const auto meminfo = readFileInto(paths.path(u"proc/meminfo"_s), m_readBuffer)
        ? parseMeminfo(m_readBuffer) : MeminfoSummary{};
    MemorySnapshot result{meminfo.total, meminfo.available,
                          readSwaps(paths.path(u"proc/swaps"_s)), {}};
    if (desktopFilesChanged()) {
        refreshDesktopFiles();
    }

    const QDir userManager(paths.path(u"sys/fs/cgroup/user.slice/user-%1.slice/user@%1.service"_s.arg(paths.uid)));
    // systemd can have no app units or release its app slice when idle.
    // Keep its app inventory scoped to the slice for the life of the manager.
    const bool fallback = !userManager.exists();
    QSet<QString> unmatched;
    QSet<QString> excluded;
    ProcessGroups groups;
    QHash<QString, QString> scopes;
    cgroupApps(QDir(userManager.filePath(u"app.slice"_s)), m_files, groups, unmatched, excluded,
               scopes, paths.path(u"sys/fs/cgroup"_s));
    const bool needsProcessIndex = fallback || !unmatched.isEmpty();
    if (needsProcessIndex && !ensureProcessIndex(stop)) {
        return {};
    }
    for (auto it = groups.begin(); it != groups.end();) {
        if (!needsProcessIndex && !it->isEmpty()) {
            refreshDesktopEntry(it.key(), m_files.value(it.key()));
        }
        const auto entry = m_entries.constFind(it.key());
        if (it->isEmpty() || entry == m_entries.cend() || entry->name.isEmpty()) {
            excluded.unite(*it);
            it = groups.erase(it);
        } else {
            ++it;
        }
    }
    if (needsProcessIndex) {
        attributeProcesses(paths, m_launchers, m_wrapperDirs, unmatched, excluded, fallback, groups, stop);
    }
    QSet<QString> sampled;
    quint64 appNonFileTotal = 0;
    bool partial = false;
    for (auto group = groups.cbegin(); group != groups.cend(); ++group) {
        // Use the same metadata that was used for attribution.
        const auto entry = m_entries.constFind(group.key());
        if (group->isEmpty() || entry == m_entries.cend() || entry->name.isEmpty()) {
            continue;
        }
        AppMemory row{group.key(), entry->name, entry->icon, std::nullopt, false, {}, {}, {}};
        const bool uniqueLauncher = needsProcessIndex && QDir::isAbsolutePath(entry->exe)
            && m_launchers.value(entry->exe).size() == 1;
        const bool uniqueDirectory = uniqueLauncher && !entry->wrapperDir.isEmpty()
            && m_wrapperDirs.value(entry->wrapperDir).size() == 1;
        for (const auto &pid : *group) {
            if (stop.stop_requested()) {
                return {};
            }
            if (sampled.contains(pid) || excluded.contains(pid)) {
                continue;
            }
            sampled.insert(pid);
            row.pids.insert(pid);
            const QDir process(paths.path(u"proc/"_s + pid));
            const auto scope = scopes.value(pid);
            if (!scope.isEmpty()) {
                row.scopes.insert(pid, scope);
            } else if (uniqueLauncher) {
                const auto executable = processExe(process);
                if (executable == entry->exe || (uniqueDirectory && !executable.isEmpty()
                    && QFileInfo(executable).absolutePath() == entry->wrapperDir)) {
                    row.controlExecutables.insert(pid, executable);
                }
            }
            const auto pss = readFileInto(process.filePath(u"smaps_rollup"_s), m_readBuffer)
                ? parsePss(m_readBuffer) : PssReading{};
            if (pss.pss) {
                row.kib = row.kib.value_or(0) + *pss.pss;
                const auto fileKib = pss.pssFile.value_or(0);
                appNonFileTotal += *pss.pss - std::min(*pss.pss, fileKib);
            } else if (process.exists()) {
                const auto state = processStat(process).state;
                if (state != "Z" && state != "X" && state != "x" && process.exists()) {
                    row.partial = true;
                }
            }
        }
        if (row.kib || row.partial) {
            partial |= row.partial;
            result.apps.append(row);
        }
    }
    std::optional<quint64> system;
    if (result.total && result.available) {
        const auto used = *result.total - std::min(*result.total, *result.available);
        system = used - std::min(used, appNonFileTotal);
    }
    result.apps.append({{}, prettyName, {}, system, partial, {}, {}, {}});
    std::ranges::sort(result.apps, [](const auto &left, const auto &right) {
        const int order = QString::localeAwareCompare(left.name, right.name);
        return order == 0 ? left.id < right.id : order < 0;
    });
    return result;
}
}
