// necwb_plot_tests: the plot and window smoke tests, run one group at a time
// (necwb_plot_tests --group <name>; --list names the groups), and the stand-in solver the
// tests point Workbench at, when it is started as a solver with -i<deck> -o<output>.
#include "PlotSmokeSupport.h"

namespace {

struct SmokeGroup {
    const char* name;
    std::vector<SmokeStep> (*steps)();
};

const SmokeGroup Groups[] = {
    {"startup", &startupSteps},
    {"files", &filesSteps},
    {"geometry", &geometrySteps},
    {"editing", &editingSteps},
    {"setup", &setupSteps},
    {"results", &resultsSteps},
    {"feed", &feedSteps},
    {"measured", &measuredSteps},
    {"optimization", &optimizationSteps},
    {"validation", &validationSteps},
};

auto usage() -> int
{
    std::fprintf(stderr, "usage: necwb_plot_tests --group <name> | --list\ngroups:");
    for (const auto& group : Groups) std::fprintf(stderr, " %s", group.name);
    std::fprintf(stderr, "\n");
    return 2;
}

}

auto main(int argc, char* argv[]) -> int
{
    if (argc == 3 && QByteArray(argv[1]).startsWith("-i")
        && QByteArray(argv[2]).startsWith("-o")) {
        if (const auto answer = fakeSolverAnswer(QString::fromLocal8Bit(argv[2] + 2)))
            return *answer;
        QFile output(QString::fromLocal8Bit(argv[2] + 2));
        if (!output.open(QIODevice::WriteOnly | QIODevice::Truncate)) return EXIT_FAILURE;
        // With an inputs folder set, keep each deck there and answer at its FR frequency.
        if (const auto inputs = qEnvironmentVariable("NECWB_FAKE_SOLVER_INPUTS");
            !inputs.isEmpty()) {
            const auto inputPath = QString::fromLocal8Bit(argv[1] + 2);
            QFile::copy(inputPath, QStringLiteral("%1/input-%2.nec").arg(inputs)
                .arg(QCoreApplication::applicationPid()));
            QFile input(inputPath);
            auto frequency = QByteArray("0");
            if (input.open(QIODevice::ReadOnly | QIODevice::Text)) {
                for (const auto& line : input.readAll().split('\n')) {
                    const auto fields = line.simplified().split(' ');
                    if (fields.value(0) == "FR" && fields.size() > 5) frequency = fields[5];
                }
            }
            const auto answer = QByteArray(" FREQUENCY : ") + QByteArray::number(
                frequency.toDouble(), 'E', 4) + " MHz\n"
                " --------- ANTENNA INPUT PARAMETERS ---------\n"
                " 1 6 1.0E+00 0.0E+00 1.2536E-02 -2.9698E-03 7.5534E+01 1.7895E+01 0 0 6.2678E-03\n";
            return output.write(answer) == answer.size() ? EXIT_SUCCESS : EXIT_FAILURE;
        }
        const QByteArray solverOutput =
            " FREQUENCY : 7.0000E+00 MHz\n"
            " --------- ANTENNA INPUT PARAMETERS ---------\n"
            " 1 11 1.0E+00 0.0E+00 1.0E-02 0.0E+00 5.0E+01 0.0E+00 0 0 5.0E-03\n"
            " FREQUENCY : 1.4000E+01 MHz\n"
            " --------- ANTENNA INPUT PARAMETERS ---------\n"
            " 1 11 1.0E+00 0.0E+00 1.0E-02 0.0E+00 7.5E+01 1.5E+01 0 0 5.0E-03\n";
        return output.write(solverOutput) == solverOutput.size() ? EXIT_SUCCESS : EXIT_FAILURE;
    }
    if (argc == 2 && QByteArray(argv[1]) == "--list") {
        for (const auto& group : Groups) std::printf("%s\n", group.name);
        return EXIT_SUCCESS;
    }
    if (argc != 3 || QByteArray(argv[1]) != "--group") return usage();
    const auto groupName = QByteArray(argv[2]);
    const auto* group = std::ranges::find_if(Groups,
        [&groupName](const SmokeGroup& candidate) { return groupName == candidate.name; });
    if (group == std::end(Groups)) return usage();

    // Each group starts from nothing and writes only inside a temporary folder of its own,
    // removed when it ends: home, the XDG folders (Qt's test-mode data, the run store, caches,
    // Documents) and the temporary folder all point into it, and so do the settings. The
    // real home folder is never touched, and a sandbox without a writable home runs the tests.
    QTemporaryDir groupFolder;
    if (!groupFolder.isValid()) return NECWB_SMOKE_FAILURE("group folder");
    const QDir root(groupFolder.path());
    for (const auto& [variable, folder] : {std::pair{"HOME", "home"},
             std::pair{"XDG_CONFIG_HOME", "home/.config"},
             std::pair{"XDG_DATA_HOME", "home/.local/share"},
             std::pair{"XDG_STATE_HOME", "home/.local/state"},
             std::pair{"XDG_CACHE_HOME", "home/.cache"}, std::pair{"TMPDIR", "tmp"},
             std::pair{"TMP", "tmp"}, std::pair{"TEMP", "tmp"}}) {
        if (!root.mkpath(QString::fromLatin1(folder)))
            return NECWB_SMOKE_FAILURE("group folder");
        qputenv(variable, QFile::encodeName(root.filePath(QString::fromLatin1(folder))));
    }
    QStandardPaths::setTestModeEnabled(true);
    QApplication application(argc, argv);
    QApplication::setApplicationName(
        QStringLiteral("NEC Workbench Tests %1").arg(QString::fromLatin1(groupName)));
    QApplication::setOrganizationName(QStringLiteral("NEC Workbench"));
    const auto settingsFolder = root.filePath(QStringLiteral("settings"));
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, settingsFolder);
    QSettings::setPath(QSettings::IniFormat, QSettings::SystemScope, settingsFolder);
    // Windows and macOS find Documents and the application data through the system, not
    // HOME; there Qt's test mode keeps the data apart, and the folders that follow the
    // environment are checked.
#if defined(Q_OS_UNIX) && !defined(Q_OS_MACOS)
    const auto locations = {QStandardPaths::AppLocalDataLocation,
        QStandardPaths::DocumentsLocation, QStandardPaths::CacheLocation,
        QStandardPaths::TempLocation};
#else
    const auto locations = {QStandardPaths::TempLocation};
#endif
    for (const auto location : locations) {
        if (!QStandardPaths::writableLocation(location).startsWith(root.path()))
            return NECWB_SMOKE_FAILURE("standard paths inside the group folder");
    }
    // Where the application data stays outside it (Qt's test mode keeps a persistent folder
    // per application there), the run store's records would outlive the group: empty that
    // folder before and after, as each group expects to start with no runs.
    const auto dataFolder = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    const auto dataOutside = !dataFolder.startsWith(root.path());
    if (dataOutside) QDir(dataFolder).removeRecursively();
    const auto removeData = qScopeGuard([dataOutside, &dataFolder] {
        if (dataOutside) QDir(dataFolder).removeRecursively();
    });

    // Every step runs; a failed step reports its first failed check and the group goes on.
    QStringList failed;
    for (const auto& step : group->steps()) {
        std::fprintf(stderr, "[%s] %s\n", group->name, step.name);
        std::fflush(stderr);
        if (step.run(application) != 0) {
            failed << QString::fromUtf8(step.name);
            std::fprintf(stderr, "[%s] FAILED: %s\n", group->name, step.name);
            std::fflush(stderr);
        }
    }
    if (!failed.isEmpty()) {
        std::fprintf(stderr, "%s: %lld failed step(s): %s\n", group->name,
            static_cast<long long>(failed.size()), qPrintable(failed.join(QStringLiteral("; "))));
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
