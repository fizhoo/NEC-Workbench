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

    // Each group starts from nothing: its own settings, in a folder of its own, and its own
    // application data (the run store), emptied before and after.
    QStandardPaths::setTestModeEnabled(true);
    QApplication application(argc, argv);
    QApplication::setApplicationName(
        QStringLiteral("NEC Workbench Tests %1").arg(QString::fromLatin1(groupName)));
    QApplication::setOrganizationName(QStringLiteral("NEC Workbench"));
    QTemporaryDir settingsFolder;
    if (!settingsFolder.isValid()) return NECWB_SMOKE_FAILURE("settings folder");
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, settingsFolder.path());
    QSettings::setPath(QSettings::IniFormat, QSettings::SystemScope, settingsFolder.path());
    const auto dataFolder = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    QDir(dataFolder).removeRecursively();
    const auto removeData = qScopeGuard([&dataFolder] { QDir(dataFolder).removeRecursively(); });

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
