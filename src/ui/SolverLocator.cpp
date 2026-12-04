#include "ui/SolverLocator.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTimer>

#include <optional>

namespace necwb::ui {
namespace {

constexpr auto ProbeTimeoutMilliseconds = 3000;

#ifdef Q_OS_WIN
constexpr auto FileNameCase = Qt::CaseInsensitive;
#else
constexpr auto FileNameCase = Qt::CaseSensitive;
#endif

// What Workbench knows of each engine. A bundled one (packaging/engines) has its executable
// beside an <executable>-build.txt.
struct Engine {
    QString id;
    QString name;
    // Looked for beside Workbench and on the PATH; empty when the user always browses to it.
    QString executable;
    // Asked of an executable that is not a bundled build; empty when the engine has none.
    QStringList versionArguments;
    bool bundled{false};
};

auto engines() -> const std::vector<Engine>&
{
    static const std::vector<Engine> known{
        {QStringLiteral("nec2"), QStringLiteral("nec2c"), QStringLiteral("nec2c"), {QStringLiteral("-v")}, true},
        {QStringLiteral("opennec"), QStringLiteral("OpenNEC"), QStringLiteral("onec"),
            {QStringLiteral("--version")}, true},
        {QStringLiteral("nec2dxs"), QStringLiteral("4nec2 NEC2dXS"), {}, {}, false},
    };
    return known;
}

auto engine(const QString& backendId) -> const Engine*
{
    for (const auto& known : engines())
        if (known.id == backendId) return &known;
    return nullptr;
}

auto applicationFolder(const QString& directory) -> QString
{
    return directory.isEmpty() ? QCoreApplication::applicationDirPath() : directory;
}

auto find(const QString& backendId, const QStringList& folders) -> QString
{
    const auto* known = engine(backendId);
    if (known == nullptr || known->executable.isEmpty()) return {};
    const auto path = QStandardPaths::findExecutable(known->executable, folders);
    return path.isEmpty() ? QString{} : QDir::toNativeSeparators(path);
}

// An upstream release word of the build information: a beta, such as "b1".
auto isRelease(const QString& word) -> bool
{
    static const QRegularExpression release(QStringLiteral("^b[0-9]+$"));
    return release.match(word).hasMatch();
}

// "onec 2.5.0 (9bacb4c)" from the build information packaging/engines/build.sh writes
// beside the executable it built, with the upstream release (the beta) when the pin names one, read only for that executable as its own engine: the file is named
// as the engine's executable, the information names it, and its SHA-256 is the executable's.
// So another program beside it, or a different build put in its place, is never labelled with it.
auto builtVersion(const QString& backendId, const QString& path) -> std::optional<QString>
{
    const auto* known = engine(backendId);
    if (known == nullptr || !known->bundled) return std::nullopt;
    const QFileInfo executable(path);
    const auto name = known->executable;
    if (executable.fileName().compare(name, FileNameCase) != 0
        && executable.fileName().compare(name + QStringLiteral(".exe"), FileNameCase) != 0)
        return std::nullopt;
    QFile file(executable.dir().filePath(name + QStringLiteral("-build.txt")));
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) return std::nullopt;
    QHash<QString, QString> values;
    for (const auto& line : QString::fromUtf8(file.readAll()).split(QLatin1Char('\n'))) {
        const auto equals = line.indexOf(QLatin1Char('='));
        if (equals > 0) values.insert(line.left(equals), line.mid(equals + 1).trimmed());
    }
    if (values.value(QStringLiteral("name")) != name || values.value(QStringLiteral("version")).isEmpty())
        return std::nullopt;
    QFile program(path);
    QCryptographicHash hash(QCryptographicHash::Sha256);
    if (!program.open(QIODevice::ReadOnly) || !hash.addData(&program)
        || QString::fromLatin1(hash.result().toHex()) != values.value(QStringLiteral("sha256")).toLower())
        return std::nullopt;
    auto version = values.value(QStringLiteral("version"));
    if (const auto release = values.value(QStringLiteral("release")); isRelease(release))
        version += QLatin1Char(' ') + release;
    return QStringLiteral("%1 %2 (%3)").arg(name, version, values.value(QStringLiteral("commit")).left(7));
}

// "2.5.0" from "onec 2.5.0" or "nec2c 1.3.3 (55be1e0)", "2.5.0 b1" from a beta's "onec 2.5.0 b1
// (9bacb4c)": the word after the executable's name, when it starts with a digit, and the
// release word after it, if there is one.
auto versionNumber(const QString& backendId, const QString& version) -> QString
{
    const auto* known = engine(backendId);
    const auto words = version.split(QLatin1Char(' '), Qt::SkipEmptyParts);
    if (known == nullptr || words.size() < 2 || words[0].compare(known->executable, Qt::CaseInsensitive) != 0
        || !words[1].front().isDigit())
        return {};
    if (words.size() > 2 && isRelease(words[2])) return words[1] + QLatin1Char(' ') + words[2];
    return words[1];
}

// What a version is kept by: the engine, the executable's path, size and modification time.
auto versionKey(const QString& backendId, const QFileInfo& file) -> QString
{
    return QStringLiteral("%1|%2|%3|%4").arg(backendId, file.absoluteFilePath()).arg(file.size())
        .arg(file.lastModified().toMSecsSinceEpoch());
}

// On Windows only a file with the executable signature, since Windows answers starting
// anything else with a dialog that blocks until someone closes it.
auto looksRunnable(const QString& path) -> bool
{
#ifdef Q_OS_WIN
    QFile file(path);
    return file.open(QIODevice::ReadOnly) && file.read(2) == "MZ";
#else
    Q_UNUSED(path);
    return true;
#endif
}

}

auto solverIds() -> QStringList
{
    QStringList ids;
    for (const auto& known : engines()) ids << known.id;
    return ids;
}

auto bundledSolverIds() -> QStringList
{
    QStringList ids;
    for (const auto& known : engines())
        if (known.bundled) ids << known.id;
    return ids;
}

auto solverName(const QString& backendId) -> QString
{
    const auto* known = engine(backendId);
    return known == nullptr ? backendId : known->name;
}

auto LocatedSolver::missing() const -> bool
{
    return origin == Origin::NotFound || !QFileInfo(path).isFile();
}

auto locateSolver(const QString& backendId, const QString& chosenPath,
    const QString& applicationDirectory) -> LocatedSolver
{
    if (!chosenPath.isEmpty()) return {chosenPath, LocatedSolver::Origin::Chosen};
    if (const auto bundled = bundledSolver(backendId, applicationDirectory); !bundled.isEmpty())
        return {bundled, LocatedSolver::Origin::Bundled};
    if (const auto onPath = find(backendId, {}); !onPath.isEmpty())
        return {onPath, LocatedSolver::Origin::Path};
    return {};
}

auto locateSolver(const QString& backendId, const QHash<QString, QString>& chosenPaths) -> LocatedSolver
{
    return locateSolver(backendId, chosenPaths.value(backendId));
}

auto bundledSolver(const QString& backendId, const QString& applicationDirectory) -> QString
{
    const QDir folder(applicationFolder(applicationDirectory));
    return find(backendId, {folder.filePath(QStringLiteral("solvers")), folder.path()});
}

auto pathInsideFolder(const QString& path, const QString& folder) -> QString
{
    if (path.isEmpty() || folder.isEmpty()) return {};
    const QFileInfo file(path), directory(folder);
    const auto resolved = file.exists() && directory.exists();
    const auto filePath = resolved ? file.canonicalFilePath() : QDir::cleanPath(file.absoluteFilePath());
    auto folderPath = resolved ? directory.canonicalFilePath() : QDir::cleanPath(directory.absoluteFilePath());
    if (!folderPath.endsWith(QLatin1Char('/'))) folderPath += QLatin1Char('/');
    if (filePath.size() <= folderPath.size() || !filePath.startsWith(folderPath, FileNameCase)) return {};
    return filePath.mid(folderPath.size());
}

auto isInsideApplication(const QString& path, const QString& applicationDirectory) -> bool
{
    return !pathInsideFolder(path, applicationFolder(applicationDirectory)).isEmpty()
        || !pathInsideFolder(path, qEnvironmentVariable("APPDIR")).isEmpty();
}

auto solverLabel(const QString& backendId, const LocatedSolver& located) -> QString
{
    const auto name = backendId == QStringLiteral("nec2") ? QStringLiteral("NEC-2 / nec2c") : solverName(backendId);
    if (located.missing()) return name;
    auto& versions = SolverVersions::instance();
    const auto number = versionNumber(backendId, versions.version(backendId, located.path));
    if (number.isEmpty()) return name;
    if (located.origin == LocatedSolver::Origin::Bundled && versions.isBundledBuild(backendId, located.path))
        return QCoreApplication::translate("SolverLocator", "%1 %2 (bundled)").arg(solverName(backendId), number);
    return QStringLiteral("%1 %2").arg(solverName(backendId), number);
}

auto solverLabels(const QHash<QString, QString>& chosenPaths) -> QHash<QString, QString>
{
    QHash<QString, QString> labels;
    for (const auto& backendId : solverIds())
        labels.insert(backendId, solverLabel(backendId, locateSolver(backendId, chosenPaths)));
    return labels;
}

auto solverDescription(const QString& backendId, const LocatedSolver& located) -> QString
{
    const auto tr = [](const char* text) { return QCoreApplication::translate("SolverLocator", text); };
    if (located.origin == LocatedSolver::Origin::NotFound)
        return tr("%1 · not found").arg(solverName(backendId));
    if (located.missing())
        return tr("%1: the chosen executable %2 no longer exists. Choose Configure… to pick it "
                  "again, or clear the path to use the one found automatically.")
            .arg(solverName(backendId), QDir::toNativeSeparators(located.path));
    auto& versions = SolverVersions::instance();
    auto version = versions.version(backendId, located.path);
    if (version.isEmpty()) version = tr("checking version");
    // Found beside Workbench but not the build its build information describes: the user's own.
    const auto origin = located.origin == LocatedSolver::Origin::Bundled
        ? (versions.isBundledBuild(backendId, located.path) ? tr("bundled") : tr("beside Workbench"))
        : located.origin == LocatedSolver::Origin::Path ? tr("found on PATH") : tr("chosen");
    return QStringLiteral("%1 · %2 · %3").arg(version, origin, QDir::toNativeSeparators(located.path));
}

auto bundledBuilds(const QString& applicationDirectory) -> QStringList
{
    QStringList builds;
    for (const auto& backendId : bundledSolverIds()) {
        const auto path = bundledSolver(backendId, applicationDirectory);
        if (const auto built = path.isEmpty() ? std::nullopt : builtVersion(backendId, path)) builds << *built;
    }
    return builds;
}

auto bundledSolverSummary() -> QString
{
    const auto builds = bundledBuilds();
    if (builds.isEmpty())
        return QCoreApplication::translate("SolverLocator", "No bundled engines with this build.");
    return QCoreApplication::translate("SolverLocator",
        "Bundled engines: %1, separate programs under their own licenses "
        "(see THIRD_PARTY_LICENSES.txt).").arg(builds.join(QStringLiteral(", ")));
}

auto SolverVersions::instance() -> SolverVersions&
{
    static SolverVersions versions;
    return versions;
}

auto SolverVersions::isBundledBuild(const QString& backendId, const QString& path) -> bool
{
    const QFileInfo file(path);
    if (!file.isFile()) return false;
    const auto key = versionKey(backendId, file);
    if (!versions_.contains(key)) static_cast<void>(version(backendId, path));
    return built_.contains(key);
}

auto SolverVersions::version(const QString& backendId, const QString& path) -> QString
{
    const QFileInfo file(path);
    if (!file.isFile()) return {};
    const auto key = versionKey(backendId, file);
    if (const auto known = versions_.find(key); known != versions_.end()) return *known;
    if (const auto built = builtVersion(backendId, path)) {
        built_.insert(key);
        return versions_[key] = *built;
    }
    // Only an executable named as the engine is asked, so choosing some other program never
    // runs it with an option it may not know.
    const auto* known = engine(backendId);
    if (known == nullptr || known->versionArguments.isEmpty()
        || !file.baseName().startsWith(known->executable, Qt::CaseInsensitive) || !looksRunnable(path))
        return versions_[key] = QCoreApplication::translate("SolverLocator", "version unknown");
    // Asked once in the background; an executable that does not answer in time is unknown.
    versions_.insert(key, {});
    auto* process = new QProcess(this);
    auto* timer = new QTimer(process);
    timer->setSingleShot(true);
    const auto finish = [this, process, key](QString answer) {
        if (!versions_.value(key).isEmpty()) return;
        versions_[key] = answer.isEmpty()
            ? QCoreApplication::translate("SolverLocator", "version unknown") : answer;
        process->disconnect();
        process->kill();
        process->deleteLater();
        emit versionFound();
    };
    connect(timer, &QTimer::timeout, this, [finish] { finish({}); });
    connect(process, &QProcess::finished, this, [process, finish] {
        finish(QString::fromLocal8Bit(process->readAllStandardOutput()).section(QLatin1Char('\n'), 0, 0)
                   .trimmed());
    });
    connect(process, &QProcess::errorOccurred, this, [finish](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) finish({});
    });
    process->setStandardInputFile(QProcess::nullDevice());
    process->start(path, known->versionArguments);
    timer->start(ProbeTimeoutMilliseconds);
    return {};
}

}
