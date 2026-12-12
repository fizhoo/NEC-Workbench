// Plot smoke tests, group files (necwb_plot_tests --group files): the historical overlay, Open
// Example, failed saves, the run store and Run Review.
#include "PlotSmokeSupport.h"
#include "SolverResultChecks.h"

namespace {

auto historicalOverlay(QApplication& /*application*/) -> int
{
    QSettings{}.remove(QStringLiteral("smoke/overlayVisible"));
    auto overlayVisibilityChanged = false;
    auto overlayChooseRequested = false;
    NECWB_SMOKE_STEP();
    {
        necwb::ui::HistoricalOverlayControl overlay(QStringLiteral("smoke/overlayVisible"));
        overlay.setVisibilityChangedCallback([&overlayVisibilityChanged](bool visible) {
            overlayVisibilityChanged = visible;
        });
        overlay.setChooseRequestedCallback([&overlayChooseRequested](QWidget*) {
            overlayChooseRequested = true;
        });
        auto* showOverlay = overlay.findChild<QCheckBox*>(
            QStringLiteral("showHistoricalOverlay"));
        auto* chooseOverlay = overlay.findChild<QPushButton*>(
            QStringLiteral("chooseHistoricalOverlay"));
        if (showOverlay == nullptr || chooseOverlay == nullptr || showOverlay->isEnabled()
            || showOverlay->isChecked()) {
            return NECWB_SMOKE_FAILURE("historical overlay defaults");
        }
        overlay.setSelection(QStringLiteral("Run A"), QStringLiteral("Compatible"));
        showOverlay->click();
        chooseOverlay->click();
        if (!showOverlay->isEnabled() || !overlayVisibilityChanged
            || !overlayChooseRequested) {
            return NECWB_SMOKE_FAILURE("historical overlay controls");
        }
    }
    NECWB_SMOKE_STEP();
    {
        necwb::ui::HistoricalOverlayControl overlay(QStringLiteral("smoke/overlayVisible"));
        if (!overlay.isChecked())
            return NECWB_SMOKE_FAILURE("historical overlay visibility persistence");
    }
    QSettings{}.remove(QStringLiteral("smoke/overlayVisible"));
    return 0;
}

auto openExample(QApplication& application) -> int
{
    // File › Open Example… opens a shipped example as an untitled, unchanged copy that never
    // goes into the recent models; an unedited copy is left without asking, an edited one asks;
    // Save suggests a folder of the user's own, refuses the examples folder, and the saved path
    // is then recent. Closing on an example copy reopens nothing at the next launch.
    NECWB_SMOKE_STEP();
    {
        QSettings exampleSettings;
        const QStringList exampleKeys{QStringLiteral("files/recentModels"),
            QStringLiteral("files/recentOpened"), QStringLiteral("files/reopenLastModel"),
            QStringLiteral("files/reopening"), QStringLiteral("files/closedOnExample")};
        std::vector<QVariant> savedExampleSettings;
        for (const auto& key : exampleKeys) savedExampleSettings.push_back(exampleSettings.value(key));
        necwb::ui::recentModels::clear();
        necwb::ui::recentModels::setReopenAtStartup(true);
        necwb::ui::exampleModels::setClosedOnExample(false);
        QTemporaryDir exampleRoot;
        const QDir root(exampleRoot.path());
        root.mkpath(QStringLiteral("work/examples"));
        const auto examplePath = root.filePath(QStringLiteral("work/examples/20m-moxon-rectangle.nec"));
        const auto otherPath = root.filePath(QStringLiteral("other.nec"));
        const auto savedPath = root.filePath(QStringLiteral("saved.nec"));
        const QByteArray exampleDeck("CM example\nCE\nGW 1 11 -5 0 6 5 0 6 0.001\nGE 0\nEN\n");
        for (const auto& path : {examplePath, otherPath}) {
            QFile file(path);
            if (file.open(QIODevice::WriteOnly)) file.write(exampleDeck);
        }
        // Read-only, as inside the AppImage.
        QFile::setPermissions(examplePath, QFileDevice::ReadOwner | QFileDevice::ReadUser);
        const auto previousDirectory = QDir::currentPath();
        QDir::setCurrent(root.filePath(QStringLiteral("work")));
        const auto examplesFound = necwb::ui::exampleFolder()
            == QDir::cleanPath(QDir(root.filePath(QStringLiteral("work/examples"))).absolutePath());
        const auto saveFolderExisted = QFileInfo::exists(QDir(QStandardPaths::writableLocation(
            QStandardPaths::DocumentsLocation)).filePath(QStringLiteral("NEC Workbench")));
        const auto readExample = [&] {
            QFile file(examplePath);
            return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray{};
        };

        // Answers every dialog that comes up: a file dialog with fileAnswer (cancelled when
        // empty), a message box with boxAnswer; each is noted in seen.
        QString fileAnswer;
        auto boxAnswer = QMessageBox::Cancel;
        QStringList seen;
        QTimer answering;
        QPointer<QWidget> lastModal;
        auto unanswered = 0;
        QObject::connect(&answering, &QTimer::timeout, [&] {
            auto* modal = QApplication::activeModalWidget();
            // A dialog still up half a second after it was answered fails the step instead of
            // hanging it.
            if (modal != nullptr && modal == lastModal) {
                if (++unanswered < 25) return;
                seen << QStringLiteral("stuck %1").arg(modal->windowTitle());
                static_cast<QDialog*>(modal)->reject();
                return;
            }
            lastModal = modal;
            unanswered = 0;
            if (auto* dialog = qobject_cast<QFileDialog*>(modal)) {
                seen << QStringLiteral("file %1 %2").arg(QDir::cleanPath(dialog->directory().absolutePath()),
                    dialog->selectedFiles().value(0));
                if (fileAnswer.isEmpty()) {
                    dialog->reject();
                } else {
                    // Typed, as its folder may not be listed yet.
                    if (auto* name = dialog->findChild<QLineEdit*>(QStringLiteral("fileNameEdit")))
                        name->setText(fileAnswer);
                    // Later, so its replace prompt is answered here too.
                    QMetaObject::invokeMethod(dialog, &QDialog::accept, Qt::QueuedConnection);
                }
            } else if (auto* box = qobject_cast<QMessageBox*>(modal)) {
                seen << QStringLiteral("box %1: %2").arg(box->windowTitle(), box->text());
                // The file dialog's own "already exists" prompt is answered Yes.
                if (auto* replace = box->button(QMessageBox::Yes); replace != nullptr
                    && box->text().contains(QStringLiteral("already exists"))) replace->click();
                else if (auto* button = box->button(boxAnswer)) button->click();
                else box->accept();
            }
        });
        answering.start(20);

        auto window = std::make_unique<necwb::ui::MainWindow>();
        window->resize(1400, 900);
        window->show();
        application.processEvents();
        auto* fileMenu = window->findChild<QMenu*>(QStringLiteral("fileMenu"));
        auto* openExample = window->findChild<QAction*>(QStringLiteral("openExampleAction"));
        auto* openFile = window->findChild<QAction*>(QStringLiteral("openNecFileAction"));
        auto* recentMenu = window->findChild<QMenu*>(QStringLiteral("recentModelsMenu"));
        auto* deck = window->findChild<QPlainTextEdit*>(QStringLiteral("necSourceEditor"));
        QAction* save = nullptr;
        for (auto* action : fileMenu != nullptr ? fileMenu->actions() : QList<QAction*>{})
            if (action->text() == QStringLiteral("&Save")) save = action;
        const auto inRecent = [&](const QString& path) {
            const auto absolute = QFileInfo(path).absoluteFilePath();
            auto listed = necwb::ui::recentModels::list().contains(absolute);
            for (auto* action : recentMenu != nullptr ? recentMenu->actions() : QList<QAction*>{})
                listed = listed || action->data().toString() == absolute;
            return listed;
        };
        const auto isExampleCopy = [&] {
            return window->windowTitle().startsWith(QStringLiteral("20m-moxon-rectangle (example)"))
                && deck != nullptr && deck->toPlainText().toUtf8() == exampleDeck && !inRecent(examplePath);
        };
        const auto inMenu = fileMenu != nullptr && openExample != nullptr
            && fileMenu->actions().contains(openExample) && openExample->isEnabled();

        // Open the example from the menu; open another model without editing: no prompt.
        fileAnswer = examplePath;
        if (openExample != nullptr) openExample->trigger();
        application.processEvents();
        const auto exampleDialog = seen.value(0).startsWith(QStringLiteral("file %1 ")
            .arg(necwb::ui::exampleFolder()));
        const auto openedClean = isExampleCopy() && !deck->document()->isModified()
            && !window->isWindowModified() && save != nullptr && save->isEnabled();
        seen.clear();
        fileAnswer = otherPath;
        if (openFile != nullptr) openFile->trigger();
        application.processEvents();
        const auto leftWithoutPrompt = seen.size() == 1 && seen.front().startsWith(QStringLiteral("file "))
            && window->windowTitle().startsWith(QStringLiteral("other.nec"));

        // Open it again and edit it: leaving it asks; Cancel keeps the copy.
        seen.clear();
        fileAnswer = examplePath;
        if (openExample != nullptr) openExample->trigger();
        application.processEvents();
        if (deck != nullptr) {
            auto cursor = deck->textCursor();
            cursor.movePosition(QTextCursor::Start);
            cursor.insertText(QStringLiteral("CM edited\n"));
            deck->setTextCursor(cursor);
        }
        application.processEvents();
        const auto edited = deck != nullptr && deck->document()->isModified() && window->isWindowModified();
        seen.clear();
        fileAnswer = otherPath;
        boxAnswer = QMessageBox::Cancel;
        if (openFile != nullptr) openFile->trigger();
        application.processEvents();
        const auto askedOnLeaving = seen.size() == 2 && seen.at(1).startsWith(QStringLiteral("box Unsaved Changes"))
            && window->windowTitle().startsWith(QStringLiteral("20m-moxon-rectangle (example)"));

        // Save: the dialog suggests Documents/NEC Workbench and the example's name; saving into
        // the examples folder is refused and leaves the example as it was.
        seen.clear();
        fileAnswer = examplePath;
        if (save != nullptr) save->trigger();
        application.processEvents();
        const auto suggested = QDir(necwb::ui::exampleModels::saveFolder()).filePath(
            QStringLiteral("20m-moxon-rectangle.nec"));
        const auto saveSuggested = !seen.isEmpty()
            && seen.at(0) == QStringLiteral("file %1 %2").arg(necwb::ui::exampleModels::saveFolder(), suggested);
        const auto refused = seen.size() == 3 && seen.at(2).startsWith(QStringLiteral("box Save Failed"))
            && seen.at(2).contains(necwb::ui::exampleModels::readOnlyReason())
            && readExample() == exampleDeck && deck->document()->isModified() && !inRecent(examplePath)
            && window->windowTitle().startsWith(QStringLiteral("20m-moxon-rectangle (example)"));

        // Saving somewhere real makes it an ordinary model, listed in Open Recent.
        seen.clear();
        fileAnswer = savedPath;
        if (save != nullptr) save->trigger();
        application.processEvents();
        QFile savedFile(savedPath);
        // Read as text: a save writes the platform's line endings.
        const auto savedReal = seen.size() == 1 && savedFile.open(QIODevice::ReadOnly | QIODevice::Text)
            && savedFile.readAll().startsWith("CM edited\nCM example") && !deck->document()->isModified()
            && window->windowTitle().startsWith(QStringLiteral("saved.nec")) && inRecent(savedPath)
            && !inRecent(examplePath) && readExample() == exampleDeck;

        // Closing on an unedited example copy: the next launch shows the start panel.
        fileAnswer = examplePath;
        if (openExample != nullptr) openExample->trigger();
        application.processEvents();
        seen.clear();
        window->close();
        application.processEvents();
        const auto closedQuietly = seen.isEmpty() && necwb::ui::exampleModels::closedOnExample();
        window = std::make_unique<necwb::ui::MainWindow>();
        window->resize(1400, 900);
        window->show();
        application.processEvents();
        window->reopenLastModel(false);
        application.processEvents();
        auto* start = window->findChild<QWidget*>(QStringLiteral("startPanel"));
        const auto startedEmpty = start != nullptr && start->isVisible()
            && window->windowTitle().startsWith(QStringLiteral("Untitled"));
        answering.stop();
        window.reset();

        QDir::setCurrent(previousDirectory);
        if (!saveFolderExisted) QDir().rmdir(necwb::ui::exampleModels::saveFolder());
        QFile::setPermissions(examplePath, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
        for (std::size_t index = 0; index < exampleKeys.size(); ++index) {
            if (savedExampleSettings[index].isValid())
                exampleSettings.setValue(exampleKeys[index], savedExampleSettings[index]);
            else exampleSettings.remove(exampleKeys[index]);
        }
        if (!examplesFound || !inMenu || !exampleDialog || !openedClean || !leftWithoutPrompt || !edited
            || !askedOnLeaving || !saveSuggested || !refused || !savedReal || !closedQuietly || !startedEmpty) {
            qWarning() << "open example" << examplesFound << inMenu << exampleDialog << openedClean
                       << leftWithoutPrompt << edited << askedOnLeaving << saveSuggested << refused
                       << savedReal << closedQuietly << startedEmpty << seen;
            return NECWB_SMOKE_FAILURE("open example as an untitled copy");
        }
    }
    return 0;
}

auto failedSave(QApplication& application) -> int
{
    // A save that fails says so and changes nothing: not the file, its name, the modified flag
    // or the status line. Save onto a read-only file, Save As into a read-only folder, and Save
    // with a file size limit below the deck.
    auto failedSaveKeepsState = false;
    NECWB_SMOKE_STEP();
#ifdef Q_OS_UNIX
    const auto runningAsRoot = ::geteuid() == 0;
#else
    const auto runningAsRoot = false;
#endif
    if (runningAsRoot) {
        qInfo() << "SKIP failed save: root can write read-only files";
        failedSaveKeepsState = true;
    } else {
        QSettings settings;
        const auto savedRecent = settings.value(QStringLiteral("files/recentModels"));
        QTemporaryDir directory;
        const auto modelPath = directory.filePath(QStringLiteral("read-only.nec"));
        const QByteArray original = "GW 1 11 0 -5 0 0 5 0 .001\nGE 0\nEX 0 1 6 0 1 0\nFR 0 1 0 0 14 0\nEN\n";
        QFile modelFile(modelPath);
        if (directory.isValid() && modelFile.open(QIODevice::WriteOnly)) {
            modelFile.write(original);
            modelFile.close();
        }
        settings.setValue(QStringLiteral("files/recentModels"), QStringList{modelPath});
        settings.sync();
        necwb::ui::MainWindow mainWindow;
        mainWindow.resize(1400, 900);
        mainWindow.show();
        application.processEvents();
        if (auto* recent = mainWindow.findChild<QMenu*>(QStringLiteral("recentModelsMenu"))) {
            for (auto* item : recent->actions())
                if (item->data().toString() == modelPath) { item->trigger(); break; }
        }
        application.processEvents();
        const auto action = [&mainWindow](const QString& text) -> QAction* {
            for (auto* found : mainWindow.findChildren<QAction*>())
                if (found->text() == text) return found;
            return nullptr;
        };
        auto* deck = mainWindow.findChild<QPlainTextEdit*>(QStringLiteral("necSourceEditor"));
        auto* save = action(QStringLiteral("&Save"));
        auto* saveAs = action(QStringLiteral("Save &As…"));
        if (deck != nullptr && save != nullptr && saveAs != nullptr
            && deck->toPlainText().startsWith(QStringLiteral("GW 1 11"))) {
            const auto readFile = [](const QString& path) {
                QFile file(path);
                return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray{};
            };
            const auto unchanged = [&](const QString& step) {
                const auto kept = readFile(modelPath) == original && deck->document()->isModified()
                    && mainWindow.windowTitle().startsWith(QStringLiteral("read-only.nec"))
                    && !mainWindow.statusBar()->currentMessage().startsWith(QStringLiteral("Saved"));
                if (!kept)
                    qWarning() << "failed save" << step << readFile(modelPath) << deck->document()->isModified()
                               << mainWindow.windowTitle() << mainWindow.statusBar()->currentMessage();
                return kept;
            };
            // Answers the Save Failed box, and, for Save As, first the file dialog. Its timers
            // end with this block, and it gives up after about a second without a dialog.
            QString reported;
            QString reason;
            QObject answering;
            const std::function<void(const QString&, int)> answerWithin = [&](const QString& target, int tries) {
                QTimer::singleShot(50, &answering, [&, target, tries] {
                    if (auto* dialog = qobject_cast<QFileDialog*>(QApplication::activeModalWidget())) {
                        dialog->selectFile(target);
                        static_cast<QDialog*>(dialog)->accept();
                        answerWithin({}, 20);
                    } else if (auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) {
                        reported = box->windowTitle();
                        reason = box->text();
                        box->accept();
                    } else if (tries > 0) {
                        answerWithin(target, tries - 1);
                    }
                });
            };
            const auto answer = [&](const QString& target) { answerWithin(target, 20); };
            deck->appendPlainText(QStringLiteral("CM edited"));
            application.processEvents();
            QFile::setPermissions(modelPath, QFileDevice::ReadOwner | QFileDevice::ReadUser);
            answer({});
            save->trigger();
            application.processEvents();
            const auto readOnlyFile = reported == QStringLiteral("Save Failed") && unchanged(QStringLiteral("save"));
            QFile::setPermissions(modelPath, QFileDevice::ReadOwner | QFileDevice::WriteOwner
                | QFileDevice::ReadUser | QFileDevice::WriteUser);
            auto readOnlyFolder = true;
#ifdef Q_OS_UNIX
            // Windows has no read-only folders.
            const auto lockedFolder = directory.filePath(QStringLiteral("locked"));
            QDir().mkpath(lockedFolder);
            QFile::setPermissions(lockedFolder, QFileDevice::ReadOwner | QFileDevice::ExeOwner);
            reported.clear();
            answer(QDir(lockedFolder).filePath(QStringLiteral("elsewhere.nec")));
            saveAs->trigger();
            application.processEvents();
            // The box says the folder cannot be written to, not "Unknown error".
            readOnlyFolder = reported == QStringLiteral("Save Failed") && unchanged(QStringLiteral("save as"))
                && reason.contains(QStringLiteral("The folder %1 cannot be written to.")
                    .arg(QDir::toNativeSeparators(QFileInfo(lockedFolder).absoluteFilePath())))
                && !QFileInfo::exists(QDir(lockedFolder).filePath(QStringLiteral("elsewhere.nec")));
            if (!readOnlyFolder) qWarning() << "read-only folder" << reported << reason;
            QFile::setPermissions(lockedFolder, QFileDevice::ReadOwner | QFileDevice::WriteOwner
                | QFileDevice::ExeOwner);
#endif
            // A file that opens but cannot take the whole deck (a file size limit below it): the
            // old save called this saved and cleared the flag.
            auto partialWrite = true;
#ifdef Q_OS_LINUX
            rlimit limit{};
            if (::getrlimit(RLIMIT_FSIZE, &limit) == 0) {
                const auto previousSignal = std::signal(SIGXFSZ, SIG_IGN);
                auto small = limit;
                small.rlim_cur = 16;
                reported.clear();
                answer({});
                ::setrlimit(RLIMIT_FSIZE, &small);
                save->trigger();
                // The run files' checked write fails the same way rather than leaving 16 bytes.
                const auto runFile = directory.filePath(QStringLiteral("model.nec"));
                const auto runFileFailed = !necwb::ui::writeFile(runFile, original);
                ::setrlimit(RLIMIT_FSIZE, &limit);
                std::signal(SIGXFSZ, previousSignal);
                application.processEvents();
                partialWrite = reported == QStringLiteral("Save Failed") && unchanged(QStringLiteral("partial write"))
                    && runFileFailed && necwb::ui::writeFile(runFile, original) && readFile(runFile) == original;
                if (!partialWrite) qWarning() << "partial write" << reported << reason << runFileFailed;
            }
#endif
            // Writable again, the same Save succeeds and only then clears the flag.
            save->trigger();
            application.processEvents();
            const auto savedAfter = readFile(modelPath).contains("CM edited") && !deck->document()->isModified()
                && mainWindow.statusBar()->currentMessage() == QStringLiteral("Saved read-only.nec");
            failedSaveKeepsState = readOnlyFile && readOnlyFolder && partialWrite && savedAfter;
            if (!failedSaveKeepsState)
                qWarning() << "failed save" << readOnlyFile << readOnlyFolder << partialWrite << savedAfter;
            deck->document()->setModified(false);
        }
        settings.setValue(QStringLiteral("files/recentModels"), savedRecent);
        settings.sync();
    }
    if (!failedSaveKeepsState)
        return NECWB_SMOKE_FAILURE("a failed save keeps the file, its name and the modified flag");
    return 0;
}

auto runStore(QApplication& application) -> int
{
    QTemporaryDir directory;
    necwb::ui::AnalysisRunStore store(directory.path());
    auto run = store.create(QStringLiteral("nec2"), QStringLiteral("/tmp/test-dipole.nec"));
    run.status = QStringLiteral("Completed");
    run.userNote = QStringLiteral("Shortened right side");
    run.durationSeconds = 1.25;
    run.outputBytes = 8192;
    run.frequencyCount = 3;
    run.hasImpedance = true;
    run.hasCurrents = true;
    run.hasRadiation = true;
    run.modelFingerprint = QStringLiteral("baseline-model-fingerprint");
    run.referenceImpedanceOhms = 75.0;
    run.impedanceFrequenciesMHz = {7.0, 14.0, 21.0};
    run.radiationCoverage = {{14.0, 1, 73, "radiation-grid-fingerprint"}};
    if (!store.save(run)) {
        return NECWB_SMOKE_FAILURE("analysis run storage");
    }
    if (store.loadRecent(1).size() != 1 || !store.loadRecent(0).empty())
        return NECWB_SMOKE_FAILURE("recent analysis run storage");
    const QByteArray reviewOutput =
        " FREQUENCY : 1.4100E+01 MHz\n"
        " --------- ANTENNA INPUT PARAMETERS ---------\n"
        " 1 6 1.0E+00 0.0E+00 1.0E-02 0.0E+00 5.0E+01 0.0E+00 0 0 5.0E-03\n";
    QFile reviewOutputFile(QDir(run.directory).filePath(QStringLiteral("model.out")));
    QFile reviewSourceFile(QDir(run.directory).filePath(QStringLiteral("model.source.nec")));
    QFile reviewDeckFile(QDir(run.directory).filePath(QStringLiteral("model.nec")));
    const auto reviewArtifactsWritten = reviewOutputFile.open(QIODevice::WriteOnly)
        && reviewOutputFile.write(reviewOutput) == reviewOutput.size()
        && reviewSourceFile.open(QIODevice::WriteOnly)
        && reviewSourceFile.write("CM authored source\nGW 1 11 0 0 0 1 0 0 0.001\nGE 0\nEN\n") > 0
        && reviewDeckFile.open(QIODevice::WriteOnly)
        && reviewDeckFile.write("CM generated deck\nGW 1 11 0 0 0 1 0 0 0.001\nGE 0\nEN\n") > 0;
    reviewOutputFile.close();
    reviewSourceFile.close();
    reviewDeckFile.close();
    necwb::ui::RunReviewWindow runReview;
    const auto runReviewCompact = hasCompactMargins(runReview, 6);
    const auto reviewLoaded = reviewArtifactsWritten
        && runReview.showRun(run, QStringLiteral("active-model.nec"));
    application.processEvents();
    auto* reviewTabs = runReview.findChild<QTabWidget*>(QStringLiteral("runReviewTabs"));
    auto* reviewIdentity = runReview.findChild<QLabel*>(QStringLiteral("runReviewIdentity"));
    auto* reviewActiveModel = runReview.findChild<QLabel*>(QStringLiteral("runReviewActiveModel"));
    auto* reviewSnapshot = runReview.findChild<QWidget*>(
        QStringLiteral("historicalInputSnapshotPanel"));
    auto* reviewUnusedInputPage = runReview.findChild<QWidget*>(
        QStringLiteral("runReviewInputPage"));
    const auto runReviewValid = reviewLoaded && runReview.isVisible()
        && runReview.parentWidget() == nullptr
        && !runReview.testAttribute(Qt::WA_QuitOnClose)
        && reviewTabs != nullptr && reviewTabs->count() == 3
        && reviewTabs->tabText(0) == QStringLiteral("Summary")
        && reviewTabs->tabText(1) == QStringLiteral("Impedance")
        && reviewTabs->tabText(2) == QStringLiteral("Raw Output")
        && reviewIdentity != nullptr
        && reviewIdentity->text().contains(QStringLiteral("test-dipole.nec"))
        && reviewActiveModel != nullptr
        && reviewActiveModel->text().contains(QStringLiteral("active-model.nec"))
        && reviewSnapshot != nullptr && !reviewSnapshot->isHidden()
        && reviewUnusedInputPage != nullptr && reviewUnusedInputPage->isHidden()
        // One solve: no solve selector.
        && !runReview.findChild<QWidget*>(QStringLiteral("runReviewSolve"))->isVisibleTo(&runReview);
    auto* priorReviewPage = reviewTabs == nullptr ? nullptr : reviewTabs->currentWidget();
    necwb::ui::AnalysisRunStore defaultReviewStore;
    auto reviewOptimizationSession = defaultReviewStore.create(QStringLiteral("nec2"),
        QStringLiteral("/tmp/test-dipole.nec"), QStringLiteral("optimization-session"));
    reviewOptimizationSession.status = QStringLiteral("Completed");
    const auto reviewOptimizationSaved = defaultReviewStore.save(reviewOptimizationSession);
    QFile reviewOptimizationMetadata(QDir(reviewOptimizationSession.directory).filePath(
        QStringLiteral("optimization-session.json")));
    const auto reviewOptimizationMetadataWritten = reviewOptimizationMetadata.open(
            QIODevice::WriteOnly | QIODevice::Truncate)
        && reviewOptimizationMetadata.write("{}") == 2;
    reviewOptimizationMetadata.close();
    const auto optimizationReviewLoaded = reviewOptimizationSaved
        && reviewOptimizationMetadataWritten
        && runReview.showRun(reviewOptimizationSession,
            QStringLiteral("active-model.nec"));
    application.processEvents();
    auto* reviewOptimizationConfiguration = runReview.findChild<QWidget*>(
        QStringLiteral("optimizationConfigurationPanel"));
    const auto runReviewSwitchesCleanly = optimizationReviewLoaded
        && reviewTabs != nullptr && reviewTabs->count() == 1
        && reviewTabs->tabText(0) == QStringLiteral("Optimization")
        && priorReviewPage != nullptr && priorReviewPage->isHidden()
        && reviewOptimizationConfiguration != nullptr
        && reviewOptimizationConfiguration->isHidden();
    defaultReviewStore.removeGroup(
        reviewOptimizationSession.id, reviewOptimizationSession.directory);
    runReview.close();
    auto session = store.create(QStringLiteral("nec2"), QStringLiteral("/tmp/test-dipole.nec"),
        QStringLiteral("optimization-session"));
    session.status = QStringLiteral("Completed");
    session.summary = QStringLiteral("Best candidate: length = 10");
    session.candidateCount = 2;
    if (!store.save(session)) return NECWB_SMOKE_FAILURE("optimization session storage");
    auto candidate = store.create(QStringLiteral("nec2"), QStringLiteral("/tmp/test-dipole.nec"),
        QStringLiteral("optimization-candidate"), session.id);
    candidate.status = QStringLiteral("Completed");
    if (!store.save(candidate)) return NECWB_SMOKE_FAILURE("optimization candidate storage");
    const auto loaded = store.load();
    const auto loadedRun = std::ranges::find(loaded, run.id, &necwb::ui::AnalysisRunRecord::id);
    const auto loadedSession = std::ranges::find(loaded, session.id, &necwb::ui::AnalysisRunRecord::id);
    const auto loadedCandidate = std::ranges::find(loaded, candidate.id, &necwb::ui::AnalysisRunRecord::id);
    const auto storeValid = loaded.size() == 3 && loadedRun != loaded.end()
        && loadedRun->status == QStringLiteral("Completed")
        && loadedRun->sourceFile == QStringLiteral("/tmp/test-dipole.nec")
        && loadedRun->userNote == QStringLiteral("Shortened right side")
        && loadedRun->backend == QStringLiteral("nec2")
        && loadedRun->durationSeconds == 1.25 && loadedRun->outputBytes == 8192
        && loadedRun->frequencyCount == 3 && loadedRun->hasImpedance
        && loadedRun->hasCurrents && loadedRun->hasRadiation
        && loadedRun->modelFingerprint == QStringLiteral("baseline-model-fingerprint")
        && loadedRun->referenceImpedanceOhms == 75.0
        && loadedRun->impedanceFrequenciesMHz == std::vector<double>({7.0, 14.0, 21.0})
        && loadedRun->radiationCoverage.size() == 1
        && loadedRun->radiationCoverage.front().frequencyMHz == 14.0
        && loadedRun->radiationCoverage.front().patternIndex == 1
        && loadedRun->radiationCoverage.front().sampleCount == 73
        && loadedRun->radiationCoverage.front().directionFingerprint
            == "radiation-grid-fingerprint"
        && loadedSession != loaded.end()
        && loadedSession->runType == QStringLiteral("optimization-session")
        && loadedSession->candidateCount == 2
        && loadedCandidate != loaded.end() && loadedCandidate->parentId == session.id;
    const auto runDeletionSafe = !store.remove(directory.path())
        && store.removeGroup(session.id, session.directory)
        && !QFileInfo::exists(session.directory) && !QFileInfo::exists(candidate.directory)
        && store.remove(run.directory) && !QFileInfo::exists(run.directory);
    const auto passed = storeValid
        && runReviewValid
        && runReviewSwitchesCleanly
        && runReviewCompact
        && runDeletionSafe;
    if (!passed) qWarning() << "run store" << storeValid << "run deletion" << runDeletionSafe;
    if (!passed) return NECWB_SMOKE_FAILURE("final integrated smoke state");
    return 0;
}

}

auto filesSteps() -> std::vector<SmokeStep>
{
    return {
        {"historical overlay controls and persistence", &historicalOverlay},
        {"open example as an untitled copy", &openExample},
        {"failed save", &failedSave},
        {"run store and Run Review", &runStore},
        {"Run and AGT end states and records", &runLifecycle},
    };
}
