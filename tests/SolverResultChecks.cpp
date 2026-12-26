#include "SolverResultChecks.h"

#include "ui/MainWindow.h"
#include "ui/BottomPanel.h"
#include "ui/WorkbenchStatusBar.h"
#include "ui/analysis/AnalysisRunCoordinator.h"
#include "ui/analysis/AnalysisRunStore.h"
#include "ui/results/LiveSolve.h"
#include "ui/results/ResultsController.h"
#include "ui/analysis/MeasuredData.h"

#include <QAbstractItemModel>
#include <QAbstractItemView>
#include <QAction>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QListWidget>
#include <QScopeGuard>
#include <QScrollArea>
#include <QScrollBar>
#include <QTest>
#include <QToolButton>
#include <QTreeWidget>
#include <QApplication>
#include <QDebug>
#include <QDialog>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QLabel>
#include <QMenu>
#include <QPlainTextEdit>
#include <QSettings>
#include <QSlider>
#include <QStatusBar>
#include <QTemporaryDir>
#include <QThread>
#include <QTimer>
#include <QVariant>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <memory>
#include <thread>
#include <utility>
#include <vector>

auto waitFor(QApplication& application, int milliseconds, const std::function<bool()>& done)
    -> bool
{
    QElapsedTimer elapsed;
    elapsed.start();
    while (!done() && elapsed.elapsed() < milliseconds) {
        application.processEvents(QEventLoop::AllEvents, 10);
        QThread::msleep(5);
    }
    return done();
}

void setFakeSolverMode(const QByteArray& mode, const QString& startedPath)
{
    if (mode.isEmpty()) qunsetenv("NECWB_FAKE_SOLVER_MODE");
    else qputenv("NECWB_FAKE_SOLVER_MODE", mode);
    if (startedPath.isEmpty()) qunsetenv("NECWB_FAKE_SOLVER_STARTED");
    else qputenv("NECWB_FAKE_SOLVER_STARTED", startedPath.toLocal8Bit());
}

auto rowText(const QAbstractItemModel& model, int row) -> QStringList
{
    QStringList cells;
    for (auto column = 0; column < model.columnCount(); ++column)
        cells << model.index(row, column).data().toString();
    return cells;
}

namespace {

constexpr auto NoReadableResults = "produced no readable results";

auto failure(const char* checkpoint, int line) -> int
{
    std::fprintf(stderr, "Solver result check failure at line %d: %s\n", line, checkpoint);
    std::fflush(stderr);
    return EXIT_FAILURE;
}

#define NECWB_CHECK_FAILURE(checkpoint) failure(checkpoint, __LINE__)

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
    setFakeSolverMode("hold", started);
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
    setFakeSolverMode({});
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
    setFakeSolverMode("empty");
    QWidget parent;
    necwb::ui::ResultsController controller(&parent);
    QString status;
    controller.setStatusCallback([&status](const QString& message) { status = message; });
    controller.solveLive(Deck, 14.0, fakeSolver());
    const auto reported = waitFor(application, 5000,
        [&] { return status.contains(QLatin1String(NoReadableResults)); });
    setFakeSolverMode({});
    if (!reported || controller.hasLivePoints()) {
        qWarning() << "live empty" << status << controller.hasLivePoints();
        return NECWB_CHECK_FAILURE("live solve without readable results");
    }
    return 0;
}

// A main window on a model file of its own, solving with this binary as the fake solver. The
// settings it changes are put back when it goes.
class FakeSolverWindow {
public:
    // beforeOpen, if set, runs with the model's path before the window opens it.
    FakeSolverWindow(QApplication& application, const QByteArray& model, bool live,
        const std::function<void(const QString&)>& beforeOpen = {})
        : application_(application)
    {
        for (const auto* key : {"files/recentModels", "analysis/executables/nec2",
                 "analysis/backendId", "variables/live"}) {
            saved_.emplace_back(QString::fromLatin1(key),
                settings_.value(QString::fromLatin1(key)));
        }
        const auto modelPath = directory.filePath(QStringLiteral("model.nec"));
        QFile modelFile(modelPath);
        if (!directory.isValid() || !modelFile.open(QIODevice::WriteOnly | QIODevice::Text)
            || modelFile.write(model) != model.size()) {
            return;
        }
        modelFile.close();
        settings_.setValue(QStringLiteral("files/recentModels"), QStringList{modelPath});
        settings_.setValue(QStringLiteral("analysis/executables/nec2"),
            QCoreApplication::applicationFilePath());
        settings_.setValue(QStringLiteral("analysis/backendId"), QStringLiteral("nec2"));
        settings_.setValue(QStringLiteral("variables/live"), live);
        settings_.sync();
        if (beforeOpen) beforeOpen(modelPath);

        window = std::make_unique<necwb::ui::MainWindow>();
        window->resize(1400, 900);
        window->show();
        application.processEvents();
        for (auto* action :
            window->findChild<QMenu*>(QStringLiteral("recentModelsMenu"))->actions()) {
            if (action->data().toString() != modelPath) continue;
            action->trigger();
            opened = true;
            break;
        }
        application.processEvents();
    }

    FakeSolverWindow(const FakeSolverWindow&) = delete;
    auto operator=(const FakeSolverWindow&) -> FakeSolverWindow& = delete;

    ~FakeSolverWindow()
    {
        close();
        setFakeSolverMode({});
        for (const auto& [key, value] : saved_) {
            if (value.isValid()) settings_.setValue(key, value);
            else settings_.remove(key);
        }
        settings_.remove(QStringLiteral("mainWindow/v2"));
        settings_.sync();
    }

    // Closes the window without asking to save.
    void close()
    {
        if (!window) return;
        if (auto* deck = window->findChild<QPlainTextEdit*>(QStringLiteral("necSourceEditor")))
            deck->document()->setModified(false);
        window->close();
        window.reset();
        application_.processEvents();
    }

    QTemporaryDir directory;
    std::unique_ptr<necwb::ui::MainWindow> window;
    bool opened{};

private:
    QApplication& application_;
    QSettings settings_;
    std::vector<std::pair<QString, QVariant>> saved_;
};

// In the main window: a full run without readable results fails its run record and keeps the
// shown run; so does a live solve; and closing the window during a live solve is safe.
auto checkMainWindow(QApplication& application) -> int
{
    FakeSolverWindow fixture(application,
        "SY len=0.5\nGW 1 11 0 -len 0 0 len 0 0.001\nGE 0\n"
        "EX 0 1 6 0 1 0\nFR 0 2 0 0 7 7\nXQ 0\nEN\n", true);
    if (!fixture.opened) return NECWB_CHECK_FAILURE("empty results model opened");
    auto& window = fixture.window;
    const auto started = fixture.directory.filePath(QStringLiteral("started"));
    auto* runMenu = window->findChild<QMenu*>(QStringLiteral("runMenu"));
    auto* run = runMenu != nullptr && !runMenu->actions().isEmpty() ? runMenu->actions().front() : nullptr;
    auto* runs = window->findChild<QAbstractItemView*>(QStringLiteral("analysisRunsTable"));
    auto* swr = window->findChild<QLabel*>(QStringLiteral("resultsSwr"));
    auto* slider = window->findChild<QSlider*>(QStringLiteral("variableSlider"));
    auto* deck = window->findChild<QPlainTextEdit*>(QStringLiteral("necSourceEditor"));
    if (run == nullptr || runs == nullptr || swr == nullptr || slider == nullptr || deck == nullptr)
        return NECWB_CHECK_FAILURE("empty results main window controls");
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
    setFakeSolverMode("empty");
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
    setFakeSolverMode("hold", started);
    drag(slider->minimum());
    const auto held = waitFor(application, 5000, [&] { return QFile::exists(started); });
    fixture.close();
    if (!firstRun || !emptyFailed || !emptySaid || !runKept || !liveSaid || !liveKept || !held) {
        qWarning() << "empty results" << firstRun << emptyFailed << emptySaid << runKept
                   << shown << liveSaid << liveKept << held;
        return NECWB_CHECK_FAILURE("main window without readable results, closed while live");
    }
    return 0;
}

// Run and the AGT through the main window, as the shared solve step carries them: the run
// record and its files, the Runs row and the status for each way a solve can end.
auto checkRunLifecycle(QApplication& application) -> int
{
    FakeSolverWindow fixture(application,
        "GW 1 11 0 -0.5 0 0 0.5 0 0.001\nGE 0\nEX 0 1 6 0 1 0\nFR 0 1 0 0 14 0\nXQ 0\nEN\n",
        false);
    if (!fixture.opened) return NECWB_CHECK_FAILURE("run lifecycle model opened");
    auto& window = fixture.window;
    auto* runMenu = window->findChild<QMenu*>(QStringLiteral("runMenu"));
    auto* run = runMenu != nullptr && !runMenu->actions().isEmpty() ? runMenu->actions().front() : nullptr;
    auto* stop = window->findChild<QAction*>(QStringLiteral("stopAnalysisAction"));
    QAction* averageGain = nullptr;
    for (auto* action : window->findChildren<QAction*>())
        if (action->text() == QStringLiteral("Run &Average Gain Test…")) averageGain = action;
    auto* runs = window->findChild<QAbstractItemView*>(QStringLiteral("analysisRunsTable"));
    auto* averageGainState = window->findChild<QLabel*>(QStringLiteral("modelTreeAverageGainState"));
    if (run == nullptr || stop == nullptr || averageGain == nullptr || runs == nullptr
        || averageGainState == nullptr)
        return NECWB_CHECK_FAILURE("run lifecycle main window controls");

    // Each solve adds one Runs row and one record; the newest is first in both. Loading the
    // records marks a running one interrupted, so they are read only once a solve has ended.
    const auto latestRecord = [] {
        const auto records = necwb::ui::AnalysisRunStore{}.load();
        return records.empty() ? necwb::ui::AnalysisRunRecord{} : records.front();
    };
    const auto statusOf = [runs] { return rowText(*runs->model(), 0); };
    const auto solve = [&](QAction* action, const QString& status) {
        const auto before = runs->model()->rowCount();
        waitFor(application, 5000, [action] { return action->isEnabled(); });
        if (action == averageGain) {
            // The AGT asks for its frequency and environment first; take the defaults.
            QTimer::singleShot(0, [] {
                if (auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget()))
                    dialog->accept();
            });
        }
        action->trigger();
        const auto ended = waitFor(application, 10000, [&] {
            return runs->model()->rowCount() == before + 1 && statusOf().contains(status);
        }) && latestRecord().status == status;
        if (!ended) qWarning() << "run lifecycle" << status << statusOf() << latestRecord().status;
        return ended;
    };
    const auto folderHas = [](const necwb::ui::AnalysisRunRecord& record, const QStringList& files) {
        return std::ranges::all_of(files, [&record](const QString& name) {
            return QFileInfo::exists(QDir(record.directory).filePath(name));
        });
    };
    const auto logSays = [](const necwb::ui::AnalysisRunRecord& record, const QString& text) {
        QFile log(QDir(record.directory).filePath(QStringLiteral("run.log")));
        return log.open(QIODevice::ReadOnly) && QString::fromUtf8(log.readAll()).contains(text);
    };
    const QStringList deckFiles{QStringLiteral("model.nec"), QStringLiteral("model.source.nec"),
        QStringLiteral("run.log")};

    // A run with results.
    const auto completed = solve(run, QStringLiteral("Completed"));
    const auto analysis = latestRecord();
    const auto completedRecorded = completed && analysis.runType == QStringLiteral("analysis")
        && analysis.hasImpedance && analysis.frequencyCount == 2 && analysis.outputBytes > 0
        && !analysis.modelFingerprint.isEmpty()
        && folderHas(analysis, deckFiles + QStringList{QStringLiteral("model.out")})
        && logSays(analysis, QStringLiteral("Run status: Completed"));

    // A solver that exits with an error: its output reaches the log, and nothing is parsed.
    setFakeSolverMode("fail");
    const auto failed = solve(run, QStringLiteral("Failed (exit 3)"));
    const auto exited = latestRecord();
    const auto failureRecorded = failed && exited.outputBytes == 0 && !exited.hasImpedance
        && folderHas(exited, deckFiles)
        && logSays(exited, QStringLiteral("fake solver: no convergence"));

    // A run stopped while the solver works.
    const auto started = fixture.directory.filePath(QStringLiteral("started"));
    setFakeSolverMode("hold", started);
    const auto before = runs->model()->rowCount();
    waitFor(application, 5000, [run] { return run->isEnabled(); });
    run->trigger();
    const auto running = waitFor(application, 5000, [&] {
        return QFile::exists(started) && stop->isEnabled()
            && statusOf().contains(QStringLiteral("Running"));
    });
    stop->trigger();
    const auto canceled = running && waitFor(application, 10000, [&] {
        return runs->model()->rowCount() == before + 1
            && statusOf().contains(QStringLiteral("Canceled"));
    }) && latestRecord().status == QStringLiteral("Canceled");
    const auto canceledLogged = canceled
        && logSays(latestRecord(), QStringLiteral("Cancellation requested"));

    // An AGT whose report holds the average gain.
    setFakeSolverMode("agt");
    const auto agtCompleted = solve(averageGain, QStringLiteral("Completed"));
    const auto agt = latestRecord();
    const auto agtRecorded = agtCompleted && agt.runType == QStringLiteral("average-gain-test")
        && agt.summary.startsWith(QStringLiteral("AGT 0.997"))
        && agt.modelFingerprint.isEmpty() && agt.frequencyCount == 1
        && folderHas(agt, deckFiles + QStringList{QStringLiteral("model.out"),
            QStringLiteral("agt.json")})
        && averageGainState->text().startsWith(QStringLiteral("0.997 @ 14"));

    // An AGT whose report has neither an average gain nor a pattern to integrate.
    setFakeSolverMode({});
    const auto agtMissing = solve(averageGain, QStringLiteral("Failed (AGT result missing)"));
    const auto agtMissingShown = agtMissing && averageGainState->toolTip().contains(
        QStringLiteral("No average power gain was reported"));

    if (!completedRecorded || !failureRecorded || !canceledLogged || !agtRecorded
        || !agtMissingShown) {
        qWarning() << "run lifecycle" << completedRecorded << failureRecorded << running
                   << canceled << canceledLogged << agtRecorded << agtMissingShown
                   << averageGainState->text() << averageGainState->toolTip();
        return NECWB_CHECK_FAILURE("Run and AGT end states, records and Runs rows");
    }
    return 0;
}


// A run whose solver command cannot be built: the run and the AGT are refused with their own
// titles and leave no record, no run folder and no Runs row behind.
auto checkRunPreparationFailure() -> int
{
    QTemporaryDir root;
    necwb::ui::AnalysisRunStore store(root.path());
    QWidget host;
    necwb::ui::BottomPanel panel(&host);
    necwb::ui::WorkbenchStatusBar statusBar(&host);
    necwb::ui::AnalysisRunCoordinator runs(store, panel, statusBar);
    runs.setEngineSource([] {
        return necwb::ui::RunEngine{QStringLiteral("no-such-backend"),
            QCoreApplication::applicationFilePath(), {}, 60};
    });
    QStringList titles;
    QObject::connect(&runs, &necwb::ui::AnalysisRunCoordinator::preparationFailed,
        [&titles](const QString& title, const QString&) { titles << title; });
    auto started = false;
    QObject::connect(&runs, &necwb::ui::AnalysisRunCoordinator::runningChanged,
        [&started] { started = true; });
    const necwb::ui::RunDeck deck{QStringLiteral("dipole.nec"), Deck, Deck};
    const auto analysisStarted = runs.startAnalysis(deck, {});
    const auto averageGainStarted = runs.startAverageGainTest(
        deck, 14.0, necwb::analysis::AverageGainEnvironment::FreeSpace);
    const auto leftovers = QDir(root.path()).entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    const auto* table = panel.findChild<QAbstractItemView*>(QStringLiteral("analysisRunsTable"));
    if (!root.isValid() || analysisStarted || averageGainStarted || started || runs.isRunning()
        || titles != QStringList{QStringLiteral("Run Failed"), QStringLiteral("AGT Failed")}
        || !store.load().empty() || !leftovers.isEmpty() || !runs.runFolder().isEmpty()
        || table == nullptr || table->model()->rowCount() != 0) {
        qWarning() << "run preparation failure" << analysisStarted << averageGainStarted
                   << started << titles << leftovers << runs.runFolder();
        return NECWB_CHECK_FAILURE("a run that cannot start leaves no record");
    }
    return 0;
}

// The feed chain through the main window at 1360x900: the Smith and SWR views with a chain
// and a measured file never scroll sideways and keep the chart inside; the first feed line on
// a deck without comments keeps the run current, a length typed and saved at once is the one
// written, and removing the chain gives back the deck as it was.
auto checkFeedChainMainWindow(QApplication& application) -> int
{
    const QByteArray bare = "GW 1 11 0 -5 0 0 5 0 0.001\nGE 0\nEX 0 1 6 0 1 0\n"
                            "FR 0 1 0 0 14 0\nXQ 0\nEN\n";
    QTemporaryDir measuredFolder;
    const auto measuredPath = measuredFolder.filePath(QStringLiteral("radio.s1p"));
    {
        QFile file(measuredPath);
        if (file.open(QIODevice::WriteOnly | QIODevice::Text))
            file.write("# MHz S RI R 50\n13.9 0.1 0\n14.0 0 0\n14.1 0.1 0\n");
    }
    QString modelPath;
    FakeSolverWindow fixture(application, bare, false, [&](const QString& path) {
        modelPath = path;
        necwb::ui::measuredFiles::remember(path, measuredPath);
    });
    const auto forget = qScopeGuard([&] { necwb::ui::measuredFiles::forget(modelPath); });
    if (!fixture.opened) return NECWB_CHECK_FAILURE("feed chain model opened");
    auto& window = fixture.window;
    window->resize(1360, 900);
    application.processEvents();
    auto* runMenu = window->findChild<QMenu*>(QStringLiteral("runMenu"));
    auto* run = runMenu != nullptr && !runMenu->actions().isEmpty() ? runMenu->actions().front() : nullptr;
    auto* runs = window->findChild<QAbstractItemView*>(QStringLiteral("analysisRunsTable"));
    auto* deck = window->findChild<QPlainTextEdit*>(QStringLiteral("necSourceEditor"));
    auto* tree = window->findChild<QTreeWidget*>(QStringLiteral("modelTree"));
    auto* stale = window->findChild<QLabel*>(QStringLiteral("resultsStale"));
    QAction* save = nullptr;
    for (auto* action : window->findChildren<QAction*>()) {
        if (action->text() == QStringLiteral("&Save")) save = action;
    }
    if (run == nullptr || runs == nullptr || deck == nullptr || tree == nullptr || stale == nullptr
        || save == nullptr)
        return NECWB_CHECK_FAILURE("feed chain main window controls");
    waitFor(application, 5000, [run] { return run->isEnabled(); });
    run->trigger();
    const auto ran = waitFor(application, 10000, [&] {
        return runs->model()->rowCount() == 1
            && rowText(*runs->model(), 0).join(u' ').contains(QStringLiteral("Completed"));
    });

    // The first feed line adds the comment block, and the run stays current.
    auto* feedRow = tree->findItems(QStringLiteral("Feed"), Qt::MatchExactly | Qt::MatchRecursive).value(0);
    if (feedRow == nullptr) return NECWB_CHECK_FAILURE("feed row");
    tree->setCurrentItem(feedRow);
    application.processEvents();
    auto* line = window->findChild<QComboBox*>(QStringLiteral("feedLine"));
    auto* network = window->findChild<QListWidget*>(QStringLiteral("matchList"));
    auto* length = window->findChild<QDoubleSpinBox*>(QStringLiteral("feedLineLength"));
    if (line == nullptr || network == nullptr || length == nullptr)
        return NECWB_CHECK_FAILURE("feed page fields");
    const auto choose = [&application](QComboBox* box, const QString& text) {
        box->setCurrentIndex(box->findText(text));
        Q_EMIT box->activated(box->currentIndex());
        application.processEvents();
    };
    choose(line, QStringLiteral("RG-213"));
    QTest::qWait(300);
    const auto blockAdded = deck->toPlainText().startsWith(QStringLiteral("CM NECWB feed line RG-213"))
        && deck->toPlainText().contains(QStringLiteral("\nCE\nGW"));
    const auto keptCurrent = ran && stale->isHidden();

    // Both views with a chain and a measured file fit 1360x900 without scrolling sideways.
    const auto fitsAt = [&](const char* chartName) {
        auto* fullView = window->findChild<QWidget*>(QStringLiteral("resultFullView"));
        auto* chart = fullView != nullptr ? fullView->findChild<QWidget*>(QLatin1String(chartName)) : nullptr;
        if (chart == nullptr || !chart->isVisible()) return false;
        for (auto* scroll : fullView->findChildren<QScrollArea*>()) {
            if (scroll->isVisible() && scroll->horizontalScrollBar()->maximum() > 0) return false;
        }
        const QRect inView(chart->mapTo(fullView, QPoint{}), chart->size());
        return fullView->rect().contains(inView);
    };
    auto* views = window->findChild<QListWidget*>(QStringLiteral("resultsMoreViews"));
    auto* smithItem = views != nullptr ? views->findItems(QStringLiteral("Smith chart"), Qt::MatchExactly).value(0) : nullptr;
    if (smithItem == nullptr) return NECWB_CHECK_FAILURE("Smith chart view entry");
    Q_EMIT views->itemClicked(smithItem);
    application.processEvents();
    auto* plane = window->findChild<QComboBox*>(QStringLiteral("smithPlane"));
    auto* measuredAtRadio = window->findChild<QAction*>(QStringLiteral("smithMeasuredAtRadio"));
    const auto smithReady = plane != nullptr && plane->isVisible() && measuredAtRadio != nullptr
        && measuredAtRadio->isEnabled();
    if (plane != nullptr) {
        plane->setCurrentIndex(1);
        Q_EMIT plane->activated(1);
    }
    application.processEvents();
    const auto smithFits = fitsAt("smithChart");

    // A match part dragged on the chart: the deck takes its new value when the drag ends, and
    // the Smith chart stays in the center.
    tree->setCurrentItem(feedRow);
    application.processEvents();
    if (auto* addShuntC = window->findChild<QAction*>(QStringLiteral("matchAdd3"))) addShuntC->trigger();
    application.processEvents();
    Q_EMIT views->itemClicked(smithItem);
    application.processEvents();
    auto* chart = window->findChild<QWidget*>(QStringLiteral("smithChart"));
    auto* fullView = window->findChild<QWidget*>(QStringLiteral("resultFullView"));
    auto dragged = false;
    if (chart != nullptr && fullView != nullptr) {
        chart->grab();
        // The part just added is selected, so its handle is shown.
        const auto handle = chart->property("valueHandle");
        if (handle.isValid()) {
            const auto start = handle.toPointF().toPoint();
            QTest::mousePress(chart, Qt::LeftButton, {}, start);
            QTest::mouseMove(chart, start + QPoint(12, -12));
            QTest::mouseRelease(chart, Qt::LeftButton, {}, start + QPoint(12, -12));
            application.processEvents();
            dragged = deck->toPlainText().contains(QStringLiteral("CM NECWB match feedpoint shunt-c "))
                && !deck->toPlainText().contains(QStringLiteral("shunt-c 100pF"))
                && fullView->isVisible() && chart->isVisible() && stale->isHidden();
        }
    }
    // A value edited on the Feed page is written and read back with fresh part ids; selecting
    // another part on the page still emphasises its path on the chart, as the page and the
    // results keep one set of ids.
    tree->setCurrentItem(feedRow);
    application.processEvents();
    auto* value = window->findChild<QDoubleSpinBox*>(QStringLiteral("matchValue"));
    auto* addSeriesL = window->findChild<QAction*>(QStringLiteral("matchAdd0"));
    const auto selectPart = [&](const QString& label) {
        for (auto row = 0; network != nullptr && row < network->count(); ++row) {
            if (network->item(row)->text().startsWith(label + QLatin1Char(' '))) {
                network->setCurrentRow(row);
                application.processEvents();
                return true;
            }
        }
        return false;
    };
    auto selectionFollows = false;
    if (network != nullptr && value != nullptr && addSeriesL != nullptr && chart != nullptr) {
        addSeriesL->trigger();
        application.processEvents();
        value->setValue(2.5);
        Q_EMIT value->editingFinished();
        application.processEvents();
        const auto written = deck->toPlainText().contains(QStringLiteral("series-l 2.5uH"));
        Q_EMIT views->itemClicked(smithItem);
        application.processEvents();
        tree->setCurrentItem(feedRow);
        application.processEvents();
        // The shunt C, then the series L, on the chart's path in that order.
        const auto emphasised = [&](const QString& label, int path) {
            if (!selectPart(label)) return false;
            chart->grab();
            return chart->property("pathSelectedParts").toList() == QVariantList{path};
        };
        selectionFollows = written && emphasised(QStringLiteral("C1"), 0) && emphasised(QStringLiteral("L2"), 1);
        if (!selectionFollows) {
            qWarning() << "selection after a value edit" << written
                       << chart->property("pathSelectedParts") << chart->property("pathLabels");
        }
    }
    if (auto* removePart = window->findChild<QToolButton*>(QStringLiteral("matchRemove"))) {
        removePart->click();
        application.processEvents();
        selectPart(QStringLiteral("C1"));
        removePart->click();
    }
    application.processEvents();
    auto* swrThumbnail = window->findChild<QWidget*>(QStringLiteral("swrThumbnail"));
    if (swrThumbnail == nullptr) return NECWB_CHECK_FAILURE("SWR thumbnail");
    QTest::mouseClick(swrThumbnail, Qt::LeftButton, {}, QPoint(20, 20));
    application.processEvents();
    const auto swrFits = fitsAt("swrSweepPlot");

    // A length typed and saved at once is the length written, and Save is ready at once.
    tree->setCurrentItem(feedRow);
    application.processEvents();
    deck->document()->setModified(false);
    length->setFocus();
    length->selectAll();
    QTest::keyClicks(length, QStringLiteral("37"));
    const auto saveReady = save->isEnabled();
    save->trigger();
    application.processEvents();
    QFile saved(modelPath);
    const auto savedText = saved.open(QIODevice::ReadOnly | QIODevice::Text)
        ? QString::fromUtf8(saved.readAll()) : QString{};
    const auto savedLength = savedText.contains(QStringLiteral("length=37"));

    // None takes the line, the block and its CE away again.
    choose(line, QStringLiteral("None"));
    const auto restored = deck->toPlainText() == QString::fromLatin1(bare) && stale->isHidden();

    if (!blockAdded || !keptCurrent || !smithReady || !smithFits || !dragged || !selectionFollows
        || !swrFits || !saveReady || !savedLength || !restored) {
        qWarning() << "feed chain main window" << ran << blockAdded << keptCurrent << smithReady
                   << smithFits << dragged << selectionFollows << swrFits << saveReady << savedLength << restored
                   << deck->toPlainText() << savedText;
        return NECWB_CHECK_FAILURE("feed chain in the main window");
    }
    return 0;
}

}

// The network strip under the Smith chart, in the main window: its chips are there and on
// screen after a run, after another run, after a Feed page edit and the run after it, after Undo
// and Redo, and after the frequency changes (the strip went blank after a second run, #44).
auto checkStripAfterRuns(QApplication& application) -> int
{
    const QByteArray model = "CM strip\n"
                             "CM NECWB feed line RG-213 length=66ft\n"
                             "CM NECWB match feedpoint balun 4:1\n"
                             "CM NECWB match 10ft open-stub RG-213 length=2.4ft\n"
                             "CM NECWB match 25ft shunt-c 120pF\n"
                             "CE\n"
                             "GW 1 11 0 -5 0 0 5 0 0.001\nGE 0\nEX 0 1 6 0 1 0\n"
                             "FR 0 3 0 0 14 0.1\nXQ 0\nEN\n";
    FakeSolverWindow fixture(application, model, false);
    if (!fixture.opened) return NECWB_CHECK_FAILURE("strip model opened");
    auto& window = fixture.window;
    auto* runMenu = window->findChild<QMenu*>(QStringLiteral("runMenu"));
    auto* run = runMenu != nullptr && !runMenu->actions().isEmpty() ? runMenu->actions().front() : nullptr;
    auto* runs = window->findChild<QAbstractItemView*>(QStringLiteral("analysisRunsTable"));
    auto* tree = window->findChild<QTreeWidget*>(QStringLiteral("modelTree"));
    auto* views = window->findChild<QListWidget*>(QStringLiteral("resultsMoreViews"));
    if (run == nullptr || runs == nullptr || tree == nullptr || views == nullptr)
        return NECWB_CHECK_FAILURE("strip main window controls");
    const auto runOnce = [&](int count) {
        waitFor(application, 5000, [run] { return run->isEnabled(); });
        run->trigger();
        return waitFor(application, 10000, [&] {
            return runs->model()->rowCount() == count
                && rowText(*runs->model(), 0).join(u' ').contains(QStringLiteral("Completed"));
        });
    };
    const auto showSmith = [&] {
        auto* item = views->findItems(QStringLiteral("Smith chart"), Qt::MatchExactly).value(0);
        if (item != nullptr) Q_EMIT views->itemClicked(item);
        application.processEvents();
    };
    // Every chip shown, inside the strip's viewport where it is not scrolled away, and the
    // first one fully on screen.
    const auto chipsShown = [&](int expected) {
        QTest::qWait(30);
        auto* strip = window->findChild<QWidget*>(QStringLiteral("smithNetworkStrip"));
        auto* scroll = strip != nullptr ? strip->findChild<QScrollArea*>(QStringLiteral("smithNetworkScroll")) : nullptr;
        if (strip == nullptr || scroll == nullptr || !strip->isVisible()) return false;
        auto chips = strip->findChildren<QAbstractButton*>(QStringLiteral("smithNetworkChip"));
        chips.removeIf([](QAbstractButton* chip) { return chip->parentWidget() == nullptr || chip->isHidden(); });
        if (chips.size() != expected) {
            qWarning() << "strip chips" << chips.size();
            return false;
        }
        std::ranges::sort(chips, {}, [](QAbstractButton* chip) { return chip->x(); });
        const QRect first(chips.front()->mapTo(scroll->viewport(), QPoint{}), chips.front()->size());
        const auto ok = std::ranges::all_of(chips, [](QAbstractButton* chip) {
            return chip->isVisible() && chip->width() >= chip->sizeHint().width();
        }) && scroll->widget()->width() >= chips.back()->geometry().right()
            && scroll->viewport()->rect().contains(first);
        if (!ok) qWarning() << "strip content" << scroll->widget()->size() << first << scroll->viewport()->rect();
        return ok;
    };
    const auto first = runOnce(1);
    showSmith();
    const auto afterFirst = chipsShown(3);
    const auto second = runOnce(2);
    showSmith();
    const auto afterSecond = chipsShown(3);
    // A Feed page edit, while the chart is shown, then a run.
    auto* feedRow = tree->findItems(QStringLiteral("Feed"), Qt::MatchExactly | Qt::MatchRecursive).value(0);
    if (feedRow == nullptr) return NECWB_CHECK_FAILURE("strip feed row");
    tree->setCurrentItem(feedRow);
    application.processEvents();
    auto* length = window->findChild<QDoubleSpinBox*>(QStringLiteral("feedLineLength"));
    if (length == nullptr) return NECWB_CHECK_FAILURE("strip feed line length");
    length->setValue(70.0);
    Q_EMIT length->editingFinished();
    QTest::qWait(300);
    showSmith();
    const auto afterEdit = chipsShown(3);
    const auto third = runOnce(3);
    showSmith();
    const auto afterThird = chipsShown(3);
    // Undo and Redo of the edit.
    auto* deck = window->findChild<QPlainTextEdit*>(QStringLiteral("necSourceEditor"));
    QAction* undo = nullptr;
    QAction* redo = nullptr;
    for (auto* action : window->findChildren<QAction*>()) {
        if (action->objectName() == QStringLiteral("undoAction")) undo = action;
        if (action->objectName() == QStringLiteral("redoAction")) redo = action;
    }
    auto undone = false;
    auto redone = false;
    if (undo != nullptr && redo != nullptr && deck != nullptr) {
        undo->trigger();
        QTest::qWait(100);
        undone = !deck->toPlainText().contains(QStringLiteral("length=70m")) && chipsShown(3);
        redo->trigger();
        QTest::qWait(100);
        redone = deck->toPlainText().contains(QStringLiteral("length=70m")) && chipsShown(3);
    }
    // Another frequency.
    auto* frequency = window->findChild<QComboBox*>(QStringLiteral("resultsFrequency"));
    auto frequencyOk = false;
    if (frequency != nullptr && frequency->count() > 1) {
        frequency->setCurrentIndex((frequency->currentIndex() + 1) % frequency->count());
        application.processEvents();
        frequencyOk = chipsShown(3);
    }
    if (!first || !second || !third || !afterFirst || !afterSecond || !afterEdit || !afterThird
        || !undone || !redone || !frequencyOk) {
        qWarning() << "strip after runs" << first << second << third << afterFirst << afterSecond
                   << afterEdit << afterThird << (undo != nullptr) << undone << redone
                   << (frequency != nullptr) << frequencyOk;
        return NECWB_CHECK_FAILURE("network strip after runs");
    }
    return 0;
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
    if (mode == "fail") {
        std::printf("fake solver: no convergence\n");
        std::fflush(stdout);
        return 3;
    }
    QByteArray report;
    if (mode == "empty") {
        report = " FREQUENCY : 1.4000E+01 MHz\n"
                 " - - - STRUCTURE SPECIFICATION - - -\n"
                 " TOTAL SEGMENTS USED: 11\n";
    } else if (mode == "agt") {
        report = " FREQUENCY : 1.4000E+01 MHz\n"
                 " ANTENNA INPUT PARAMETERS\n"
                 " 1 6 1.0E+00 0.0E+00 1.1E-02 0.0E+00 7.2E+01 0.0E+00 0 0 5.5E-03\n"
                 " AVERAGE POWER GAIN: 9.97119E-01 - SOLID ANGLE USED IN AVERAGING: "
                 "(+4.0000)*PI STERADIANS\n";
    } else {
        return std::nullopt;
    }
    QFile output(outputPath);
    if (!output.open(QIODevice::WriteOnly | QIODevice::Truncate)) return EXIT_FAILURE;
    return output.write(report) == report.size() ? EXIT_SUCCESS : EXIT_FAILURE;
}

auto runLifecycle(QApplication& application) -> int
{
    if (const auto failed = checkRunPreparationFailure()) return failed;
    return checkRunLifecycle(application);
}

auto checkLiveShutdownAndEmptyResults(QApplication& application) -> int
{
    if (const auto failed = checkLiveShutdown(application)) return failed;
    if (const auto failed = checkLiveEmpty(application)) return failed;
    return checkMainWindow(application);
}

auto feedChainInMainWindow(QApplication& application) -> int
{
    return checkFeedChainMainWindow(application);
}

auto stripAfterRuns(QApplication& application) -> int
{
    return checkStripAfterRuns(application);
}
