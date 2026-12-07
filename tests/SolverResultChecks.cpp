#include "SolverResultChecks.h"

#include "ui/MainWindow.h"
#include "ui/results/LiveSolve.h"
#include "ui/results/ResultsController.h"

#include <QAbstractItemModel>
#include <QAbstractItemView>
#include <QAction>
#include <QApplication>
#include <QDebug>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QLabel>
#include <QMenu>
#include <QPlainTextEdit>
#include <QSettings>
#include <QSlider>
#include <QStatusBar>
#include <QTemporaryDir>
#include <QThread>

#include <array>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <memory>
#include <thread>
#include <utility>

namespace {

constexpr auto NoReadableResults = "produced no readable results";

auto failure(const char* checkpoint, int line) -> int
{
    std::fprintf(stderr, "Solver result check failure at line %d: %s\n", line, checkpoint);
    std::fflush(stderr);
    return EXIT_FAILURE;
}

#define NECWB_CHECK_FAILURE(checkpoint) failure(checkpoint, __LINE__)

auto waitFor(QApplication& application, int milliseconds, const std::function<bool()>& done)
{
    QElapsedTimer elapsed;
    elapsed.start();
    while (!done() && elapsed.elapsed() < milliseconds) {
        application.processEvents(QEventLoop::AllEvents, 10);
        QThread::msleep(5);
    }
    return done();
}

// Sets the fake solver's mode for the processes started from here on.
void setFakeMode(const QByteArray& mode, const QString& startedPath = {})
{
    if (mode.isEmpty()) qunsetenv("NECWB_FAKE_SOLVER_MODE");
    else qputenv("NECWB_FAKE_SOLVER_MODE", mode);
    if (startedPath.isEmpty()) qunsetenv("NECWB_FAKE_SOLVER_STARTED");
    else qputenv("NECWB_FAKE_SOLVER_STARTED", startedPath.toLocal8Bit());
}

auto fakeSolver() -> necwb::ui::LiveSolve::Solver
{
    return {QStringLiteral("nec2"), QCoreApplication::applicationFilePath(), 60};
}

const std::string Deck = "GW 1 11 0 -0.5 0 0 0.5 0 0.001\nGE 0\nEX 0 1 6 0 1 0\n"
                         "FR 0 1 0 0 14 0\nEN\n";

// Destroying a LiveSolve or its ResultsController mid-solve stops the solver and calls
// nothing back. The controller is destroyed before its parent widget, as in MainWindow.
auto checkLiveShutdown(QApplication& application) -> int
{
    QTemporaryDir directory;
    const auto started = directory.filePath(QStringLiteral("started"));
    setFakeMode("hold", started);
    auto calledBack = false;
    auto* live = new necwb::ui::LiveSolve;
    live->setStatusCallback([&calledBack](const QString&) { calledBack = true; });
    live->setFinishedCallback([&calledBack](const auto&, double) { calledBack = true; });
    live->start(Deck, 14.0, fakeSolver());
    const auto liveHeld = waitFor(application, 5000, [&] { return QFile::exists(started); })
        && live->isRunning();
    delete live;
    application.processEvents();

    QFile::remove(started);
    auto parent = std::make_unique<QWidget>();
    auto controller = std::make_unique<necwb::ui::ResultsController>(parent.get());
    controller->setStatusCallback([&calledBack](const QString&) { calledBack = true; });
    necwb::ui::LiveSolve* owned = nullptr;
    // LiveSolve has no Q_OBJECT, so findChild cannot name it.
    for (auto* child : parent->findChildren<QObject*>())
        if (auto* solve = dynamic_cast<necwb::ui::LiveSolve*>(child)) owned = solve;
    controller->solveLive(Deck, 14.0, fakeSolver());
    const auto controllerHeld = waitFor(application, 5000, [&] { return QFile::exists(started); })
        && owned != nullptr && owned->isRunning();
    controller.reset();
    const auto stoppedWithController = owned != nullptr && !owned->isRunning();
    parent.reset();
    application.processEvents();
    setFakeMode({});
    if (!liveHeld || !controllerHeld || calledBack || !stoppedWithController) {
        qWarning() << "live shutdown" << liveHeld << controllerHeld << calledBack
                   << stoppedWithController;
        return NECWB_CHECK_FAILURE("live solve stopped without callbacks");
    }
    return 0;
}

// A live solve whose report has no readable results says so and shows no live point.
auto checkLiveEmpty(QApplication& application) -> int
{
    setFakeMode("empty");
    QWidget parent;
    necwb::ui::ResultsController controller(&parent);
    QString status;
    controller.setStatusCallback([&status](const QString& message) { status = message; });
    controller.solveLive(Deck, 14.0, fakeSolver());
    const auto reported = waitFor(application, 5000,
        [&] { return status.contains(QLatin1String(NoReadableResults)); });
    setFakeMode({});
    if (!reported || controller.hasLivePoints()) {
        qWarning() << "live empty" << status << controller.hasLivePoints();
        return NECWB_CHECK_FAILURE("live solve without readable results");
    }
    return 0;
}

auto rowText(const QAbstractItemModel& model, int row) -> QStringList
{
    QStringList cells;
    for (auto column = 0; column < model.columnCount(); ++column)
        cells << model.index(row, column).data().toString();
    return cells;
}

// In the main window: a full run without readable results fails its run record and keeps the
// shown run; so does a live solve; and closing the window during a live solve is safe.
auto checkMainWindow(QApplication& application) -> int
{
    QSettings settings;
    const auto saved = std::array{std::pair{QStringLiteral("files/recentModels"),
        settings.value(QStringLiteral("files/recentModels"))},
        std::pair{QStringLiteral("analysis/executables/nec2"),
            settings.value(QStringLiteral("analysis/executables/nec2"))},
        std::pair{QStringLiteral("analysis/backendId"),
            settings.value(QStringLiteral("analysis/backendId"))},
        std::pair{QStringLiteral("variables/live"), settings.value(QStringLiteral("variables/live"))}};
    const auto restore = [&] {
        setFakeMode({});
        for (const auto& [key, value] : saved) {
            if (value.isValid()) settings.setValue(key, value);
            else settings.remove(key);
        }
        settings.remove(QStringLiteral("mainWindow/v2"));
        settings.sync();
    };
    QTemporaryDir directory;
    const auto modelPath = directory.filePath(QStringLiteral("empty-results.nec"));
    const auto started = directory.filePath(QStringLiteral("started"));
    QFile modelFile(modelPath);
    if (!directory.isValid() || !modelFile.open(QIODevice::WriteOnly | QIODevice::Text))
        return NECWB_CHECK_FAILURE("empty results model written");
    modelFile.write("SY len=0.5\nGW 1 11 0 -len 0 0 len 0 0.001\nGE 0\n"
                    "EX 0 1 6 0 1 0\nFR 0 2 0 0 7 7\nXQ 0\nEN\n");
    modelFile.close();
    settings.setValue(QStringLiteral("files/recentModels"), QStringList{modelPath});
    settings.setValue(QStringLiteral("analysis/executables/nec2"),
        QCoreApplication::applicationFilePath());
    settings.setValue(QStringLiteral("analysis/backendId"), QStringLiteral("nec2"));
    settings.setValue(QStringLiteral("variables/live"), true);
    settings.sync();

    auto window = std::make_unique<necwb::ui::MainWindow>();
    window->resize(1400, 900);
    window->show();
    application.processEvents();
    for (auto* action : window->findChild<QMenu*>(QStringLiteral("recentModelsMenu"))->actions()) {
        if (action->data().toString() != modelPath) continue;
        action->trigger();
        break;
    }
    application.processEvents();
    auto* runMenu = window->findChild<QMenu*>(QStringLiteral("runMenu"));
    auto* run = runMenu != nullptr && !runMenu->actions().isEmpty() ? runMenu->actions().front() : nullptr;
    auto* runs = window->findChild<QAbstractItemView*>(QStringLiteral("analysisRunsTable"));
    auto* swr = window->findChild<QLabel*>(QStringLiteral("resultsSwr"));
    auto* slider = window->findChild<QSlider*>(QStringLiteral("variableSlider"));
    auto* deck = window->findChild<QPlainTextEdit*>(QStringLiteral("necSourceEditor"));
    if (run == nullptr || runs == nullptr || swr == nullptr || slider == nullptr || deck == nullptr) {
        restore();
        return NECWB_CHECK_FAILURE("empty results main window controls");
    }
    const auto statusOf = [runs] { return rowText(*runs->model(), 0); };
    const auto runTo = [&](const QString& status) {
        const auto before = runs->model()->rowCount();
        // The model is checked shortly after it opens or changes; Run waits for that.
        waitFor(application, 5000, [run] { return run->isEnabled(); });
        run->trigger();
        return waitFor(application, 10000, [&] {
            return runs->model()->rowCount() == before + 1 && statusOf().contains(status);
        });
    };
    const auto drag = [&](int value) {
        slider->setSliderDown(true);
        slider->setValue(value);
        slider->setSliderDown(false);
        application.processEvents();
    };

    // A full run with results, then one whose report has none.
    const auto firstRun = runTo(QStringLiteral("Completed"));
    const auto shown = swr->text();
    setFakeMode("empty");
    const auto emptyFailed = runTo(QStringLiteral("Failed (solver finished but produced no readable results)"));
    const auto emptySaid = window->statusBar()->currentMessage().contains(
        QLatin1String(NoReadableResults));
    const auto runKept = !shown.isEmpty() && swr->text() == shown;
    // A live solve whose report has none.
    window->statusBar()->clearMessage();
    drag(slider->maximum());
    const auto liveSaid = waitFor(application, 5000, [&] {
        return window->statusBar()->currentMessage().contains(QLatin1String(NoReadableResults));
    });
    const auto liveKept = swr->text() == shown;
    // Closing during a live solve.
    setFakeMode("hold", started);
    drag(slider->minimum());
    const auto held = waitFor(application, 5000, [&] { return QFile::exists(started); });
    deck->document()->setModified(false);
    window->close();
    window.reset();
    application.processEvents();
    restore();
    if (!firstRun || !emptyFailed || !emptySaid || !runKept || !liveSaid || !liveKept || !held) {
        qWarning() << "empty results" << firstRun << emptyFailed << emptySaid << runKept
                   << shown << liveSaid << liveKept << held;
        return NECWB_CHECK_FAILURE("main window without readable results, closed while live");
    }
    return 0;
}

}

auto fakeSolverAnswer(const QString& outputPath) -> std::optional<int>
{
    const auto mode = qgetenv("NECWB_FAKE_SOLVER_MODE");
    if (mode == "hold") {
        if (const auto started = qEnvironmentVariable("NECWB_FAKE_SOLVER_STARTED");
            !started.isEmpty()) {
            QFile marker(started);
            if (marker.open(QIODevice::WriteOnly)) marker.close();
        }
        for (;;) std::this_thread::sleep_for(std::chrono::seconds(1));
    }
    if (mode != "empty") return std::nullopt;
    QFile output(outputPath);
    if (!output.open(QIODevice::WriteOnly | QIODevice::Truncate)) return EXIT_FAILURE;
    const QByteArray report = " FREQUENCY : 1.4000E+01 MHz\n"
        " - - - STRUCTURE SPECIFICATION - - -\n"
        " TOTAL SEGMENTS USED: 11\n";
    return output.write(report) == report.size() ? EXIT_SUCCESS : EXIT_FAILURE;
}

auto checkLiveShutdownAndEmptyResults(QApplication& application) -> int
{
    if (const auto failed = checkLiveShutdown(application)) return failed;
    if (const auto failed = checkLiveEmpty(application)) return failed;
    return checkMainWindow(application);
}
