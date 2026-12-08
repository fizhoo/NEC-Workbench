// Plot smoke tests, group geometry (necwb_plot_tests --group geometry): workspace navigation and
// layout, the geometry planes and views, view labels.
#include "PlotSmokeSupport.h"

namespace {

auto workspaceNavigation(QApplication& application) -> int
{
    auto consolidatedSetupNavigation = false;
    auto linkedParameterDeleted = false;
    auto resultsColumnNavigation = false;
    auto bottomPanelNavigation = false;
    auto validationWindowNavigation = false;
    auto deckInCenter = false;
    auto geometryInMainWindow = false;
    auto undoFollowsFocusChanges = false;
    auto setupWindowNavigation = false;
    auto optimizationWindowNavigation = false;
    auto dialogDensityIsIncremental = false;
    QSettings resultWindowSettings;
    resultWindowSettings.remove(QStringLiteral("resultsColumn"));
    resultWindowSettings.remove(QStringLiteral("mainWindow/v2"));
    resultWindowSettings.remove(QStringLiteral("ui/bottomPanel"));
    resultWindowSettings.sync();
    NECWB_SMOKE_STEP();
    {
        necwb::ui::MainWindow mainWindow;
        mainWindow.setProperty("workspaceDensityId", QStringLiteral("density-smoke-sentinel"));
        auto* necDeckAction = mainWindow.findChild<QAction*>(QStringLiteral("necDeckAction"));
        auto* optimizeModuleAction = mainWindow.findChild<QAction*>(
            QStringLiteral("optimizeModuleAction"));
        auto* optimizationWorkspace = optimizerChild<QWidget>(
            QStringLiteral("optimizationWorkspace"));
        auto* validateMenu = mainWindow.findChild<QMenu*>(QStringLiteral("validateMenu"));
        auto* runMenu = mainWindow.findChild<QMenu*>(QStringLiteral("runMenu"));
        auto* recentModelsMenu = mainWindow.findChild<QMenu*>(
            QStringLiteral("recentModelsMenu"));
        auto* resultsWorkspace = mainWindow.findChild<QTabWidget*>(
            QStringLiteral("resultsWorkspace"));
        auto* bottomPanel = mainWindow.findChild<QWidget*>(QStringLiteral("bottomPanel"));
        auto* toggleBottomPanel = mainWindow.findChild<QAction*>(
            QStringLiteral("toggleBottomPanelAction"));
        auto* problemsScope = mainWindow.findChild<QLabel*>(QStringLiteral("problemsScope"));
        // One toolbar row and the model tree; the Project Tree dock and its toggle are gone.
        auto* toolBar = mainWindow.findChild<QToolBar*>(QStringLiteral("workbenchToolBar"));
        const auto compactPrimaryNavigation = mainWindow.findChild<QWidget*>(
            QStringLiteral("moduleNavigationToolbar")) == nullptr
            && mainWindow.findChild<QWidget*>(QStringLiteral("projectDock")) == nullptr
            && mainWindow.findChild<QWidget*>(QStringLiteral("modelTree")) != nullptr
            && toolBar != nullptr && !toolBar->isMovable()
            && toolBar->findChild<QComboBox*>(QStringLiteral("toolBarBackend")) != nullptr;
        auto* openValidation = mainWindow.findChild<QAction*>(
            QStringLiteral("showAverageGainResultAction"));
        auto* openConvergence = mainWindow.findChild<QAction*>(
            QStringLiteral("segmentationConvergenceAction"));
        auto* reviewRuns = mainWindow.findChild<QAction*>(
            QStringLiteral("reviewRunHistoryAction"));
        auto* toggleResultsColumn = mainWindow.findChild<QAction*>(
            QStringLiteral("toggleResultsColumnAction"));
        auto* showRawOutput = mainWindow.findChild<QAction*>(
            QStringLiteral("showRawOutputAction"));
        const auto overlays = mainWindow.findChildren<QCheckBox*>(
            QStringLiteral("showHistoricalOverlay"));
        // Setup pages and Variables live in the properties pane, the deck in the center.
        consolidatedSetupNavigation = mainWindow.findChild<QAction*>(
                QStringLiteral("setupModuleAction")) == nullptr
            && mainWindow.findChild<QTabWidget*>(QStringLiteral("setupWorkspace")) == nullptr
            && mainWindow.findChild<QTabWidget*>(QStringLiteral("modelWorkspace")) == nullptr
            && mainWindow.findChild<QAction*>(QStringLiteral("modelModuleAction")) == nullptr
            // The deck is raw source only; its cards are tables in the properties pane.
            && mainWindow.findChild<QTabWidget*>(QStringLiteral("necDeckWorkspace")) == nullptr
            && mainWindow.findChild<QWidget*>(QStringLiteral("cardsPanel")) == nullptr
            // Validation has no window or Overview of its own: the scope note heads Problems.
            && mainWindow.findChild<QTabWidget*>(QStringLiteral("validationWorkspace")) == nullptr
            && mainWindow.findChild<QWidget*>(QStringLiteral("validationOverview")) == nullptr
            && bottomPanel != nullptr && bottomPanel->isAncestorOf(problemsScope)
            && compactPrimaryNavigation
            && validateMenu != nullptr && runMenu != nullptr
            && recentModelsMenu != nullptr && !recentModelsMenu->actions().isEmpty()
            && openValidation != nullptr && validateMenu->actions().contains(openValidation)
            && reviewRuns != nullptr && runMenu->actions().contains(reviewRuns)
            && runMenu->actions().contains(mainWindow.findChild<QAction*>(
                QStringLiteral("openRunFolderAction")))
            // The main window is a normal resizable window, and run progress lives in
            // the bottom panel's Run log rather than a status bar widget.
            && mainWindow.layout()->sizeConstraint() != QLayout::SetFixedSize
            && mainWindow.maximumSize() == QSize(QWIDGETSIZE_MAX, QWIDGETSIZE_MAX)
            && !mainWindow.statusBar()->isSizeGripEnabled()
            && mainWindow.findChild<QWidget*>(QStringLiteral("solverActivityWidget")) == nullptr;
        // Average Gain and Convergence open in the center under ← Geometry; Esc goes back.
        if (openValidation != nullptr && openConvergence != nullptr) {
            mainWindow.show();
            auto* split = mainWindow.findChild<QSplitter*>(QStringLiteral("workbenchSplit"));
            auto* geometry = mainWindow.findChild<QWidget*>(QStringLiteral("geometryWorkspace"));
            auto* averageGain = mainWindow.findChild<QWidget*>(QStringLiteral("averageGainView"));
            auto* convergence = mainWindow.findChild<QWidget*>(QStringLiteral("convergenceView"));
            const auto shownInCenter = [&](QWidget* view) {
                return view != nullptr && split != nullptr && split->isAncestorOf(view)
                    && view->isVisible() && geometry != nullptr && !geometry->isVisible();
            };
            openValidation->trigger();
            application.processEvents();
            const auto averageGainShown = shownInCenter(averageGain);
            if (auto* back = mainWindow.findChild<QToolButton*>(QStringLiteral("averageGainViewBack")))
                back->click();
            application.processEvents();
            const auto averageGainBack = geometry->isVisible() && !averageGain->isVisible();
            openConvergence->setEnabled(true);
            openConvergence->trigger();
            application.processEvents();
            const auto convergenceShown = shownInCenter(convergence);
            QTest::keyClick(convergence, Qt::Key_Escape);
            application.processEvents();
            validationWindowNavigation = averageGainShown && averageGainBack && convergenceShown
                && geometry->isVisible() && !convergence->isVisible()
                && topLevelDialog(QStringLiteral("validationWindow")) == nullptr;
            if (!validationWindowNavigation)
                qWarning() << "validation in center" << averageGainShown << averageGainBack
                           << convergenceShown;
        }
        // The NEC Deck opens in the center in place of the geometry; ← Geometry returns.
        auto* deckWorkspace = mainWindow.findChild<QWidget*>(QStringLiteral("necSourceEditor"));
        if (deckWorkspace != nullptr && necDeckAction != nullptr) {
            mainWindow.show();
            necDeckAction->setEnabled(true);
            necDeckAction->trigger();
            application.processEvents();
            auto* split = mainWindow.findChild<QWidget*>(QStringLiteral("workbenchSplit"));
            auto* geometryWorkspace = mainWindow.findChild<QWidget*>(
                QStringLiteral("geometryWorkspace"));
            const auto deckShown = deckWorkspace->window() == &mainWindow && split != nullptr
                && split->isAncestorOf(deckWorkspace) && deckWorkspace->isVisible()
                && geometryWorkspace != nullptr && !geometryWorkspace->isVisible()
                && topLevelDialog(QStringLiteral("modelEditorWindow")) == nullptr;
            if (auto* back = mainWindow.findChild<QToolButton*>(QStringLiteral("necDeckViewBack")))
                back->click();
            application.processEvents();
            deckInCenter = deckShown && !deckWorkspace->isVisible()
                && geometryWorkspace->isVisible();
            // Geometry lives in the main window's center, not in a window of its own.
            auto* geometryEditorAction = mainWindow.findChild<QAction*>(
                QStringLiteral("geometryEditorAction"));
            if (geometryEditorAction != nullptr) {
                necDeckAction->trigger();
                geometryEditorAction->trigger();
                application.processEvents();
                geometryInMainWindow = geometryEditorAction->isEnabled()
                    && geometryWorkspace->window() == &mainWindow
                    && split->isAncestorOf(geometryWorkspace)
                    && geometryWorkspace->isVisibleTo(&mainWindow)
                    && topLevelDialog(QStringLiteral("geometryEditorWindow")) == nullptr;
            }
        }
        // The Frequency row shows its page in the pane, inside the main window.
        if (auto* tree = mainWindow.findChild<QTreeWidget*>(QStringLiteral("modelTree"))) {
            mainWindow.show();
            application.processEvents();
            tree->setCurrentItem(tree->findItems(QStringLiteral("Frequency"), Qt::MatchExactly).value(0));
            application.processEvents();
            const auto* frequencyPage = mainWindow.findChild<QWidget*>(
                QStringLiteral("frequencyEditorPage"));
            const auto* pane = mainWindow.findChild<QWidget*>(QStringLiteral("propertiesPane"));
            // F5 and F7 stay window shortcuts that no field in the column keeps for itself.
            const auto leavesKey = [](QWidget* widget, Qt::Key key) {
                if (widget == nullptr) return false;
                QKeyEvent override(QEvent::ShortcutOverride, key, Qt::NoModifier);
                override.ignore();
                QApplication::sendEvent(widget, &override);
                return !override.isAccepted();
            };
            auto* paneField = frequencyPage == nullptr ? nullptr
                : frequencyPage->findChild<QDoubleSpinBox*>();
            QAction* runShortcut = nullptr;
            QAction* checkShortcut = nullptr;
            for (auto* action : mainWindow.findChildren<QAction*>()) {
                if (action->shortcut() == QKeySequence(Qt::Key_F5)) runShortcut = action;
                if (action->shortcut() == QKeySequence(Qt::Key_F7)) checkShortcut = action;
            }
            const auto functionKeysReachWindow = runShortcut != nullptr && checkShortcut != nullptr
                && runShortcut->shortcutContext() == Qt::WindowShortcut
                && checkShortcut->shortcutContext() == Qt::WindowShortcut
                && leavesKey(tree, Qt::Key_F5) && leavesKey(tree, Qt::Key_F7)
                && leavesKey(paneField, Qt::Key_F5) && leavesKey(paneField, Qt::Key_F7);
            setupWindowNavigation = frequencyPage != nullptr && pane != nullptr
                && frequencyPage->window() == &mainWindow && pane->isAncestorOf(frequencyPage)
                && frequencyPage->isVisible() && functionKeysReachWindow
                && topLevelDialog(QStringLiteral("analysisSetupWindow")) == nullptr;
        }
        // Optimize opens its own top-level window beside the main window, setup and results
        // side by side; a second Optimize raises the same window, closing it keeps the study,
        // its place is remembered, and closing the main window closes it.
        if (optimizationWorkspace != nullptr && optimizeModuleAction != nullptr) {
            QSettings{}.remove(QStringLiteral("optimizerWindow"));
            mainWindow.resize(1400, 900);
            mainWindow.show();
            optimizeModuleAction->setEnabled(true);
            optimizeModuleAction->trigger();
            application.processEvents();
            auto* window = optimizationWorkspace->window();
            auto* geometry = mainWindow.findChild<QWidget*>(QStringLiteral("geometryWorkspace"));
            auto* method = optimizationWorkspace->findChild<QComboBox*>(
                QStringLiteral("optimizationSearchMethod"));
            auto* stack = optimizationWorkspace->findChild<QSplitter*>(
                QStringLiteral("optimizationWorkspaceSplitter"));
            const auto windows = std::ranges::count_if(QApplication::topLevelWidgets(),
                [](const QWidget* widget) { return widget->objectName() == QStringLiteral("optimizerWindow"); });
            const auto ownWindow = window != &mainWindow && window->parentWidget() == nullptr
                && window->objectName() == QStringLiteral("optimizerWindow") && window->isVisible()
                && windows == 1 && geometry != nullptr && geometry->isVisible()
                && window->windowTitle().startsWith(QStringLiteral("Optimize · "))
                && mainWindow.findChild<QWidget*>(QStringLiteral("optimizationView")) == nullptr;
            window->resize(1120, 720);
            application.processEvents();
            const auto sideBySide = stack != nullptr && stack->orientation() == Qt::Horizontal;
            window->resize(520, 720);
            application.processEvents();
            const auto stacksNarrow = stack != nullptr && stack->orientation() == Qt::Vertical;
            // The offscreen screen is small; a size and place inside it come back as left.
            window->resize(640, 480);
            if (method != nullptr) method->setCurrentIndex(2);
            window->move(40, 30);
            application.processEvents();
            const auto placed = window->pos();
            window->close();
            application.processEvents();
            const auto closedHidden = !window->isVisible() && !QSettings{}.value(
                QStringLiteral("optimizerWindow/geometry")).toByteArray().isEmpty();
            optimizeModuleAction->trigger();
            optimizeModuleAction->trigger();
            application.processEvents();
            const auto keptState = window->isVisible() && optimizationWorkspace->window() == window
                && method != nullptr && method->currentIndex() == 2 && window->pos() == placed
                && window->size() == QSize(640, 480);
            mainWindow.close();
            application.processEvents();
            const auto closesWithMain = !window->isVisible();
            mainWindow.show();
            application.processEvents();
            optimizationWindowNavigation = ownWindow && sideBySide && stacksNarrow && closedHidden
                && keptState && closesWithMain;
            if (!optimizationWindowNavigation)
                qWarning() << "optimizer window" << ownWindow << windows << sideBySide << stacksNarrow
                           << closedHidden << keptState << placed << window->pos() << window->size()
                           << closesWithMain;
        }
        // Dialogs follow the workspace density when they are shown.
        {
            QDialog probe(&mainWindow);
            probe.show();
            application.processEvents();
            dialogDensityIsIncremental = !probe.property("workspaceDensityId").toString().isEmpty()
                && mainWindow.property("workspaceDensityId").toString()
                    == QStringLiteral("density-smoke-sentinel");
        }
        // So does the optimizer, a window of its own that is no dialog.
        {
            const auto savedDensity = QSettings{}.value(QStringLiteral("appearance/workspaceDensity"));
            QAction* spacious = nullptr;
            QAction* compact = nullptr;
            for (auto* found : mainWindow.findChildren<QAction*>()) {
                if (found->text() == QStringLiteral("&Spacious")) spacious = found;
                if (found->text() == QStringLiteral("&Compact")) compact = found;
            }
            const auto* optimizer = optimizerChild<QWidget>(QStringLiteral("optimizationWorkspace"));
            const auto* window = optimizer == nullptr ? nullptr : optimizer->window();
            auto optimizerFollows = false;
            if (spacious != nullptr && compact != nullptr && window != nullptr && window != &mainWindow) {
                QDialog openDialog(&mainWindow);
                openDialog.show();
                application.processEvents();
                // A layout's own spacing, scaled: 5/6 spacious, 1/3 compact.
                const QLayout* layout = nullptr;
                for (const auto* found : window->findChildren<QLayout*>()) {
                    const auto margins = found->property("workspaceDensityMargins").toList();
                    if (!margins.isEmpty() && margins.front().toInt() >= 6) { layout = found; break; }
                }
                const auto margin = [layout] { return layout == nullptr ? -1 : layout->contentsMargins().left(); };
                spacious->trigger();
                application.processEvents();
                const auto spaciousApplied = window->property("workspaceDensityId").toString()
                    == QStringLiteral("spacious");
                const auto spaciousMargin = margin();
                // Text size changes at once, not at the next start: 11 pt spacious, 9 pt compact,
                // in the main window, an open dialog and the optimizer.
                const auto spaciousFonts = QList{window->font().pointSize(), mainWindow.font().pointSize(),
                    openDialog.font().pointSize()};
                compact->trigger();
                application.processEvents();
                const auto compactFonts = QList{window->font().pointSize(), mainWindow.font().pointSize(),
                    openDialog.font().pointSize()};
                optimizerFollows = spaciousApplied
                    && window->property("workspaceDensityId").toString() == QStringLiteral("compact")
                    && margin() >= 0 && spaciousMargin > margin()
                    && spaciousFonts == QList{11, 11, 11} && compactFonts == QList{9, 9, 9};
                if (!optimizerFollows)
                    qWarning() << "optimizer density" << spaciousApplied << spaciousMargin
                               << window->property("workspaceDensityId") << margin() << spaciousFonts << compactFonts;
            }
            dialogDensityIsIncremental = dialogDensityIsIncremental && optimizerFollows;
            if (savedDensity.isValid()) QSettings{}.setValue(QStringLiteral("appearance/workspaceDensity"), savedDensity);
            else QSettings{}.remove(QStringLiteral("appearance/workspaceDensity"));
        }
        // Results live in the main window's right column: no result windows, no Result
        // Windows menu, one overlay control, and View › Results Column collapses the column.
        auto* split = mainWindow.findChild<QSplitter*>(QStringLiteral("workbenchSplit"));
        auto* resultsColumn = mainWindow.findChild<QWidget*>(QStringLiteral("resultsColumn"));
        if (toggleResultsColumn != nullptr && split != nullptr && resultsColumn != nullptr) {
            mainWindow.resize(1400, 900);
            mainWindow.show();
            application.processEvents();
            const auto* empty = resultsColumn->findChild<QLabel*>(
                QStringLiteral("resultsColumnEmpty"));
            const auto* thumbnail = resultsColumn->findChild<QWidget*>(
                QStringLiteral("swrThumbnail"));
            const auto columnShown = split->indexOf(resultsColumn) == 2
                && split->sizes().value(2) > 0 && toggleResultsColumn->isChecked()
                && empty != nullptr && empty->isVisible() && thumbnail != nullptr
                && !thumbnail->isVisible();
            toggleResultsColumn->trigger();
            application.processEvents();
            const auto columnCollapsed = split->sizes().value(2) == 0
                && resultWindowSettings.value(
                    QStringLiteral("mainWindow/v2/rightColumnCollapsed")).toBool();
            toggleResultsColumn->trigger();
            application.processEvents();
            resultsColumnNavigation = columnShown && columnCollapsed
                && split->sizes().value(2) >= resultsColumn->minimumSizeHint().width()
                && mainWindow.findChild<QMenu*>(QStringLiteral("resultWindowsMenu")) == nullptr
                && topLevelDialog(QStringLiteral("impedanceResultWindow")) == nullptr
                && topLevelDialog(QStringLiteral("currentsResultWindow")) == nullptr
                && topLevelDialog(QStringLiteral("radiationResultWindow")) == nullptr
                && overlays.size() == 1 && !overlays.front()->isChecked()
                && resultsWorkspace == nullptr;
        }
        // Run history and raw output open as tabs of the bottom panel inside the main
        // window; the panel starts collapsed, opens inside the window without resizing it,
        // and its View toggle collapses it again.
        if (bottomPanel != nullptr && toggleBottomPanel != nullptr && reviewRuns != nullptr
            && showRawOutput != nullptr) {
            const auto startedCollapsed = !toggleBottomPanel->isChecked();
            const auto windowSize = mainWindow.size();
            const auto collapsedHeight = bottomPanel->sizeHint().height();
            reviewRuns->trigger();
            application.processEvents();
            const auto* runsTable = bottomPanel->findChild<QTableWidget*>(
                QStringLiteral("analysisRunsTable"));
            const auto runsShown = runsTable != nullptr && runsTable->isVisibleTo(&mainWindow)
                && runsTable->window() == &mainWindow && toggleBottomPanel->isChecked()
                && bottomPanel->sizeHint().height() > collapsedHeight
                && mainWindow.size() == windowSize;
            showRawOutput->trigger();
            application.processEvents();
            const auto* rawOutput = bottomPanel->findChild<QPlainTextEdit*>(
                QStringLiteral("analysisRawOutput"));
            const auto rawOutputShown = rawOutput != nullptr && rawOutput->isVisibleTo(&mainWindow)
                && runsTable != nullptr && !runsTable->isVisibleTo(&mainWindow);
            toggleBottomPanel->trigger();
            application.processEvents();
            bottomPanelNavigation = startedCollapsed && runsShown && rawOutputShown
                && rawOutput != nullptr && !rawOutput->isVisibleTo(&mainWindow)
                && bottomPanel->sizeHint().height() == collapsedHeight
                && mainWindow.size() == windowSize
                && topLevelDialog(QStringLiteral("runHistoryWindow")) == nullptr
                && topLevelDialog(QStringLiteral("rawOutputWindow")) == nullptr;
        }
        // A parameter linked into a card field (as the optimizer does) can still be
        // deleted: confirming writes its current value back into the field.
        QPlainTextEdit* deckEditor = nullptr;
        QTableWidget* parameterTable = nullptr;
        QPushButton* deleteParameter = nullptr;
        for (auto* window : QApplication::topLevelWidgets()) {
            if (deckEditor == nullptr)
                deckEditor = window->findChild<QPlainTextEdit*>(QStringLiteral("necSourceEditor"));
            if (parameterTable == nullptr)
                parameterTable = window->findChild<QTableWidget*>(QStringLiteral("parameterTable"));
            if (deleteParameter == nullptr)
                deleteParameter = window->findChild<QPushButton*>(
                    QStringLiteral("deleteParameterButton"));
        }
        QAction* checkModelAction = nullptr;
        for (auto* action : mainWindow.findChildren<QAction*>())
            if (action->text() == QStringLiteral("&Check Model")) checkModelAction = action;
        if (deckEditor != nullptr && parameterTable != nullptr && deleteParameter != nullptr
            && checkModelAction != nullptr) {
            deckEditor->setPlainText(QStringLiteral(
                "SY wire_x1=5\nGW 1 11 -wire_x1 0 6 wire_x1 0 6 0.001\nGE 0\nEN\n"));
            checkModelAction->trigger();
            application.processEvents();
            parameterTable->selectRow(0);
                QTimer::singleShot(0, [] {
                if (auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget()))
                    box->button(QMessageBox::Yes)->click();
            });
            deleteParameter->click();
            application.processEvents();
                linkedParameterDeleted = deckEditor->toPlainText()
                == QStringLiteral("GW 1 11 -5 0 6 5 0 6 0.001\nGE 0\nEN\n");
            // Undo and Redo follow the shared source history whether the geometry view or
            // the NEC Deck is in the center.
            QAction* undo = nullptr;
            QAction* redo = nullptr;
            QAction* geometryEditor = nullptr;
            for (auto* action : mainWindow.findChildren<QAction*>()) {
                if (action->text().startsWith(QStringLiteral("&Undo"))) undo = action;
                if (action->text().startsWith(QStringLiteral("&Redo"))) redo = action;
                if (action->objectName() == QStringLiteral("geometryEditorAction"))
                    geometryEditor = action;
            }
            auto* modelModule = mainWindow.findChild<QAction*>(QStringLiteral("necDeckAction"));
            if (undo != nullptr && redo != nullptr && geometryEditor != nullptr
                && modelModule != nullptr) {
                geometryEditor->trigger();
                application.processEvents();
                const auto undoInGeometry = undo->isEnabled() && !redo->isEnabled();
                modelModule->trigger();
                application.processEvents();
                const auto undoInDeck = undo->isEnabled() && !redo->isEnabled();
                undo->trigger();
                application.processEvents();
                const auto redoInDeck = redo->isEnabled();
                geometryEditor->trigger();
                application.processEvents();
                undoFollowsFocusChanges = undoInGeometry && undoInDeck && redoInDeck
                    && redo->isEnabled() && redo->text() != QStringLiteral("&Redo")
                    && deckEditor->toPlainText().startsWith(QStringLiteral("SY wire_x1=5"));
            }
        }
    }
    resultWindowSettings.remove(QStringLiteral("resultsColumn"));
    resultWindowSettings.remove(QStringLiteral("ui/bottomPanel"));
    resultWindowSettings.sync();
    if (!consolidatedSetupNavigation)
        return NECWB_SMOKE_FAILURE("consolidated setup navigation");
    if (!linkedParameterDeleted)
        return NECWB_SMOKE_FAILURE("delete linked parameter");
    if (!resultsColumnNavigation)
        return NECWB_SMOKE_FAILURE("results column navigation");
    if (!bottomPanelNavigation)
        return NECWB_SMOKE_FAILURE("bottom panel navigation");
    if (!validationWindowNavigation)
        return NECWB_SMOKE_FAILURE("validation window navigation");
    if (!deckInCenter)
        return NECWB_SMOKE_FAILURE("NEC Deck in the center");
    if (!geometryInMainWindow)
        return NECWB_SMOKE_FAILURE("geometry editor in main window");
    if (!undoFollowsFocusChanges)
        return NECWB_SMOKE_FAILURE("undo follows focus between geometry and deck");
    if (!dialogDensityIsIncremental)
        return NECWB_SMOKE_FAILURE("dialogs and the optimizer window follow the workspace density");
    if (!setupWindowNavigation)
        return NECWB_SMOKE_FAILURE("setup window navigation");
    if (!optimizationWindowNavigation)
        return NECWB_SMOKE_FAILURE("optimization window navigation");
    return 0;
}

auto geometryPlanes(QApplication& application) -> int
{
    // The delta loop lies in XZ, so XZ opens in the big view; double-clicking XY's title swaps
    // it in, fitted, and edits keep it there until a model is opened again. The wire form
    // shows deck units (meters) with Geometry in feet, and Make Variable names W1_X1.
    NECWB_SMOKE_STEP();
    {
        QSettings planeSettings;
        const QStringList planeKeys{QStringLiteral("files/recentModels"),
            QStringLiteral("files/recentOpened"), QStringLiteral("files/reopenLastModel")};
        std::vector<QVariant> savedPlane;
        for (const auto& key : planeKeys) savedPlane.push_back(planeSettings.value(key));
        QTemporaryDir planeDirectory;
        const auto deltaPath = planeDirectory.filePath(QStringLiteral("delta.nec"));
        QFile delta(deltaPath);
        if (delta.open(QIODevice::WriteOnly)) {
            delta.write("CE\nGW 1,21,-1.87,0.,-1.87,1.87,0.,-1.87,.000814\n"
                "GW 2,21,1.87,0.,-1.87,1.87,0.,1.87,.000814\n"
                "GW 3,21,1.87,0.,1.87,-1.87,0.,1.87,.000814\n"
                "GW 4,21,-1.87,0.,1.87,-1.87,0.,-1.87,.000814\nGE 0\nFR 0,1,0,0,21.15\nEX 0,1,11,0,1,0\nEN\n");
        }
        delta.close();
        planeSettings.setValue(QStringLiteral("files/recentModels"), QStringList{deltaPath});
        necwb::ui::recentModels::setReopenAtStartup(true);
        necwb::ui::MainWindow window;
        window.resize(1400, 900);
        window.show();
        application.processEvents();
        window.reopenLastModel(false);
        application.processEvents();
        using Plane = necwb::geometry::ProjectionPlane;
        auto* planes = dynamic_cast<necwb::ui::GeometryPlanes*>(
            window.findChild<QSplitter*>(QStringLiteral("geometryPlanes")));
        auto* deck = window.findChild<QPlainTextEdit*>(QStringLiteral("necSourceEditor"));
        auto* tree = window.findChild<QTreeWidget*>(QStringLiteral("modelTree"));
        auto* undo = window.findChild<QAction*>(QStringLiteral("undoAction"));
        if (planes == nullptr || deck == nullptr || tree == nullptr || undo == nullptr)
            return NECWB_SMOKE_FAILURE("geometry planes controls");
        const auto widestFirst = planes->mainPlane() == Plane::XZ;
        QWidget* xyHeader = nullptr;
        for (auto* header : planes->findChildren<QWidget*>(QStringLiteral("geometryPaneHeader")))
            for (const auto* label : header->findChildren<QLabel*>())
                if (label->text() == QStringLiteral("XY Top")) xyHeader = header;
        if (xyHeader != nullptr) {
            QMouseEvent doubleClick(QEvent::MouseButtonDblClick, QPointF(5, 5),
                xyHeader->mapToGlobal(QPointF(5, 5)), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
            QApplication::sendEvent(xyHeader, &doubleClick);
        }
        application.processEvents();
        const auto fitted = [](necwb::ui::GeometryView* view) {
            const auto shown = view->grab().toImage();
            view->fitToView();
            return shown == view->grab().toImage();
        };
        const auto views = planes->views();
        const auto swapped = planes->mainPlane() == Plane::XY && fitted(views[0]) && fitted(views[1]);
        auto keptAfterEdit = false;

        // Units: Geometry in feet; the Wires table stays in the deck's meters.
        if (auto* units = window.findChild<QComboBox*>(QStringLiteral("geometryLengthUnit")))
            units->setCurrentIndex(units->findText(QStringLiteral("ft")));
        application.processEvents();
        const auto clickTree = [&](const QString& name) {
            auto* item = tree->findItems(name, Qt::MatchExactly | Qt::MatchRecursive).value(0);
            if (item != nullptr) {
                tree->setCurrentItem(item);
                emit tree->itemClicked(item, 0);
            }
            application.processEvents();
        };
        // A wire picked in the tree is its row in the Wires table.
        clickTree(QStringLiteral("Wire 1"));
        auto* wireCells = window.findChild<QTableWidget*>(QStringLiteral("wireCardTable"));
        const auto tableInDeckUnits = wireCells != nullptr && wireCells->isVisible()
            && wireCells->currentRow() == 0 && wireCells->item(0, 2)->text() == QStringLiteral("-1.87")
            && wireCells->horizontalHeaderItem(2)->text() == QStringLiteral("X1 m")
            && wireCells->horizontalHeaderItem(8)->text() == QStringLiteral("Radius m")
            && wireCells->toolTip().startsWith(
                QString::fromUtf8("Right-click a cell → Make Variable…, or type a name in the cell."));

        // Make Variable from the Wires table opens the Make Variable dialog, whose defaults
        // create a new variable for the value.
        const auto makeVariable = [&](QWidget* target, QPoint position, const QString& expected) {
            const auto deckBefore = deck->toPlainText();
            QString dialogTitle;
            QTimer::singleShot(50, [&dialogTitle] {
                auto* menu = qobject_cast<QMenu*>(QApplication::activePopupWidget());
                if (menu == nullptr) return;
                for (auto* action : menu->actions())
                    if (action->text() == QString::fromUtf8("Make Variable…")) {
                        QTimer::singleShot(100, [&dialogTitle] {
                            if (auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget())) {
                                dialogTitle = dialog->windowTitle();
                                dialog->accept();
                            }
                        });
                        menu->setActiveAction(action);
                        QTest::keyClick(menu, Qt::Key_Return);
                    }
            });
            emit target->customContextMenuRequested(position);
            QElapsedTimer made;
            made.start();
            while (deck->toPlainText() == deckBefore && made.elapsed() < 2000)
                application.processEvents(QEventLoop::AllEvents, 50);
            const auto written = dialogTitle == QStringLiteral("Make Variable")
                && deck->toPlainText().contains(expected);
            // Making a variable edits the same model, so the chosen main view stays.
            keptAfterEdit = planes->mainPlane() == Plane::XY;
            undo->trigger();
            application.processEvents();
            if (!written || deck->toPlainText() != deckBefore)
                qWarning() << "make variable" << dialogTitle << deck->toPlainText().left(120);
            return written && deck->toPlainText() == deckBefore;
        };
        const auto madeVariable = wireCells != nullptr && makeVariable(wireCells,
            wireCells->visualItemRect(wireCells->item(0, 2)).center(), QStringLiteral("SY gw_x1=1.87"));

        // Opening a model again picks its widest plane.
        deck->document()->setModified(false);
        auto* recentMenu = window.findChild<QMenu*>(QStringLiteral("recentModelsMenu"));
        QAction* reopenDelta = nullptr;
        for (auto* action : recentMenu != nullptr ? recentMenu->actions() : QList<QAction*>{})
            if (action->data().toString() == QFileInfo(deltaPath).absoluteFilePath()) reopenDelta = action;
        // Opening rebuilds the menu, so the action is triggered after the search.
        if (reopenDelta != nullptr) reopenDelta->trigger();
        application.processEvents();
        const auto choseAgain = planes->mainPlane() == Plane::XZ;
        // Units stays on the geometry toolbar at 1280 px with the left column at its width;
        // narrower, an item that overflows takes its label with it.
        auto* toolbar = window.findChild<QToolBar*>(QStringLiteral("geometryToolbar"));
        auto* unitsItem = window.findChild<QWidget*>(QStringLiteral("geometryUnitsItem"));
        const auto onToolbar = [toolbar](QWidget* item) {
            return item->isVisible() && toolbar->rect().contains(QRect(item->mapTo(toolbar, QPoint(0, 0)), item->size()));
        };
        const auto noStrandedLabel = [toolbar] {
            for (auto* label : toolbar->findChildren<QLabel*>()) {
                if (!label->isVisible()) continue;
                for (auto* sibling : label->parentWidget()->findChildren<QWidget*>(Qt::FindDirectChildrenOnly))
                    if (sibling != label && !sibling->isVisible()) return false;
                if (label->parentWidget() == toolbar) return false;
            }
            return true;
        };
        window.resize(1280, 900);
        application.processEvents();
        const auto unitsAt1280 = toolbar != nullptr && unitsItem != nullptr && onToolbar(unitsItem)
            && noStrandedLabel();
        window.resize(window.minimumSizeHint().width(), 900);
        application.processEvents();
        const auto narrowKeepsLabels = toolbar != nullptr && noStrandedLabel();
        // What overflows is in the ›› menu as working controls, kept in step with the toolbar's.
        // The toolbar is narrowed to its minimum, Snap and ››, so Units overflows whatever the
        // fonts; at the window's minimum it may still fit.
        toolbar->setMaximumWidth(toolbar->minimumSizeHint().width());
        application.processEvents();
        const auto inOverflow = [&](const std::function<void(QMenu*)>& use) {
            auto* extension = toolbar->findChild<QToolButton*>(QStringLiteral("qt_toolbar_ext_button"));
            if (extension == nullptr || !extension->isVisible() || extension->menu() == nullptr)
                return false;
            auto opened = false;
            QTimer::singleShot(50, [&] {
                auto* menu = extension->menu();
                opened = menu->isVisible();
                if (opened) use(menu);
                menu->close();
            });
            extension->click();
            application.processEvents();
            return opened;
        };
        const auto overflowCopy = [](QMenu* menu, const QString& name) -> QWidget* {
            auto* copy = menu->findChild<QWidget*>(name + QStringLiteral("Overflow"));
            return copy != nullptr && copy->isVisible() ? copy : nullptr;
        };
        auto* mainUnits = window.findChild<QComboBox*>(QStringLiteral("geometryLengthUnit"));
        auto* mainSpacing = window.findChild<QDoubleSpinBox*>(QStringLiteral("geometrySnapSpacing"));
        auto unitsInMenu = false;
        const auto openedNarrow = inOverflow([&](QMenu* menu) {
            auto* units = qobject_cast<QComboBox*>(overflowCopy(menu, QStringLiteral("geometryLengthUnit")));
            unitsInMenu = units != nullptr && units->currentText() == QStringLiteral("ft")
                && overflowCopy(menu, QStringLiteral("geometryUnitsItem")) != nullptr
                && !unitsItem->isVisible();
            if (units != nullptr) units->setCurrentIndex(units->findText(QStringLiteral("cm")));
        });
        const auto overflowUnitApplied = mainUnits->currentText() == QStringLiteral("cm")
            && mainSpacing->suffix() == QStringLiteral(" cm");
        // A change on the toolbar shows in the menu's copy. Snap, the first item, stays on the
        // toolbar however narrow it is.
        mainUnits->setCurrentIndex(mainUnits->findText(QStringLiteral("ft")));
        application.processEvents();
        auto toolbarUnitShown = false;
        const auto openedAgain = inOverflow([&](QMenu* menu) {
            auto* units = qobject_cast<QComboBox*>(overflowCopy(menu, QStringLiteral("geometryLengthUnit")));
            toolbarUnitShown = units != nullptr && units->currentText() == QStringLiteral("ft");
        });
        toolbar->setMaximumWidth(80);
        application.processEvents();
        const auto snapStays = mainSpacing->isVisible()
            && window.findChild<QToolButton*>(QStringLiteral("geometrySnapButton"))->isVisible();
        toolbar->setMaximumWidth(QWIDGETSIZE_MAX);
        const auto overflowWorks = openedNarrow && unitsInMenu && overflowUnitApplied
            && openedAgain && toolbarUnitShown && snapStays;
        if (!unitsAt1280 || !narrowKeepsLabels || !overflowWorks)
            qWarning() << "units toolbar" << unitsAt1280 << narrowKeepsLabels << window.width()
                       << (toolbar ? toolbar->width() : -1) << openedNarrow << unitsInMenu
                       << overflowUnitApplied << openedAgain << toolbarUnitShown << snapStays;
        window.resize(1400, 900);
        application.processEvents();

        // Top, Front, Side, 3D and Fit bring the geometry forward from the Deck and the full
        // results view, keeping the 2D or 3D page.
        auto* layout = dynamic_cast<necwb::ui::WorkbenchLayout*>(window.centralWidget());
        auto* workspace = window.findChild<QWidget*>(QStringLiteral("geometryWorkspace"));
        auto* geometryPage = qobject_cast<necwb::ui::GeometryWorkspace*>(workspace);
        const auto trigger = [&](const char* name) {
            if (auto* action = window.findChild<QAction*>(QString::fromLatin1(name))) action->trigger();
            application.processEvents();
        };
        const auto shows = [&](int page) {
            return workspace->isVisible() && geometryPage->page() == page;
        };
        using Page = necwb::ui::GeometryWorkspace::Page;
        trigger("necDeckAction");
        const auto deckShown = !workspace->isVisible();
        trigger("geometry3DView");
        const auto threeDFromDeck = deckShown && shows(Page::ThreeD);
        trigger("necDeckAction");
        trigger("geometryFit");
        const auto fitFromDeckKeeps3D = shows(Page::ThreeD);
        auto* fullView = window.findChild<QWidget*>(QStringLiteral("resultFullView"));
        layout->showView(fullView);
        application.processEvents();
        const auto fullShown = layout->isShown(fullView) && !workspace->isVisible();
        trigger("geometryFrontView");
        const auto frontFromFull = fullShown && shows(Page::Planes)
            && planes->mainPlane() == Plane::XZ;
        layout->showView(fullView);
        application.processEvents();
        trigger("geometryFit");
        const auto fitFromFullKeepsPlanes = shows(Page::Planes) && planes->mainPlane() == Plane::XZ;
        trigger("necDeckAction");
        trigger("geometrySideView");
        const auto sideFromDeck = shows(Page::Planes) && planes->mainPlane() == Plane::YZ;
        const auto broughtForward = threeDFromDeck && fitFromDeckKeeps3D && frontFromFull
            && fitFromFullKeepsPlanes && sideFromDeck;
        if (!broughtForward)
            qWarning() << "view actions bring geometry forward" << deckShown << threeDFromDeck
                       << fitFromDeckKeeps3D << fullShown << frontFromFull
                       << fitFromFullKeepsPlanes << sideFromDeck;
        for (std::size_t index = 0; index < planeKeys.size(); ++index) {
            if (savedPlane[index].isValid()) planeSettings.setValue(planeKeys[index], savedPlane[index]);
            else planeSettings.remove(planeKeys[index]);
        }
        if (!widestFirst || !swapped || !keptAfterEdit || !tableInDeckUnits
            || !madeVariable || !choseAgain || !unitsAt1280 || !narrowKeepsLabels
            || !overflowWorks || !broughtForward) {
            qWarning() << "planes/units/variables" << widestFirst << swapped << keptAfterEdit
                       << tableInDeckUnits
                       << (wireCells ? wireCells->horizontalHeaderItem(2)->text() : QString{})
                       << madeVariable << choseAgain;
            return NECWB_SMOKE_FAILURE("geometry planes, deck units and Make Variable");
        }
    }
    return 0;
}

auto geometryViews(QApplication& application) -> int
{
    // The geometry views: nothing drawn over a plane but the model, distinct axis labels on a
    // plane that sees the model end-on, and wires coloured by the Currents view's values.
    NECWB_SMOKE_STEP();
    {
        QSettings{}.setValue(QStringLiteral("geometry/showCurrents"), true);
        necwb::model::AntennaModel pair;
        pair.addWire({1, {-2.0, 0.0, 0.0}, {2.0, 0.0, 0.0}, 4, 0.001, 1});
        pair.addWire({2, {-2.0, 1.5, 0.0}, {2.0, 1.5, 0.0}, 4, 0.001, 2});
        QWidget host;
        auto* hostLayout = new QHBoxLayout(&host);
        auto* workspace = new necwb::ui::GeometryWorkspace(&host);
        hostLayout->addWidget(workspace);
        host.resize(1100, 760);
        host.show();
        application.processEvents();
        for (auto* view : workspace->views()) view->setModel(pair);
        application.processEvents();
        auto* xy = workspace->planes()->views()[0];
        auto* xz = workspace->planes()->views()[1];

        // No widget over any view: the title and info lines sit above and below it.
        const auto clearOver = [&] {
            for (auto* view : workspace->views()) {
                if (!view->isVisible()) continue;
                const QRect area(view->mapToGlobal(QPoint(0, 0)), view->size());
                for (auto* other : workspace->findChildren<QWidget*>()) {
                    if (!other->isVisible() || other == view || other->isAncestorOf(view)) continue;
                    // A splitter handle is between the panes, though rounding at a fractional
                    // pixel ratio can make it touch one.
                    if (qobject_cast<QSplitterHandle*>(other) != nullptr) continue;
                    if (QRect(other->mapToGlobal(QPoint(0, 0)), other->size()).intersects(area))
                        return false;
                }
            }
            return true;
        };
        auto* xyInfo = workspace->planes()->panes()[0]->info();
        const auto infoUnder = xyInfo->isVisible()
            && xyInfo->mapTo(workspace, QPoint(0, 0)).y() >= xy->mapTo(workspace, QPoint(0, xy->height())).y()
            && xyInfo->text().contains(QStringLiteral("2 wires"))
            && xyInfo->text().contains(QStringLiteral("Grid"));
        auto* to3D = workspace->findChild<QAction*>(QStringLiteral("geometry3DView"));
        auto* toFront = workspace->findChild<QAction*>(QStringLiteral("geometryFrontView"));
        auto* toTop = workspace->findChild<QAction*>(QStringLiteral("geometryTopView"));
        const auto planesClear = clearOver();
        to3D->trigger();
        application.processEvents();
        const auto clear3D = workspace->page() == necwb::ui::GeometryWorkspace::ThreeD
            && workspace->view3D()->isVisible() && clearOver();
        toFront->trigger();
        application.processEvents();
        const auto frontMain = workspace->page() == necwb::ui::GeometryWorkspace::Planes
            && workspace->planes()->mainPlane() == necwb::geometry::ProjectionPlane::XZ
            && toFront->isChecked();
        toTop->trigger();
        application.processEvents();

        // Fit fits every plane on screen, not only the big one.
        auto* fit = workspace->findChild<QAction*>(QStringLiteral("geometryFit"));
        const auto unfit = [&](necwb::ui::GeometryView* view) {
            QWheelEvent wheel(QPointF(50, 50), view->mapToGlobal(QPointF(50, 50)), {}, {0, 240},
                Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
            QApplication::sendEvent(view, &wheel);
        };
        const auto shownImages = [&] {
            std::vector<QImage> images;
            for (auto* view : workspace->planes()->views()) images.push_back(view->grab().toImage());
            return images;
        };
        const auto fitted = shownImages();
        for (auto* view : workspace->planes()->views()) unfit(view);
        application.processEvents();
        const auto zoomed = shownImages();
        fit->trigger();
        application.processEvents();
        const auto refitted = shownImages();
        auto fitsAll = true;
        for (std::size_t index = 0; index < fitted.size(); ++index)
            fitsAll = fitsAll && zoomed[index] != fitted[index] && refitted[index] == fitted[index];

        // A wire along Y seen from the front is a point: XZ keeps the model's scale and its
        // labels stay distinct and plain.
        necwb::model::AntennaModel alongY;
        alongY.addWire({1, {10.0, -2.0, 0.0}, {10.0, 2.0, 0.0}, 9, 0.001, 1});
        for (auto* view : workspace->views()) view->setModel(alongY);
        application.processEvents();
        const auto distinctLabels = [](const QStringList& labels) {
            auto unique = labels;
            unique.removeDuplicates();
            return labels.size() >= 2 && unique.size() == labels.size()
                && std::ranges::none_of(labels, [](const QString& label) {
                       return label.contains(QLatin1Char('e'));
                   });
        };
        const auto flatLabels = distinctLabels(xz->tickLabels(Qt::Horizontal))
            && distinctLabels(xz->tickLabels(Qt::Vertical))
            && xz->infoText().contains(QStringLiteral("end-on"));
        if (!flatLabels) qWarning() << "flat labels" << xz->tickLabels(Qt::Horizontal) << xz->tickLabels(Qt::Vertical) << xz->infoText();
        for (auto* view : workspace->views()) view->setModel(pair);
        application.processEvents();

        // Currents: the run's values at the column's frequency, as the Currents view shows them.
        necwb::analysis::AnalysisResult run;
        const auto current = [](double frequency, int tag, int segment, double magnitude) {
            return necwb::analysis::SegmentCurrentResult{.frequencyMHz = frequency,
                .segment = segment, .wireTag = tag, .current = {magnitude, 0.0},
                .magnitude = magnitude, .phaseDegrees = 0.0};
        };
        const std::array low{0.25, 0.5, 1.0, 0.75};
        const std::array high{1.0, 0.125, 0.25, 0.5};
        for (auto segment = 1; segment <= 4; ++segment) {
            run.currents.push_back(current(14.0, 1, segment, low[segment - 1]));
            run.currents.push_back(current(14.0, 2, segment, 0.05));
            run.currents.push_back(current(14.2, 1, segment, high[segment - 1]));
            run.currents.push_back(current(14.2, 2, segment, 0.05));
        }
        // A frequency printed twice with a last-digit difference is one frequency, as it is
        // for the results column (nearlyEqual), not two.
        auto nearlySame = run;
        nearlySame.currents.push_back(current(14.0 * (1.0 + 1.0e-12), 1, 1, 0.25));
        const auto nearlySameData = necwb::ui::ResultData::make(nearlySame);
        necwb::ui::CurrentDistributionView nearlySameView;
        nearlySameView.setResults(nearlySameData, QStringLiteral("nearly-same"));
        const auto* nearlySameChoice = nearlySameView.findChild<QComboBox*>();
        const auto currentFrequenciesTolerant = nearlySameData->currentFrequencies() == std::vector{14.0, 14.2}
            && nearlySameChoice != nullptr && nearlySameChoice->count() == 2;
        if (!currentFrequenciesTolerant)
            qWarning() << "current frequencies" << nearlySameData->currentFrequencies().size()
                       << (nearlySameChoice == nullptr ? -1 : nearlySameChoice->count());
        necwb::ui::ResultsController results(&host);
        results.setColumnChangedCallback([workspace](const necwb::ui::ResultState& state, bool stale) {
            workspace->setResults(state, stale);
        });
        auto* currentsAction = workspace->currentsAction();
        const auto offWithoutResults = !currentsAction->isEnabled() && !xy->showsCurrents();
        const auto data = necwb::ui::ResultData::make(run);
        results.setResults(data, QStringLiteral("currents-run"), pair);
        results.setFrequency(14.0);
        application.processEvents();
        const auto near = [](const QColor& a, const QColor& b) {
            return std::abs(a.red() - b.red()) <= 10 && std::abs(a.green() - b.green()) <= 10
                && std::abs(a.blue() - b.blue()) <= 10;
        };
        // The device pixel holding a point of the view: grab() is at the screen's pixel ratio,
        // and the pixel that contains the point lies wholly inside a stroke centred on it, so it
        // is not an antialiased edge.
        const auto pixelAt = [](const QImage& image, QPointF point) {
            const auto ratio = image.devicePixelRatio();
            return image.pixelColor(QPoint(static_cast<int>(std::floor(point.x() * ratio)),
                static_cast<int>(std::floor(point.y() * ratio))));
        };
        // The colour of each wire 1 segment at its middle, against the Currents view's table.
        const auto matchesCurrentsView = [&](double frequency) {
            necwb::ui::CurrentDistributionView currentsView;
            currentsView.setModel(pair);
            currentsView.setResults(data, QStringLiteral("currents-run"));
            currentsView.setSelectedFrequency(frequency);
            auto* table = currentsView.findChild<QTableWidget*>();
            auto largest = 0.0;
            for (auto row = 0; row < table->rowCount(); ++row)
                largest = std::max(largest, table->item(row, 3)->text().toDouble());
            const auto image = xy->grab().toImage();
            auto matched = 0;
            for (auto row = 0; row < table->rowCount(); ++row) {
                if (table->item(row, 0)->text() != QStringLiteral("1")) continue;
                const auto segment = table->item(row, 1)->text().toInt();
                const auto endpoints = necwb::model::wireSegmentEndpoints(*pair.wireByTag(1), segment);
                const auto middle = xy->screenPoint({(endpoints->first.x + endpoints->second.x) / 2.0,
                    0.0, 0.0});
                const auto expected = necwb::ui::currentColor(table->item(row, 3)->text().toDouble(), largest);
                if (near(pixelAt(image, middle), expected)) ++matched;
                else qWarning() << "segment" << segment << pixelAt(image, middle) << expected;
            }
            return matched == 4;
        };
        const auto colouredLow = currentsAction->isEnabled() && currentsAction->isChecked()
            && xy->showsCurrents() && matchesCurrentsView(14.0)
            && workspace->planes()->panes()[0]->colorScale()->isVisible()
            && workspace->planes()->panes()[0]->colorScale()->maximumText() == QStringLiteral("1.000 A")
            && xyInfo->text().contains(QStringLiteral("14.000 MHz"));
        const auto firstSegment = xy->screenPoint({-1.5, 0.0, 0.0});
        const auto lowColour = pixelAt(xy->grab().toImage(), firstSegment);
        results.setFrequency(14.2);
        application.processEvents();
        const auto followsFrequency = matchesCurrentsView(14.2)
            && !near(pixelAt(xy->grab().toImage(), firstSegment), lowColour);

        // The selected wire keeps an outline that does not rely on hue and hides none of its
        // current colours: wire 2's weak current is the darkest blue of the scale, and with
        // wire 2 selected each of its segments still shows that colour, inside a light ring and
        // a rim in the text colour. The same in 3D, and with a dark palette.
        const auto weakColour = necwb::ui::currentColor(0.05, 1.0);
        using Interaction = necwb::ui::GeometryInteractionView;
        // Checks the four segment middles of wire 2, then the ring and the rim beside the
        // second, across the stroke; `screenOf` places a model point in the view.
        const auto haloKeepsColours = [&](QWidget* view, const auto& screenOf, double strokeWidth) {
            const auto image = view->grab().toImage();
            auto ok = true;
            for (auto segment = 1; segment <= 4; ++segment) {
                const auto x = -2.0 + (segment - 0.5);
                const auto colour = pixelAt(image, screenOf(necwb::model::Point3D{x, 1.5, 0.0}));
                if (!near(colour, weakColour)) {
                    qWarning() << "selected segment" << segment << colour << "not" << weakColour;
                    ok = false;
                }
            }
            const auto middle = screenOf(necwb::model::Point3D{-0.5, 1.5, 0.0});
            const auto along = screenOf(necwb::model::Point3D{0.5, 1.5, 0.0}) - middle;
            const auto length = std::hypot(along.x(), along.y());
            const QPointF across(-along.y() / length, along.x() / length);
            const auto half = strokeWidth / 2.0;
            const auto ring = pixelAt(image, middle + across * (half + Interaction::SelectionRing / 2.0));
            const auto rim = pixelAt(image,
                middle + across * (half + Interaction::SelectionRing + Interaction::SelectionRim / 2.0));
            if (!near(ring, Qt::white) || !near(rim, view->palette().color(QPalette::Text))) {
                qWarning() << "selection ring" << ring << "rim" << rim << "text" << view->palette().color(QPalette::Text);
                ok = false;
            }
            return ok;
        };
        const auto onXY = [&](const necwb::model::Point3D& point) { return xy->screenPoint(point); };
        const auto unselected = xy->grab().toImage();
        for (auto* view : workspace->views()) view->selectWire(2);
        application.processEvents();
        const auto selected2D = xy->grab().toImage() != unselected && haloKeepsColours(xy, onXY, 5.0)
            && matchesCurrentsView(14.2);
        // A dark theme: the rim is then light too.
        const auto lightPalette = xy->palette();
        auto darkPalette = lightPalette;
        darkPalette.setColor(QPalette::Base, QColor(30, 30, 30));
        darkPalette.setColor(QPalette::Window, QColor(45, 45, 45));
        darkPalette.setColor(QPalette::Text, QColor(230, 230, 230));
        darkPalette.setColor(QPalette::Mid, QColor(90, 90, 90));
        xy->setPalette(darkPalette);
        application.processEvents();
        const auto selectedDark = haloKeepsColours(xy, onXY, 5.0);
        xy->setPalette(lightPalette);
        to3D->trigger();
        application.processEvents();
        auto* view3D = workspace->view3D();
        const auto selected3D = view3D->showsCurrents()
            && haloKeepsColours(view3D, [&](const necwb::model::Point3D& point) { return view3D->screenPoint(point); }, 5.5);
        toTop->trigger();
        application.processEvents();
        const auto selectionShows = selected2D && selectedDark && selected3D;
        if (!selectionShows) qWarning() << "selection halo" << selected2D << selectedDark << selected3D;
        for (auto* view : workspace->views()) view->selectWire(-1);

        // Stale results: plain wires, and the info line says why.
        results.setStale(true);
        application.processEvents();
        const auto stalePlain = !xy->showsCurrents() && !workspace->view3D()->showsCurrents()
            && near(pixelAt(xy->grab().toImage(), firstSegment), QColor(40, 105, 170))
            && xyInfo->text().contains(QStringLiteral("out of date"))
            && !workspace->planes()->panes()[0]->colorScale()->isVisible();
        // A live solve brings currents back at its frequency.
        necwb::analysis::AnalysisResult livePoint;
        for (auto segment = 1; segment <= 4; ++segment)
            livePoint.currents.push_back(current(14.1, 1, segment, 0.5));
        results.setLivePoint(livePoint, 14.1);
        results.setFrequency(14.1);
        application.processEvents();
        const auto liveShown = xy->showsCurrents() && xyInfo->text().contains(QStringLiteral("14.100"));
        // Turning Currents off is remembered.
        currentsAction->setChecked(false);
        application.processEvents();
        const auto offRemembered = !xy->showsCurrents()
            && !QSettings{}.value(QStringLiteral("geometry/showCurrents")).toBool();
        currentsAction->setChecked(true);
        if (!infoUnder || !planesClear || !clear3D || !frontMain || !fitsAll || !flatLabels
            || !offWithoutResults || !currentFrequenciesTolerant || !colouredLow || !followsFrequency
            || !selectionShows || !stalePlain || !liveShown || !offRemembered) {
            qWarning() << "geometry extras" << infoUnder << planesClear << clear3D << frontMain
                       << fitsAll << flatLabels << offWithoutResults << currentFrequenciesTolerant << colouredLow
                       << followsFrequency << selectionShows << stalePlain << liveShown
                       << offRemembered << xyInfo->text();
            return NECWB_SMOKE_FAILURE("geometry info lines, view buttons, labels and currents");
        }
    }
    return 0;
}

auto smallPlaneInfoLines(QApplication& application) -> int
{
    // The small planes' info lines keep their notes. A narrow line drops the cursor, then snap,
    // then grid, then the counts, before a note is cut, and the tooltip keeps the whole line.
    // At the first-start size on a 1920×1080 screen (85% of its 1920×1040 working area), the
    // small plane that sees the model end-on shows "seen end-on" and the currents note in full:
    // a wire along X (seen end-on in YZ Side), then one along Y (in XZ Front).
    NECWB_SMOKE_STEP();
    {
        using necwb::ui::InfoPart;
        const std::vector<InfoPart> sample{{QStringLiteral("seen end-on")},
            {QStringLiteral("Currents out of date: run again")},
            {QStringLiteral("1 wire · 11 segments"), InfoPart::Counts}, {QStringLiteral("Grid 1 m"), InfoPart::Grid},
            {QStringLiteral("Snap 0.1 m"), InfoPart::Snap}, {QStringLiteral("X 1 m  Y 2 m"), InfoPart::Cursor}};
        const QFontMetrics metrics(QApplication::font());
        const auto widthOf = [&](std::initializer_list<int> kept) {
            std::vector<InfoPart> parts;
            for (const auto index : kept) parts.push_back(sample[static_cast<std::size_t>(index)]);
            return metrics.horizontalAdvance(necwb::ui::joinInfoParts(parts));
        };
        const auto fits = [&](int width) { return necwb::ui::fitInfoParts(sample, metrics, width); };
        const auto line = [&](std::initializer_list<int> kept) {
            std::vector<InfoPart> parts;
            for (const auto index : kept) parts.push_back(sample[static_cast<std::size_t>(index)]);
            return QStringList{necwb::ui::joinInfoParts(parts)};
        };
        const auto tooNarrow = fits(widthOf({0, 1}) - 1);
        const auto dropOrder = fits(widthOf({0, 1, 2, 3, 4, 5})) == line({0, 1, 2, 3, 4, 5})
            && fits(widthOf({0, 1, 2, 3, 4})) == line({0, 1, 2, 3, 4})
            && fits(widthOf({0, 1, 2, 3})) == line({0, 1, 2, 3})
            && fits(widthOf({0, 1, 2})) == line({0, 1, 2})
            && fits(widthOf({0, 1})) == line({0, 1})
            && tooNarrow == QStringList({sample[0].text, sample[1].text})
            && fits(widthOf({0}) - 1).size() == 2 && fits(widthOf({0}) - 1).front().endsWith(QStringLiteral("…"));
        if (!dropOrder) qWarning() << "info line drop order" << fits(widthOf({0, 1, 2})) << tooNarrow;

        QSettings infoSettings;
        const QStringList infoKeys{QStringLiteral("files/recentModels"),
            QStringLiteral("files/recentOpened"), QStringLiteral("files/reopenLastModel")};
        std::vector<QVariant> savedInfo;
        for (const auto& key : infoKeys) savedInfo.push_back(infoSettings.value(key));
        QTemporaryDir infoDirectory;
        const auto endOnShown = [&](const char* name, const QByteArray& wire,
                                    necwb::geometry::ProjectionPlane endOn) {
            const auto path = infoDirectory.filePath(QString::fromLatin1(name));
            QFile deck(path);
            if (!deck.open(QIODevice::WriteOnly)) return false;
            deck.write("CE\n" + wire + "\nGE 0\nEX 0 1 6 0 1 0\nFR 0 1 0 0 14.2 0\nEN\n");
            deck.close();
            infoSettings.setValue(QStringLiteral("files/recentModels"), QStringList{path});
            necwb::ui::recentModels::setReopenAtStartup(true);
            necwb::ui::MainWindow window;
            window.resize(1632, 884);
            window.show();
            application.processEvents();
            window.reopenLastModel(false);
            application.processEvents();
            auto* planes = dynamic_cast<necwb::ui::GeometryPlanes*>(
                window.findChild<QSplitter*>(QStringLiteral("geometryPlanes")));
            if (planes == nullptr) return false;
            const auto index = static_cast<std::size_t>(endOn == necwb::geometry::ProjectionPlane::XZ ? 1 : 2);
            auto* pane = planes->panes()[index];
            auto* view = planes->views()[index];
            // Stale currents, as after an edit since the last run.
            view->setCurrents(nullptr, QStringLiteral("Currents out of date: run again"));
            application.processEvents();
            auto* line = pane->info();
            const auto shown = line->shownText();
            const auto ok = planes->widget(0) != pane && pane->isVisible()
                && shown.contains(QStringLiteral("seen end-on"))
                && shown.contains(QStringLiteral("Currents out of date: run again"))
                && shown.startsWith(QStringLiteral("seen end-on")) && line->toolTip() == view->infoText()
                && line->toolTip().contains(QStringLiteral("Snap"));
            if (!ok) qWarning() << "small plane info line" << name << line->width() << shown << line->toolTip();
            return ok;
        };
        const auto alongX = endOnShown("along-x.nec", "GW 1 11 -5 0 10 5 0 10 0.001",
            necwb::geometry::ProjectionPlane::YZ);
        const auto alongY = endOnShown("along-y.nec", "GW 1 11 0 -5 10 0 5 10 0.001",
            necwb::geometry::ProjectionPlane::XZ);
        for (std::size_t index = 0; index < infoKeys.size(); ++index) {
            if (savedInfo[index].isValid()) infoSettings.setValue(infoKeys[index], savedInfo[index]);
            else infoSettings.remove(infoKeys[index]);
        }
        if (!dropOrder || !alongX || !alongY) {
            qWarning() << "small plane info lines" << dropOrder << alongX << alongY;
            return NECWB_SMOKE_FAILURE("small plane info lines keep their notes");
        }
    }
    return 0;
}

auto openModelLayout(QApplication& application) -> int
{
    QSettings resultWindowSettings;
    // Opening an existing model shows it in the main window without raising the NEC Deck
    // window, the left column stops at its maximum width, and at its minimum size the window
    // still has room to open the bottom panel.
    auto openModelKeepsDeckClosed = false;
    auto leftColumnCappedAtContent = false;
    auto bottomPanelOpensAtMinimumSize = false;
    NECWB_SMOKE_STEP();
    {
        const auto savedRecentModels = resultWindowSettings.value(
            QStringLiteral("files/recentModels"));
        QTemporaryDir modelDirectory;
        const auto modelPath = modelDirectory.filePath(QStringLiteral("open-smoke.nec"));
        QFile modelFile(modelPath);
        if (modelDirectory.isValid() && modelFile.open(QIODevice::WriteOnly | QIODevice::Text)) {
            modelFile.write("GW 1 11 -5 0 6 5 0 6 0.001\nGE 0\nEN\n");
            modelFile.close();
            resultWindowSettings.setValue(QStringLiteral("files/recentModels"),
                QStringList{modelPath});
            resultWindowSettings.sync();
            necwb::ui::MainWindow mainWindow;
            mainWindow.resize(1400, 900);
            mainWindow.show();
            application.processEvents();
            auto* recentModelsMenu = mainWindow.findChild<QMenu*>(
                QStringLiteral("recentModelsMenu"));
            QAction* openRecent = nullptr;
            for (auto* action : recentModelsMenu != nullptr ? recentModelsMenu->actions()
                                                            : QList<QAction*>{}) {
                if (action->data().toString() == modelPath) openRecent = action;
            }
            auto* split = mainWindow.findChild<QSplitter*>(QStringLiteral("workbenchSplit"));
            auto* leftColumn = mainWindow.findChild<QWidget*>(QStringLiteral("modelColumn"));
            if (openRecent != nullptr && split != nullptr && leftColumn != nullptr) {
                openRecent->trigger();
                application.processEvents();
                const auto* modelEditorWindow = topLevelDialog(
                    QStringLiteral("modelEditorWindow"));
                openModelKeepsDeckClosed = split->isVisible()
                    && (modelEditorWindow == nullptr || !modelEditorWindow->isVisible());
                // Drag the split handle far to the right.
                auto* handle = split->handle(1);
                const QPointF grab(handle->width() / 2.0, handle->height() / 2.0);
                const QPointF dragTo(grab.x() + 800, grab.y());
                QMouseEvent press(QEvent::MouseButtonPress, grab, handle->mapToGlobal(grab),
                    Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
                QMouseEvent move(QEvent::MouseMove, dragTo, handle->mapToGlobal(dragTo),
                    Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
                QMouseEvent release(QEvent::MouseButtonRelease, dragTo,
                    handle->mapToGlobal(dragTo), Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
                QApplication::sendEvent(handle, &press);
                QApplication::sendEvent(handle, &move);
                QApplication::sendEvent(handle, &release);
                application.processEvents();
                leftColumnCappedAtContent = leftColumn->maximumWidth() < QWIDGETSIZE_MAX
                    && split->sizes().value(0) == leftColumn->maximumWidth()
                    && leftColumn->width() == leftColumn->maximumWidth();
                auto* toggleBottomPanel = mainWindow.findChild<QAction*>(
                    QStringLiteral("toggleBottomPanelAction"));
                if (toggleBottomPanel != nullptr && !toggleBottomPanel->isChecked()) {
                    mainWindow.resize(mainWindow.minimumSizeHint());
                    application.processEvents();
                    const auto minimumSize = mainWindow.size();
                    toggleBottomPanel->trigger();
                    application.processEvents();
                    bottomPanelOpensAtMinimumSize = toggleBottomPanel->isChecked()
                        && mainWindow.size() == minimumSize;
                }
            }
            mainWindow.close();
        }
        resultWindowSettings.setValue(QStringLiteral("files/recentModels"), savedRecentModels);
        resultWindowSettings.remove(QStringLiteral("mainWindow/v2"));
        resultWindowSettings.remove(QStringLiteral("ui/bottomPanel"));
        resultWindowSettings.sync();
    }
    if (!openModelKeepsDeckClosed)
        return NECWB_SMOKE_FAILURE("open model keeps NEC Deck closed");
    if (!leftColumnCappedAtContent)
        return NECWB_SMOKE_FAILURE("left column capped at control panel width");
    if (!bottomPanelOpensAtMinimumSize)
        return NECWB_SMOKE_FAILURE("bottom panel opens at minimum window size");
    return 0;
}

auto smallViewLabels(QApplication& /*application*/) -> int
{
    // In small side views of a yagi, the wire and EX labels are drawn whole inside the view,
    // clear of the EX marker and of each other, though the elements end on end draw them at
    // one point; a label at a wire end by the edge goes on the inner side.
    NECWB_SMOKE_STEP();
    {
        necwb::model::AntennaModel yagi;
        yagi.addWire({1, {-0.5, -0.52, 0.0}, {-0.5, 0.52, 0.0}, 11, 0.003, 1});
        yagi.addWire({2, {0.0, -0.5, 0.0}, {0.0, 0.5, 0.0}, 11, 0.003, 2});
        yagi.addWire({3, {0.55, -0.46, 0.0}, {0.55, 0.46, 0.0}, 11, 0.003, 3});
        for (const auto plane : {necwb::geometry::ProjectionPlane::XZ, necwb::geometry::ProjectionPlane::YZ}) {
            necwb::ui::GeometryView side(plane);
            side.resize(side.minimumSizeHint().width(), 140);
            side.setModel(yagi);
            side.setExcitations({{0, 2, 6, 1.0, 0.0, 5}});
            side.fitToView();
            // Zoomed in about the middle, the outer wire ends sit by the edges.
            QWheelEvent zoomIn(QPointF(side.width() / 2.0, side.height() / 2.0),
                side.mapToGlobal(QPointF(side.width() / 2.0, side.height() / 2.0)), {}, {0, 300},
                Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
            QApplication::sendEvent(&side, &zoomIn);
            QImage sideImage(side.size(), QImage::Format_ARGB32_Premultiplied);
            side.render(&sideImage);
            const auto& boxes = side.labelBoxes();
            // The EX diamond with its outline, and every wire end's dot.
            const auto source = side.screenPoint({0.0, 0.0, 0.0});
            std::vector<QRectF> marks{QRectF(source - QPointF(9.0, 9.0), QSizeF(18.0, 18.0))};
            for (const auto& wire : yagi.wires())
                for (const auto& end : {wire.start, wire.end})
                    marks.emplace_back(side.screenPoint(end) - QPointF(3.5, 3.5), QSizeF(7.0, 7.0));
            const auto edge = plane == necwb::geometry::ProjectionPlane::XZ
                ? side.screenPoint({0.55, 0.0, 0.0}) : side.screenPoint({0.0, 0.52, 0.0});
            auto labelsClear = boxes.size() == 4 && edge.x() + 40.0 > side.width();
            for (auto first = std::size_t{}; first < boxes.size(); ++first) {
                labelsClear = labelsClear && QRectF(side.rect()).contains(boxes[first])
                    && std::ranges::none_of(marks, [&](const QRectF& mark) { return mark.intersects(boxes[first]); });
                for (auto second = first + 1; second < boxes.size(); ++second)
                    labelsClear = labelsClear && !boxes[first].intersects(boxes[second]);
            }
            if (!labelsClear) {
                qWarning() << "side view labels" << static_cast<int>(plane) << side.rect() << edge
                           << marks << boxes;
                return NECWB_SMOKE_FAILURE("small view labels inside and apart");
            }
        }
    }
    return 0;
}

}

auto geometrySteps() -> std::vector<SmokeStep>
{
    return {
        {"workspace navigation", &workspaceNavigation},
        {"geometry planes, deck units and Make Variable", &geometryPlanes},
        {"geometry info lines, view buttons, labels and currents", &geometryViews},
        {"small plane info lines", &smallPlaneInfoLines},
        {"open model and window layout", &openModelLayout},
        {"small view labels", &smallViewLabels},
    };
}
