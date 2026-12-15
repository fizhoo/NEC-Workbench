// Plot smoke tests, group editing (necwb_plot_tests --group editing): deck undo, card tables,
// cell edits, variables, source placement, segmentation, the model tree.
#include "PlotSmokeSupport.h"

namespace {

auto sourceUndoHistory(QApplication& /*application*/) -> int
{
    necwb::ui::NecEditor historyEditor;
    const auto originalSource = QStringLiteral("CM original\nCE\nGE 0\nEN");
    const auto typedSource = QStringLiteral("CM typed\nCM original\nCE\nGE 0\nEN");
    const auto structuredSource = QStringLiteral(
        "CM typed\nCM original\nCE\nGW 1 11 0 0 0 1 0 0 0.001\nGE 0\nEN");
    historyEditor.setPlainText(originalSource);
    historyEditor.moveCursor(QTextCursor::Start);
    historyEditor.insertPlainText(QStringLiteral("CM typed\n"));
    historyEditor.replaceTextAsSingleEdit(structuredSource);
    const auto combinedHistoryRecorded = historyEditor.toPlainText() == structuredSource
        && historyEditor.document()->isUndoAvailable();
    historyEditor.undo();
    const auto structuredUndoRestoresTyping = historyEditor.toPlainText() == typedSource;
    historyEditor.undo();
    const auto typingUndoRestoresOriginal = historyEditor.toPlainText() == originalSource;
    historyEditor.redo();
    historyEditor.redo();
    const auto combinedHistoryRedoes = historyEditor.toPlainText() == structuredSource;
    if (!combinedHistoryRecorded || !structuredUndoRestoresTyping
        || !typingUndoRestoresOriginal || !combinedHistoryRedoes) {
        return NECWB_SMOKE_FAILURE("unified source undo history");
    }
    return 0;
}

auto lineUnderTable(QApplication& application) -> int
{
    // The line under a card table sits under its last row, or at the bottom, visible, when
    // the table is taller than the pane.
    NECWB_SMOKE_STEP();
    {
        necwb::ui::WireCardEditor wires;
        wires.resize(600, 420);
        necwb::model::AntennaModel few;
        for (auto tag = 1; tag <= 3; ++tag)
            few.addWire({tag, {0.0, 0.0, tag * 1.0}, {4.0, 0.0, tag * 1.0}, 5, 0.001, static_cast<std::size_t>(tag)});
        wires.setModel(few);
        wires.show();
        application.processEvents();
        application.processEvents();
        auto* table = wires.findChild<QTableWidget*>(QStringLiteral("wireCardTable"));
        auto* note = wires.findChild<QLabel*>(QStringLiteral("cardRowNote"));
        wires.selectWire(1);
        application.processEvents();
        const auto lastRow = table->mapTo(&wires, table->visualItemRect(table->item(2, 0)).bottomLeft()).y()
            + table->viewport()->y();
        const auto shortUnder = note->isVisible() && note->y() >= table->geometry().bottom()
            && note->y() - lastRow <= 12 && note->text().contains(QStringLiteral("long"));
        necwb::model::AntennaModel many;
        for (auto tag = 1; tag <= 60; ++tag)
            many.addWire({tag, {0.0, 0.0, tag * 1.0}, {4.0, 0.0, tag * 1.0}, 5, 0.001, static_cast<std::size_t>(tag)});
        wires.setModel(many);
        application.processEvents();
        application.processEvents();
        const auto tallVisible = note->isVisible() && note->geometry().bottom() <= wires.height()
            && table->geometry().bottom() < note->y() && table->verticalScrollBar()->isVisible();
        if (!shortUnder || !tallVisible) {
            qWarning() << "row note" << shortUnder << tallVisible << note->geometry() << table->geometry() << lastRow;
            return NECWB_SMOKE_FAILURE("the line under a table follows its last row");
        }
    }
    return 0;
}

auto cellEditsKeepSymbols(QApplication& application) -> int
{
    QSettings resultWindowSettings;
    // Editing a cell rewrites only its own field: SY symbols and exact numbers in the other
    // fields stay in the deck as written, in the Wires table and the card tables alike.
    auto wirePaneKeepsSymbols = false;
    NECWB_SMOKE_STEP();
    {
        const auto savedRecentModels = resultWindowSettings.value(
            QStringLiteral("files/recentModels"));
        QTemporaryDir modelDirectory;
        const auto modelPath = modelDirectory.filePath(QStringLiteral("symbolic-wires.nec"));
        QFile modelFile(modelPath);
        if (modelDirectory.isValid() && modelFile.open(QIODevice::WriteOnly | QIODevice::Text)) {
            modelFile.write("SY half=0.485, x2=0.5\nGW 1 11 0 -half 0 0 half 0 0.00123456\n"
                "GW 2 11 x2 half 0 x2 -half 0 0.003\nGA 3 8 0.5 0 90 0.001\nGE 0\n"
                "LD 0 1 3 3 12.3456789 0 0\nEN\n");
            modelFile.close();
            resultWindowSettings.setValue(QStringLiteral("files/recentModels"),
                QStringList{modelPath});
            resultWindowSettings.sync();
            necwb::ui::MainWindow mainWindow;
            mainWindow.resize(1400, 900);
            mainWindow.show();
            application.processEvents();
            if (auto* recentModelsMenu = mainWindow.findChild<QMenu*>(
                    QStringLiteral("recentModelsMenu"))) {
                for (auto* action : recentModelsMenu->actions()) {
                    if (action->data().toString() != modelPath) continue;
                    action->trigger();
                    break;
                }
            }
            application.processEvents();
            auto* tree = mainWindow.findChild<QTreeWidget*>(QStringLiteral("modelTree"));
            auto* deck = mainWindow.findChild<QPlainTextEdit*>(QStringLiteral("necSourceEditor"));
            auto* wireCells = mainWindow.findChild<QTableWidget*>(QStringLiteral("wireCardTable"));
            auto* loadCells = mainWindow.findChild<QWidget*>(QStringLiteral("cardsLD"))
                ->findChild<QTableWidget*>(QStringLiteral("structuredCardTable"));
            const auto pick = [&](const QString& name) {
                auto* item = tree->findItems(name, Qt::MatchExactly | Qt::MatchRecursive).value(0);
                if (item != nullptr) tree->setCurrentItem(item);
                application.processEvents();
                return item != nullptr;
            };
            const auto setCell = [&](QTableWidget* table, int column, const QString& value) {
                table->item(table->currentRow(), column)->setText(value);
                application.processEvents();
            };
            if (deck != nullptr && wireCells != nullptr && loadCells != nullptr
                && pick(QStringLiteral("Wire 2"))) {
                // End Z of wire 2, whose Y is -half; then end Z of wire 1 and L of the load.
                const auto endYLinked = wireCells->currentRow() == 1
                    && wireCells->item(1, 6)->data(necwb::ui::CellExpressionRole).toString() == QStringLiteral("-half");
                setCell(wireCells, 7, QStringLiteral("0.01"));
                const auto symbolsKept = deck->toPlainText().contains(
                    QStringLiteral("GW 2 11 x2 half 0 x2 -half 0.01 0.003"));
                const auto wireExact = pick(QStringLiteral("Wire 1")) && wireCells->currentRow() == 0
                    && (setCell(wireCells, 7, QStringLiteral("0.02")), true)
                    && deck->toPlainText().contains(QStringLiteral("GW 1 11 0 -half 0 0 half 0.02 0.00123456"));
                const auto loadExact = pick(QStringLiteral("W1 S3")) && loadCells->currentRow() == 0
                    && (setCell(loadCells, 7, QStringLiteral("1e-6")), true)
                    && deck->toPlainText().contains(QStringLiteral("LD 0 1 3 3 12.3456789 1e-6 0"))
                    && loadCells->currentRow() == 0 && !loadCells->selectedItems().isEmpty();
                // An arc is its GA row in the Other table.
                auto* otherCells = mainWindow.findChild<QWidget*>(QStringLiteral("cardsOther"))
                    ->findChild<QTableWidget*>(QStringLiteral("structuredCardTable"));
                const auto* paneTitle = mainWindow.findChild<QLabel*>(QStringLiteral("propertiesPaneTitle"));
                const auto arcRow = pick(QStringLiteral("Wire 3")) && otherCells->isVisible()
                    && paneTitle->text() == QStringLiteral("Other cards") && otherCells->currentRow() >= 0
                    && otherCells->item(otherCells->currentRow(), 1)->text() == QStringLiteral("GA");
                wirePaneKeepsSymbols = endYLinked && symbolsKept && wireExact && loadExact && arcRow;
                if (!wirePaneKeepsSymbols)
                    qWarning() << "exact cells" << endYLinked << symbolsKept << wireExact << loadExact << arcRow
                               << deck->toPlainText();
            }
            // The edit is not saved; closing must not stop to ask.
            if (deck != nullptr) deck->document()->setModified(false);
            mainWindow.close();
        }
        resultWindowSettings.setValue(QStringLiteral("files/recentModels"), savedRecentModels);
        resultWindowSettings.remove(QStringLiteral("mainWindow/v2"));
        resultWindowSettings.sync();
    }
    if (!wirePaneKeepsSymbols)
        return NECWB_SMOKE_FAILURE("cell edits keep SY symbols and exact values");
    return 0;
}

auto gxWire(QApplication& application) -> int
{
    QSettings resultWindowSettings;
    // A wire GX made is read-only: no ƒx from the GX card's fields, and its tooltip names GX,
    // not a GC taper. Wire 1's own expression still shows.
    NECWB_SMOKE_STEP();
    {
        const auto savedRecentModels = resultWindowSettings.value(
            QStringLiteral("files/recentModels"));
        QTemporaryDir modelDirectory;
        const auto modelPath = modelDirectory.filePath(QStringLiteral("mirrored-dipole.nec"));
        QFile modelFile(modelPath);
        auto generatedWirePlain = false;
        if (modelDirectory.isValid() && modelFile.open(QIODevice::WriteOnly | QIODevice::Text)) {
            modelFile.write("SY half=16.5\nGW 1 11 -half 0 30 0 0 30 0.0033\nGX 1 100\n"
                "GS 0 0 0.3048\nGE 0\nEX 0 1 11 0 1 0\nFR 0 1 0 0 14.175 0\nEN\n");
            modelFile.close();
            resultWindowSettings.setValue(QStringLiteral("files/recentModels"),
                QStringList{modelPath});
            resultWindowSettings.sync();
            necwb::ui::MainWindow mainWindow;
            mainWindow.resize(1400, 900);
            mainWindow.show();
            application.processEvents();
            if (auto* recentModelsMenu = mainWindow.findChild<QMenu*>(
                    QStringLiteral("recentModelsMenu"))) {
                for (auto* action : recentModelsMenu->actions()) {
                    if (action->data().toString() != modelPath) continue;
                    action->trigger();
                    break;
                }
            }
            application.processEvents();
            auto* tree = mainWindow.findChild<QTreeWidget*>(QStringLiteral("modelTree"));
            auto* wireCells = mainWindow.findChild<QTableWidget*>(QStringLiteral("wireCardTable"));
            auto* item = tree->findItems(QStringLiteral("Wire 2"), Qt::MatchExactly | Qt::MatchRecursive).value(0);
            if (item != nullptr) tree->setCurrentItem(item);
            application.processEvents();
            QStringList marked, tips;
            if (wireCells != nullptr && wireCells->rowCount() == 2) {
                for (auto column = 0; column <= 8; ++column) {
                    auto* cell = wireCells->item(1, column);
                    if (cell == nullptr) continue;
                    // What shows ƒx: the expression, its icon and italics.
                    if (!cell->data(necwb::ui::CellExpressionRole).toString().isEmpty()
                        || !cell->icon().isNull() || cell->font().italic())
                        marked << QString::number(column);
                    tips << cell->toolTip();
                }
                generatedWirePlain = item != nullptr && marked.isEmpty() && tips.size() == 9
                    && std::ranges::all_of(tips, [](const QString& tip) {
                           return tip.contains(QStringLiteral("GX card on line 3")) && !tip.contains(QStringLiteral("GC"));
                       })
                    && !(wireCells->item(1, 2)->flags() & Qt::ItemIsEditable)
                    && wireCells->item(0, 2)->data(necwb::ui::CellExpressionRole).toString() == QStringLiteral("-half")
                    && !wireCells->item(0, 2)->icon().isNull();
            }
            // Other opens on the family that holds the GX card, with its fields named and
            // the line under the table saying what it makes.
            auto gxShown = false;
            QStringList gxSeen;
            if (auto* other = tree->findItems(QStringLiteral("Other"), Qt::MatchExactly | Qt::MatchRecursive).value(0)) {
                tree->setCurrentItem(other);
                emit tree->itemClicked(other, 0);
                application.processEvents();
                auto* otherPage = mainWindow.findChild<QWidget*>(QStringLiteral("cardsOther"));
                auto* otherCells = otherPage->findChild<QTableWidget*>(QStringLiteral("structuredCardTable"));
                auto* families = otherPage->findChild<QTreeWidget*>();
                auto gxRow = -1;
                for (auto row = 0; row < otherCells->rowCount(); ++row)
                    if (otherCells->item(row, 1)->text() == QStringLiteral("GX")) gxRow = row;
                if (gxRow >= 0) otherCells->selectRow(gxRow);
                application.processEvents();
                const auto* note = otherPage->findChild<QLabel*>(QStringLiteral("cardRowNote"));
                const auto header = [otherCells](int column) {
                    auto* item = otherCells->horizontalHeaderItem(column);
                    return item != nullptr ? item->text() : QString{};
                };
                const auto noteText = note != nullptr ? note->toolTip() : QString{};
                gxSeen << (families->currentItem() ? families->currentItem()->text(0) : QString{})
                       << QString::number(gxRow) << header(2) << header(3) << noteText;
                gxShown = otherCells->isVisible() && gxRow >= 0
                    && families->currentItem() != nullptr
                    && families->currentItem()->text(0).startsWith(QStringLiteral("Other NEC-2 Geometry Cards"))
                    && header(2) == QStringLiteral("Tag increment")
                    && header(3) == QStringLiteral("Mirror in YZ XZ XY")
                    && noteText.contains(QStringLiteral("in the YZ plane"))
                    && noteText.contains(QStringLiteral("makes wire 2"));
            }
            if (!gxShown) qWarning() << "GX in Other" << gxSeen;
            generatedWirePlain = generatedWirePlain && gxShown;
            if (!generatedWirePlain)
                qWarning() << "generated wire" << (wireCells ? wireCells->rowCount() : -1) << marked << tips.value(2);
            mainWindow.close();
        }
        resultWindowSettings.setValue(QStringLiteral("files/recentModels"), savedRecentModels);
        resultWindowSettings.remove(QStringLiteral("mainWindow/v2"));
        resultWindowSettings.sync();
        if (!generatedWirePlain)
            return NECWB_SMOKE_FAILURE("a GX wire shows no expressions and names its card");
    }
    return 0;
}

auto variableSlider(QApplication& application) -> int
{
    QSettings resultWindowSettings;
    // Dragging a variable's slider rewrites its SY card once, on release, as one undo entry;
    // selecting Variables shows the Parameters table in the properties pane.
    auto variableSliderEdits = false;
    NECWB_SMOKE_STEP();
    {
        const auto savedRecentModels = resultWindowSettings.value(
            QStringLiteral("files/recentModels"));
        QTemporaryDir modelDirectory;
        const auto modelPath = modelDirectory.filePath(QStringLiteral("variable-slider.nec"));
        QFile modelFile(modelPath);
        if (modelDirectory.isValid() && modelFile.open(QIODevice::WriteOnly | QIODevice::Text)) {
            modelFile.write("SY len=0.5\nGW 1 11 0 -len 0 0 len 0 0.001\nGE 0\nEN\n");
            modelFile.close();
            resultWindowSettings.setValue(QStringLiteral("files/recentModels"),
                QStringList{modelPath});
            resultWindowSettings.sync();
            necwb::ui::MainWindow mainWindow;
            mainWindow.resize(1400, 900);
            mainWindow.show();
            application.processEvents();
            if (auto* recentModelsMenu = mainWindow.findChild<QMenu*>(
                    QStringLiteral("recentModelsMenu"))) {
                for (auto* action : recentModelsMenu->actions()) {
                    if (action->data().toString() != modelPath) continue;
                    action->trigger();
                    break;
                }
            }
            application.processEvents();
            auto* deck = mainWindow.findChild<QPlainTextEdit*>(QStringLiteral("necSourceEditor"));
            auto* slider = mainWindow.findChild<QSlider*>(QStringLiteral("variableSlider"));
            QAction* undo = nullptr;
            for (auto* action : mainWindow.findChildren<QAction*>())
                if (action->text().startsWith(QStringLiteral("&Undo"))) undo = action;
            if (deck != nullptr && slider != nullptr && undo != nullptr) {
                const auto undoBefore = undo->text();
                slider->setSliderDown(true);
                slider->setValue(900);
                slider->setValue(1000);
                application.processEvents();
                const auto unchangedDuringDrag = deck->toPlainText().startsWith(
                    QStringLiteral("SY len=0.5\n"));
                slider->setSliderDown(false);
                application.processEvents();
                const auto changedOnRelease = deck->toPlainText().startsWith(
                    QStringLiteral("SY len=0.625\n"));
                const auto oneUndoEntry = undo->isEnabled()
                    && undo->text() == QStringLiteral("&Undo Edit parameter len");
                undo->trigger();
                application.processEvents();
                const auto undoRestores = deck->toPlainText().startsWith(
                    QStringLiteral("SY len=0.5\n")) && undo->text() == undoBefore;
                auto* tree = mainWindow.findChild<QTreeWidget*>(QStringLiteral("modelTree"));
                for (auto index = 0; tree != nullptr && index < tree->topLevelItemCount(); ++index) {
                    if (tree->topLevelItem(index)->text(0) == QStringLiteral("Variables"))
                        tree->setCurrentItem(tree->topLevelItem(index));
                }
                application.processEvents();
                const auto* parameterTable = mainWindow.findChild<QWidget*>(
                    QStringLiteral("parameterTable"));
                const auto* pane = mainWindow.findChild<QWidget*>(QStringLiteral("propertiesPane"));
                const auto parametersInPane = parameterTable != nullptr && pane != nullptr
                    && pane->isAncestorOf(parameterTable) && parameterTable->isVisible();
                // A slider keeps a result view in the center, so live tuning shows on it; with
                // the geometry shown, the geometry stays.
                const auto slide = [&](int position) {
                    slider->setSliderDown(true);
                    slider->setValue(position);
                    slider->setSliderDown(false);
                    application.processEvents();
                };
                auto* fullView = mainWindow.findChild<QWidget*>(QStringLiteral("resultFullView"));
                auto* views = mainWindow.findChild<QListWidget*>(QStringLiteral("resultsMoreViews"));
                auto* back = fullView != nullptr
                    ? fullView->findChild<QAbstractButton*>(QStringLiteral("resultFullViewBack"))
                    : nullptr;
                auto* geometry = mainWindow.findChild<QWidget*>(QStringLiteral("geometryWorkspace"));
                auto resultViewKept = false;
                auto geometryKept = false;
                QListWidgetItem* smith = nullptr;
                for (auto row = 0; views != nullptr && row < views->count(); ++row) {
                    if (views->item(row)->text() == QStringLiteral("Smith chart"))
                        smith = views->item(row);
                }
                if (smith != nullptr && back != nullptr && geometry != nullptr) {
                    // No run here: open it as a run with feedpoints would allow.
                    smith->setFlags(Qt::ItemIsEnabled);
                    emit views->itemClicked(smith);
                    application.processEvents();
                    const auto opened = fullView->isVisible();
                    const auto before = deck->toPlainText();
                    slide(900);
                    resultViewKept = opened && fullView->isVisible() && !geometry->isVisible()
                        && deck->toPlainText() != before;
                    back->click();
                    application.processEvents();
                    slide(1000);
                    geometryKept = geometry->isVisible() && !fullView->isVisible();
                }
                variableSliderEdits = unchangedDuringDrag && changedOnRelease && oneUndoEntry
                    && undoRestores && parametersInPane && resultViewKept && geometryKept;
                if (!variableSliderEdits)
                    qWarning() << "variable slider" << unchangedDuringDrag << changedOnRelease
                               << oneUndoEntry << undo->text() << undoRestores << parametersInPane
                               << resultViewKept << geometryKept;
            }
            if (deck != nullptr) deck->document()->setModified(false);
            mainWindow.close();
        }
        resultWindowSettings.setValue(QStringLiteral("files/recentModels"), savedRecentModels);
        resultWindowSettings.remove(QStringLiteral("mainWindow/v2"));
        resultWindowSettings.sync();
    }
    if (!variableSliderEdits)
        return NECWB_SMOKE_FAILURE("variable slider edits the SY card");
    return 0;
}

auto sourcePlacement(QApplication& application) -> int
{
    // A source placed along its wire: typed as 50% in the Sources table, kept in the EX card's
    // 4nec2 comment, moved by a segment-count variable, undone and redone, saved and reopened,
    // and put back on an exact segment; the optimizer will only sweep the count in whole steps.
    auto sourcePlacement = false;
    NECWB_SMOKE_STEP();
    {
        QSettings settings;
        const auto savedRecent = settings.value(QStringLiteral("files/recentModels"));
        const auto savedLive = settings.value(QStringLiteral("variables/live"));
        settings.setValue(QStringLiteral("variables/live"), false);
        QTemporaryDir directory;
        const auto modelPath = directory.filePath(QStringLiteral("placed-source.nec"));
        QFile modelFile(modelPath);
        if (directory.isValid() && modelFile.open(QIODevice::WriteOnly | QIODevice::Text)) {
            modelFile.write("SY segments=11, len=5\nGW 1 segments 0 -len 0 0 len 0 .001\nGE 0\n"
                            "EX 0 1 3 0 1 0\nFR 0 1 0 0 14 0\nEN\n");
            modelFile.close();
        }
        settings.setValue(QStringLiteral("files/recentModels"), QStringList{modelPath});
        settings.sync();
        const auto openModel = [&](necwb::ui::MainWindow& window) {
            window.resize(1400, 900);
            window.show();
            application.processEvents();
            // Opening rebuilds the menu, so nothing after the trigger reads it.
            if (auto* recent = window.findChild<QMenu*>(QStringLiteral("recentModelsMenu"))) {
                for (auto* action : recent->actions()) {
                    if (action->data().toString() != modelPath) continue;
                    action->trigger();
                    break;
                }
            }
            application.processEvents();
        };
        const auto waitFor = [&](const auto& done) {
            QElapsedTimer waited;
            waited.start();
            while (!done() && waited.elapsed() < 3000) application.processEvents(QEventLoop::AllEvents, 20);
            return done();
        };
        const auto action = [](necwb::ui::MainWindow& window, const QString& prefix) -> QAction* {
            for (auto* found : window.findChildren<QAction*>())
                if (found->text().startsWith(prefix)) return found;
            return nullptr;
        };
        necwb::ui::MainWindow mainWindow;
        openModel(mainWindow);
        auto* deck = mainWindow.findChild<QPlainTextEdit*>(QStringLiteral("necSourceEditor"));
        auto* sources = mainWindow.findChild<QWidget*>(QStringLiteral("cardsEX"));
        auto* table = sources == nullptr ? nullptr
            : sources->findChild<QTableWidget*>(QStringLiteral("structuredCardTable"));
        auto* note = sources == nullptr ? nullptr
            : sources->findChild<QLabel*>(QStringLiteral("cardRowNote"));
        auto* undo = action(mainWindow, QStringLiteral("&Undo"));
        auto* redo = action(mainWindow, QStringLiteral("&Redo"));
        auto* save = action(mainWindow, QStringLiteral("&Save"));
        auto* segmentsValue = mainWindow.findChild<QDoubleSpinBox*>(QStringLiteral("variableValue"));
        if (deck != nullptr && table != nullptr && note != nullptr && undo != nullptr && redo != nullptr
            && save != nullptr && segmentsValue != nullptr && table->rowCount() == 1) {
            const auto text = [deck] { return deck->toPlainText(); };
            table->selectRow(0);
            const auto exactNote = note->text().contains(
                QStringLiteral("Segment 3 of 11, its middle 22.73% from End 1"));
            // Right-click on the segment offers the placements.
            QStringList offered;
            QTimer::singleShot(100, [&offered] {
                if (auto* menu = qobject_cast<QMenu*>(QApplication::activePopupWidget())) {
                    for (const auto* item : menu->actions())
                        if (!item->isSeparator()) offered << item->text();
                    menu->close();
                }
            });
            emit table->customContextMenuRequested(table->visualItemRect(table->item(0, 4)).center());
            application.processEvents();
            const auto menuOffers = offered == QStringList{QStringLiteral("Make Variable…"),
                QStringLiteral("Center of Wire (50%)"), QStringLiteral("Along Wire…")};
            table->item(0, 4)->setText(QStringLiteral("50%"));
            const auto centered = waitFor([&] {
                    return text().contains(QStringLiteral("EX 0 1 6 0 1 0 ' necwb:at=50%\n")); })
                && text().startsWith(QStringLiteral("SY segments=11, len=5\nGW 1 segments 0 -len 0 0 len 0 .001\n"))
                && waitFor([&] { return table->item(0, 4)->text() == QStringLiteral("6"); })
                && table->item(0, 4)->data(necwb::ui::CellExpressionRole).toString() == QStringLiteral("50%");
            table->selectRow(0);
            const auto centeredNote = note->text().contains(
                QStringLiteral("50% along wire 1 → segment 6 of 11, its middle 50% from End 1"));
            // Ten segments: the source moves, and the line says no segment is centered.
            segmentsValue->setValue(10.0);
            emit segmentsValue->editingFinished();
            const auto followed = waitFor([&] {
                    return text().contains(QStringLiteral("SY segments=10, len=5\n"))
                        && text().contains(QStringLiteral("EX 0 1 5 0 1 0 ' necwb:at=50%\n")); });
            table->selectRow(0);
            const auto evenNote = note->text().contains(QStringLiteral("segment 5 of 10, its middle 45% "
                "from End 1 · with an even number of equal segments no segment is centered"));
            undo->trigger();
            application.processEvents();
            const auto undone = text().contains(QStringLiteral("SY segments=11, len=5\n"))
                && text().contains(QStringLiteral("EX 0 1 6 0 1 0 ' necwb:at=50%\n"));
            redo->trigger();
            application.processEvents();
            const auto redone = text().contains(QStringLiteral("EX 0 1 5 0 1 0 ' necwb:at=50%\n"));
            save->trigger();
            application.processEvents();
            QFile saved(modelPath);
            const auto savedText = saved.open(QIODevice::ReadOnly | QIODevice::Text)
                ? QString::fromUtf8(saved.readAll()) : QString{};
            saved.close();
            // Reopened, it is still placed along the wire, not fixed on segment 5.
            auto reopened = false;
            {
                necwb::ui::MainWindow again;
                openModel(again);
                auto* againSources = again.findChild<QWidget*>(QStringLiteral("cardsEX"));
                auto* againTable = againSources == nullptr ? nullptr
                    : againSources->findChild<QTableWidget*>(QStringLiteral("structuredCardTable"));
                reopened = againTable != nullptr && againTable->rowCount() == 1
                    && againTable->item(0, 4)->text() == QStringLiteral("5")
                    && againTable->item(0, 4)->data(necwb::ui::CellExpressionRole).toString()
                        == QStringLiteral("50%");
            }
            // A segment number fixes it there again, without the mark.
            table->item(0, 4)->setText(QStringLiteral("4"));
            const auto fixed = waitFor([&] { return text().contains(QStringLiteral("EX 0 1 4 0 1 0\nFR")); })
                && !text().contains(QStringLiteral("necwb"));
            // The optimizer leaves segments unchecked and sweeps it only in whole steps.
            auto* variables = optimizerChild<QTableWidget>(QStringLiteral("optimizationVariablesTable"));
            auto* method = optimizerChild<QComboBox>(QStringLiteral("optimizationSearchMethod"));
            auto* points = optimizerChild<QSpinBox>(QStringLiteral("optimizationCandidateCount"));
            auto* run = optimizerChild<QPushButton>(QStringLiteral("optimizationRun"));
            auto optimizerGuarded = false;
            if (variables != nullptr && method != nullptr && points != nullptr && run != nullptr
                && variables->rowCount() == 2) {
                const auto segmentsUnchecked = variables->item(0, 1)->text() == QStringLiteral("segments")
                    && variables->item(0, 0)->checkState() == Qt::Unchecked
                    && variables->item(1, 0)->checkState() == Qt::Checked
                    && variables->item(0, 0)->toolTip().contains(QStringLiteral("GW field 2 on line 2"));
                variables->item(1, 0)->setCheckState(Qt::Unchecked);
                variables->item(0, 0)->setCheckState(Qt::Checked);
                method->setCurrentIndex(method->findText(QStringLiteral("Adaptive Optimize")));
                application.processEvents();
                const auto searchRefused = !run->isEnabled() && run->toolTip().startsWith(
                    QStringLiteral("segments sets a whole number (GW field 2 on line 2), and Adaptive"));
                method->setCurrentIndex(method->findText(QStringLiteral("Parameter Sweep")));
                variables->item(0, 3)->setText(QStringLiteral("5"));
                variables->item(0, 4)->setText(QStringLiteral("21"));
                points->setValue(8);
                application.processEvents();
                const auto halfStepsRefused = run->toolTip().startsWith(
                    QStringLiteral("At segments = 7.28571 the sweep makes GW field 2 on line 2 fractional"));
                points->setValue(9);
                application.processEvents();
                const auto wholeStepsAllowed = !run->toolTip().contains(QStringLiteral("whole"))
                    && !run->toolTip().contains(QStringLiteral("fractional"));
                optimizerGuarded = segmentsUnchecked && searchRefused && halfStepsRefused && wholeStepsAllowed;
                if (!optimizerGuarded)
                    qWarning() << "optimizer guard" << segmentsUnchecked << searchRefused << halfStepsRefused
                               << wholeStepsAllowed << run->toolTip();
            }
            sourcePlacement = exactNote && menuOffers && centered && centeredNote && followed && evenNote
                && undone && redone && savedText.contains(QStringLiteral("EX 0 1 5 0 1 0 ' necwb:at=50%\n"))
                && reopened && fixed && optimizerGuarded;
            if (!sourcePlacement)
                qWarning() << "source placement" << exactNote << menuOffers << offered << centered
                           << centeredNote << followed << evenNote << undone << redone << reopened << fixed
                           << note->text() << text();
            deck->document()->setModified(false);
        }
        settings.setValue(QStringLiteral("files/recentModels"), savedRecent);
        if (savedLive.isValid()) settings.setValue(QStringLiteral("variables/live"), savedLive);
        else settings.remove(QStringLiteral("variables/live"));
        settings.sync();
    }
    if (!sourcePlacement)
        return NECWB_SMOKE_FAILURE("a source placed along its wire follows its segmentation");
    return 0;
}

auto automaticSegmentation(QApplication& application) -> int
{
    // Automatic Segmentation in the window: a wire with a symbolic count is skipped and says so,
    // a 25% source goes to the segment its mark gives, Apply writes the deck the preview showed,
    // and one Undo restores the deck.
    auto segmentationPreviewApplied = false;
    NECWB_SMOKE_STEP();
    {
        QSettings settings;
        const auto savedRecent = settings.value(QStringLiteral("files/recentModels"));
        QTemporaryDir directory;
        const auto modelPath = directory.filePath(QStringLiteral("auto-segmentation.nec"));
        const QByteArray original = "SY nseg=11\nGW 1 11 0 -5 0 0 5 0 .001\nGW 2 nseg 0 -5 1 0 5 1 .001\n"
                                    "GE 0\nEX 0 1 3 0 1 0 ' necwb:at=25%\nFR 0 1 0 0 30 0\nEN\n";
        QFile modelFile(modelPath);
        if (directory.isValid() && modelFile.open(QIODevice::WriteOnly | QIODevice::Text)) {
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
            for (auto* action : recent->actions()) {
                if (action->data().toString() != modelPath) continue;
                action->trigger();
                break;
            }
        }
        application.processEvents();
        auto* deck = mainWindow.findChild<QPlainTextEdit*>(QStringLiteral("necSourceEditor"));
        auto* undo = mainWindow.findChild<QAction*>(QStringLiteral("undoAction"));
        QAction* segmentation = nullptr;
        for (auto* found : mainWindow.findChildren<QAction*>())
            if (found->text() == QString::fromUtf8("Automatic Segmentation…")) segmentation = found;
        QString previewedSource;
        QString skippedRow;
        QString sourceRow;
        QString summary;
        if (deck != nullptr && undo != nullptr && segmentation != nullptr
            && deck->toPlainText().toUtf8() == original) {
            QTimer::singleShot(100, [&] {
                auto* dialog = dynamic_cast<necwb::ui::AutoSegmentationDialog*>(
                    QApplication::activeModalWidget());
                if (dialog == nullptr) return;
                auto* table = dialog->findChild<QTableWidget*>(QStringLiteral("segmentationTable"));
                auto* label = dialog->findChild<QLabel*>(QStringLiteral("segmentationSummary"));
                if (table != nullptr && table->rowCount() == 2) {
                    sourceRow = table->item(0, 3)->text() + QLatin1Char('|') + table->item(0, 5)->text();
                    skippedRow = table->item(1, 3)->text() + QLatin1Char('|') + table->item(1, 5)->text();
                }
                if (label != nullptr) summary = label->text();
                previewedSource = QString::fromStdString(dialog->edit().source);
                if (auto* apply = dialog->findChild<QPushButton*>(QStringLiteral("applySegmentationButton")))
                    apply->click();
                else dialog->reject();
            });
            segmentation->trigger();
            application.processEvents();
            const auto applied = deck->toPlainText();
            const auto previewMatchesApply = !previewedSource.isEmpty() && applied == previewedSource
                && applied.contains(QStringLiteral("GW 1 21 0 -5 0 0 5 0 .001\n"))
                && applied.contains(QStringLiteral("GW 2 nseg 0 -5 1 0 5 1 .001\n"))
                && applied.contains(QStringLiteral("SY nseg=11\n"))
                && applied.contains(QStringLiteral("EX 0 1 6 0 1 0 ' necwb:at=25%\n"));
            const auto previewShown = sourceRow == QString::fromUtf8("21|EX at 25%: 3 → 6")
                && skippedRow == QString::fromUtf8("21 (skipped)|Skipped: its segment count is nseg on line 3")
                && summary.startsWith(QStringLiteral("1 of 2 wire(s) will change."))
                && summary.contains(QStringLiteral("1 wire(s) are skipped"));
            undo->trigger();
            application.processEvents();
            const auto undone = deck->toPlainText().toUtf8() == original;
            segmentationPreviewApplied = previewMatchesApply && previewShown && undone;
            if (!segmentationPreviewApplied)
                qWarning() << "automatic segmentation" << previewMatchesApply << previewShown << undone
                           << sourceRow << skippedRow << summary << applied;
        } else {
            qWarning() << "automatic segmentation setup" << (deck != nullptr) << (undo != nullptr)
                       << (segmentation != nullptr) << (deck ? deck->toPlainText() : QString{});
        }
        if (deck != nullptr) deck->document()->setModified(false);
        settings.setValue(QStringLiteral("files/recentModels"), savedRecent);
        settings.sync();
    }
    if (!segmentationPreviewApplied)
        return NECWB_SMOKE_FAILURE("automatic segmentation skips symbolic fields and applies its preview");
    return 0;
}

auto variablesLive(QApplication& application) -> int
{
    // Variables live: the wires follow a drag with the deck untouched, a release is one undo
    // step, Ctrl+Z works from a value box and the tree, Reset and Revert are one step each,
    // and a live solve uses a one-frequency copy of the deck without adding to Runs history.
    auto variablesLive = false;
    NECWB_SMOKE_STEP();
    {
        QSettings settings;
        const auto saved = std::array{std::pair{QStringLiteral("files/recentModels"),
            settings.value(QStringLiteral("files/recentModels"))},
            std::pair{QStringLiteral("analysis/executables/nec2"),
                settings.value(QStringLiteral("analysis/executables/nec2"))},
            std::pair{QStringLiteral("analysis/backendId"),
                settings.value(QStringLiteral("analysis/backendId"))},
            std::pair{QStringLiteral("variables/live"), settings.value(QStringLiteral("variables/live"))}};
        QTemporaryDir directory;
        const auto modelPath = directory.filePath(QStringLiteral("live.nec"));
        const auto inputsPath = directory.filePath(QStringLiteral("inputs"));
        QDir().mkpath(inputsPath);
        const QByteArray modelText = "SY len=0.5\nGW 1 11 0 -len 0 0 len 0 0.001\nGE 0\n"
            "EX 0 1 6 0 1 0\nFR 0 5 0 0 144 1\nRP 0 1 1 1000 90 0 0 0\nEN\n";
        QFile modelFile(modelPath);
        if (directory.isValid() && modelFile.open(QIODevice::WriteOnly | QIODevice::Text)) {
            modelFile.write(modelText);
            modelFile.close();
            // This binary is the solver: it keeps each input and answers at its frequency.
            qputenv("NECWB_FAKE_SOLVER_INPUTS", inputsPath.toLocal8Bit());
            settings.setValue(QStringLiteral("files/recentModels"), QStringList{modelPath});
            settings.setValue(QStringLiteral("analysis/executables/nec2"),
                QCoreApplication::applicationFilePath());
            settings.setValue(QStringLiteral("analysis/backendId"), QStringLiteral("nec2"));
            settings.setValue(QStringLiteral("variables/live"), true);
            settings.sync();
            necwb::ui::MainWindow mainWindow;
            mainWindow.resize(1400, 900);
            mainWindow.show();
            mainWindow.activateWindow();
            application.processEvents();
            for (auto* action : mainWindow.findChild<QMenu*>(
                     QStringLiteral("recentModelsMenu"))->actions()) {
                // Opening rebuilds the menu, so stop at the action.
                if (action->data().toString() != modelPath) continue;
                action->trigger();
                break;
            }
            application.processEvents();
            const auto wait = [&application](int milliseconds, const std::function<bool()>& done) {
                QElapsedTimer elapsed;
                elapsed.start();
                while (!done() && elapsed.elapsed() < milliseconds) {
                    application.processEvents(QEventLoop::AllEvents, 10);
                    QThread::msleep(5);
                }
                return done();
            };
            auto* deck = mainWindow.findChild<QPlainTextEdit*>(QStringLiteral("necSourceEditor"));
            auto* slider = mainWindow.findChild<QSlider*>(QStringLiteral("variableSlider"));
            auto* valueBox = mainWindow.findChild<QDoubleSpinBox*>(QStringLiteral("variableValue"));
            auto* undo = mainWindow.findChild<QAction*>(QStringLiteral("undoAction"));
            auto* revert = mainWindow.findChild<QAction*>(QStringLiteral("revertAction"));
            auto* reset = mainWindow.findChild<QToolButton*>(QStringLiteral("variablesReset"));
            auto* tree = mainWindow.findChild<QTreeWidget*>(QStringLiteral("modelTree"));
            auto* runs = mainWindow.findChild<QAbstractItemView*>(QStringLiteral("analysisRunsTable"));
            auto* swr = mainWindow.findChild<QLabel*>(QStringLiteral("resultsSwr"));
            QWidget* xyView = nullptr;
            for (auto* view : mainWindow.findChildren<necwb::ui::GeometryView*>())
                if (xyView == nullptr && view->isVisible()) xyView = view;
            const auto text = [deck] { return deck->toPlainText().toUtf8(); };
            if (deck != nullptr && slider != nullptr && valueBox != nullptr && undo != nullptr
                && revert != nullptr && reset != nullptr && tree != nullptr && runs != nullptr
                && swr != nullptr && xyView != nullptr) {
                const auto runsBefore = runs->model()->rowCount();
                const auto revertOffWhenSaved = !revert->isEnabled() && !reset->isEnabled();
                const auto before = xyView->grab().toImage();
                slider->setSliderDown(true);
                slider->setValue(1000);
                const auto previewed = wait(500, [&] { return xyView->grab().toImage() != before; })
                    && text() == modelText;
                slider->setSliderDown(false);
                application.processEvents();
                const auto oneStep = text().startsWith("SY len=0.625\n")
                    && undo->toolTip() == QStringLiteral("Undo: Edit parameter len");
                // The live solve: band centre before any run, one frequency, RP kept.
                const auto solved = wait(5000, [&] { return swr->text().startsWith(QStringLiteral("1")); });
                const auto inputs = QDir(inputsPath).entryList(QDir::Files);
                QFile input(QDir(inputsPath).filePath(inputs.value(0)));
                const auto inputText = input.open(QIODevice::ReadOnly) ? input.readAll() : QByteArray{};
                const auto liveCopy = solved && inputs.size() == 1
                    && inputText.contains("FR 0 1 0 0 146") && inputText.contains("RP 0")
                    && text().startsWith("SY len=0.625\n") && text().contains("FR 0 5 0 0 144 1")
                    && runs->model()->rowCount() == runsBefore;
                // Typed but not applied: the first Ctrl+Z puts it back, the next undoes the drag.
                valueBox->setFocus();
                valueBox->findChild<QLineEdit*>()->setText(QStringLiteral("0.7"));
                QTest::keyClick(valueBox, Qt::Key_Z, Qt::ControlModifier);
                const auto typedText = valueBox->text();
                const auto typingReverted = typedText == QStringLiteral("0.625")
                    && text().startsWith("SY len=0.625\n");
                QTest::keyClick(valueBox, Qt::Key_Z, Qt::ControlModifier);
                application.processEvents();
                const auto undoneFromBox = text().startsWith("SY len=0.5\n");
                tree->setFocus();
                QTest::keyClick(tree, Qt::Key_Y, Qt::ControlModifier);
                application.processEvents();
                const auto redoneFromTree = text().startsWith("SY len=0.625\n");
                // Reset: back to the file's value as one step.
                const auto resetListed = reset->isEnabled()
                    && reset->toolTip().contains(QStringLiteral("len 0.625 → 0.5"));
                reset->click();
                application.processEvents();
                const auto resetOneStep = text() == modelText && !reset->isEnabled()
                    && undo->toolTip() == QStringLiteral("Undo: Reset variables");
                // Revert: discards the drag after asking, and Undo brings it back.
                undo->trigger();
                application.processEvents();
                QTimer::singleShot(0, [] {
                    if (auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget()))
                        box->button(QMessageBox::Discard)->click();
                });
                const auto revertOn = revert->isEnabled();
                revert->trigger();
                application.processEvents();
                const auto reverted = text() == modelText && !revert->isEnabled()
                    && undo->toolTip() == QStringLiteral("Undo: Revert to Saved");
                undo->trigger();
                application.processEvents();
                const auto revertUndone = text().startsWith("SY len=0.625\n") && revert->isEnabled();
                // A model never saved has nothing to revert to.
                deck->document()->setModified(false);
                mainWindow.findChild<QAction*>(QStringLiteral("newModelAction"))->trigger();
                application.processEvents();
                deck->appendPlainText(QStringLiteral("CM edited"));
                const auto neverSavedOff = deck->document()->isModified() && !revert->isEnabled();
                variablesLive = neverSavedOff && revertOffWhenSaved && previewed && oneStep && liveCopy
                    && typingReverted && undoneFromBox && redoneFromTree && resetListed
                    && resetOneStep && revertOn && reverted && revertUndone;
                if (!variablesLive) {
                    qWarning() << "variables live" << revertOffWhenSaved << previewed << oneStep
                               << solved << liveCopy << inputs << inputText << typingReverted
                               << typedText << undoneFromBox << redoneFromTree
                               << resetListed << reset->toolTip() << resetOneStep
                               << undo->toolTip() << neverSavedOff << revertOn << reverted << revertUndone;
                }
            }
            if (deck != nullptr) deck->document()->setModified(false);
            mainWindow.close();
        }
        qunsetenv("NECWB_FAKE_SOLVER_INPUTS");
        for (const auto& [key, value] : saved) {
            if (value.isValid()) settings.setValue(key, value);
            else settings.remove(key);
        }
        settings.remove(QStringLiteral("mainWindow/v2"));
        settings.sync();
    }
    if (!variablesLive)
        return NECWB_SMOKE_FAILURE("variables live, undo, reset and revert");
    return 0;
}

auto variablesHeight(QApplication& application) -> int
{
    // A model opened with nothing selected leaves the pane empty: the variables take the
    // free height, all rows shown without a scroll bar of their own.
    NECWB_SMOKE_STEP();
    {
        QSettings settings;
        const auto savedRecent = settings.value(QStringLiteral("files/recentModels"));
        settings.remove(QStringLiteral("variables/folded"));
        QTemporaryDir directory;
        const auto modelPath = directory.filePath(QStringLiteral("variables.nec"));
        QFile modelFile(modelPath);
        if (!directory.isValid() || !modelFile.open(QIODevice::WriteOnly | QIODevice::Text))
            return NECWB_SMOKE_FAILURE("variables model file");
        modelFile.write("SY a=1, b=2, c=3, d=4, e=5, f=6\nGW 1 11 0 -a 0 0 a 0 0.001\nGE 0\n"
            "EX 0 1 6 0 1 0\nFR 0 1 0 0 146 0\nEN\n");
        modelFile.close();
        settings.setValue(QStringLiteral("files/recentModels"), QStringList{modelPath});
        const auto savedReopen = necwb::ui::recentModels::reopenAtStartup();
        necwb::ui::recentModels::setReopenAtStartup(true);
        // Reopened at launch in a small window with nothing selected, then made larger.
        necwb::ui::MainWindow mainWindow;
        mainWindow.resize(1000, 560);
        mainWindow.show();
        application.processEvents();
        mainWindow.reopenLastModel(false);
        application.processEvents();
        necwb::ui::recentModels::setReopenAtStartup(savedReopen);
        mainWindow.resize(1500, 1050);
        application.processEvents();
        auto* section = dynamic_cast<necwb::ui::VariablesSection*>(
            mainWindow.findChild<QWidget*>(QStringLiteral("variablesSection")));
        const auto* pane = mainWindow.findChild<QWidget*>(QStringLiteral("propertiesPane"));
        const auto* scroll = section == nullptr ? nullptr : section->findChild<QScrollArea*>();
        const auto variablesFill = section != nullptr && pane != nullptr && pane->isHidden()
            && scroll != nullptr && scroll->verticalScrollBar()->maximum() == 0
            && section->findChildren<QSlider*>().size() == 6;
        if (!variablesFill)
            qWarning() << "variables fill" << (section ? section->height() : -1)
                       << (section ? section->unfoldedHeight() : -1)
                       << (section ? section->maximumHeight() : -1)
                       << (pane ? pane->isHidden() : false)
                       << (scroll ? scroll->verticalScrollBar()->maximum() : -1)
                       << (section ? section->sizeHint() : QSize());
        if (auto* deck = mainWindow.findChild<QPlainTextEdit*>(QStringLiteral("necSourceEditor")))
            deck->document()->setModified(false);
        mainWindow.close();
        settings.setValue(QStringLiteral("files/recentModels"), savedRecent);
        if (!variablesFill) return NECWB_SMOKE_FAILURE("variables take the free height");
    }
    return 0;
}

auto cardTables(QApplication& application) -> int
{
    // Card tables in the properties pane, the only editors of their items: a group shows its
    // table and folds the variables; ⇔ widens the column to the whole table, at most 65% of the
    // window, and anything else narrows it again; a row's click selects its item, a tree item
    // selects its row, a double-click edits a cell and Return opens nothing; edits keep SY
    // symbols; new cards land before FR and RP; a right-clicked load and a TL picked by two
    // ends show as rows; New empties the pane; the Variables header folds them.
    auto cardTables = false;
    NECWB_SMOKE_STEP();
    {
        QSettings settings;
        const auto savedRecent = settings.value(QStringLiteral("files/recentModels"));
        settings.remove(QStringLiteral("ui/bottomPanel"));
        settings.remove(QStringLiteral("variables/folded"));
        settings.remove(QStringLiteral("mainWindow/v2"));
        QTemporaryDir directory;
        const auto modelPath = directory.filePath(QStringLiteral("cards.nec"));
        QFile modelFile(modelPath);
        if (directory.isValid() && modelFile.open(QIODevice::WriteOnly | QIODevice::Text)) {
            modelFile.write("SY r=50, v=1\nGW 1 11 0 -0.5 0 0 0.5 0 0.001\n"
                "GW 2 11 0.3 -0.5 0 0.3 0.5 0 0.001\nGE 0\nEX 0 1 6 0 v 0\n"
                "LD 4 1 3 3 r 0 0\nFR 0 1 0 0 146 0\nRP 0 37 73 1000 0 0 5 5\nEN\n");
            modelFile.close();
            settings.setValue(QStringLiteral("files/recentModels"), QStringList{modelPath});
            settings.sync();
            necwb::ui::MainWindow mainWindow;
            mainWindow.resize(1400, 900);
            mainWindow.show();
            application.processEvents();
            for (auto* action : mainWindow.findChild<QMenu*>(
                     QStringLiteral("recentModelsMenu"))->actions()) {
                if (action->data().toString() != modelPath) continue;
                action->trigger();
                break;
            }
            application.processEvents();
            auto* deck = mainWindow.findChild<QPlainTextEdit*>(QStringLiteral("necSourceEditor"));
            auto* tree = mainWindow.findChild<QTreeWidget*>(QStringLiteral("modelTree"));
            const auto openedTreeHeight = tree == nullptr ? 0 : tree->height();
            auto* bottomTabs = mainWindow.findChild<QTabBar*>(QStringLiteral("bottomPanelTabs"));
            auto* split = mainWindow.findChild<QSplitter*>(QStringLiteral("workbenchSplit"));
            auto* loads = mainWindow.findChild<QWidget*>(QStringLiteral("cardsLD"));
            auto* sources = mainWindow.findChild<QWidget*>(QStringLiteral("cardsEX"));
            auto* lines = mainWindow.findChild<QWidget*>(QStringLiteral("cardsTL"));
            auto* networks = mainWindow.findChild<QWidget*>(QStringLiteral("cardsNT"));
            auto* expand = mainWindow.findChild<QToolButton*>(QStringLiteral("paneExpandButton"));
            auto* header = mainWindow.findChild<QWidget*>(QStringLiteral("variablesHeader"));
            auto* live = mainWindow.findChild<QCheckBox*>(QStringLiteral("variablesLive"));
            auto* section = mainWindow.findChild<QWidget*>(QStringLiteral("variablesSection"));
            necwb::ui::GeometryView* view = nullptr;
            for (auto* candidate : mainWindow.findChildren<necwb::ui::GeometryView*>())
                if (view == nullptr && candidate->isVisible()) view = candidate;
            const auto text = [deck] { return deck->toPlainText(); };
            const auto selectGroup = [&](const QString& name) {
                for (auto index = 0; index < tree->topLevelItemCount(); ++index)
                    if (tree->topLevelItem(index)->text(0) == name)
                        tree->setCurrentItem(tree->topLevelItem(index));
                application.processEvents();
            };
            const auto pageTitle = [&mainWindow] {
                const auto* title = mainWindow.findChild<QLabel*>(QStringLiteral("propertiesPaneTitle"));
                return title == nullptr ? QString{} : title->text();
            };
            const auto beforeRun = [&](const QString& card) {
                const auto at = text().indexOf(card);
                return at >= 0 && at < text().indexOf(QStringLiteral("FR 0 1"))
                    && at < text().indexOf(QStringLiteral("RP 0"));
            };
            if (deck != nullptr && tree != nullptr && bottomTabs != nullptr && split != nullptr
                && loads != nullptr && sources != nullptr && lines != nullptr && networks != nullptr
                && expand != nullptr && header != nullptr && live != nullptr
                && section != nullptr && view != nullptr) {
                auto* loadTable = loads->findChild<QTableWidget*>(QStringLiteral("structuredCardTable"));
                auto* sourceTable = sources->findChild<QTableWidget*>(QStringLiteral("structuredCardTable"));
                auto* lineTable = lines->findChild<QTableWidget*>(QStringLiteral("structuredCardTable"));
                auto* networkTable = networks->findChild<QTableWidget*>(QStringLiteral("structuredCardTable"));
                const auto bottomPanelPlain = bottomTabs->count() == 4;
                // The tree is fitted to whole rows, Validation's studies included.
                auto* modelTree = static_cast<necwb::ui::ModelTree*>(tree);
                auto* convergenceRow = tree->findItems(QStringLiteral("Convergence"),
                    Qt::MatchExactly | Qt::MatchRecursive).value(0);
                const auto treeWholeRows = openedTreeHeight == modelTree->heightForRows(modelTree->fittedRows())
                    && convergenceRow != nullptr
                    && tree->viewport()->rect().contains(tree->visualItemRect(convergenceRow));
                if (!treeWholeRows)
                    qWarning() << "tree rows" << openedTreeHeight << modelTree->fittedRows()
                               << modelTree->heightForRows(modelTree->fittedRows())
                               << (convergenceRow ? tree->visualItemRect(convergenceRow) : QRect{})
                               << tree->viewport()->rect();
                selectGroup(QStringLiteral("Loads"));
                const auto narrowWidth = split->sizes().value(0);
                const auto groupShows = loadTable->isVisible() && loadTable->rowCount() == 1
                    && expand->isVisible() && !expand->isChecked()
                    && section->height() <= header->height() + 2;
                // ⇔ widens the column to show every column; the Ground row narrows it again.
                expand->click();
                application.processEvents();
                const auto wideWidth = split->sizes().value(0);
                const auto widened = wideWidth > narrowWidth
                    && wideWidth <= static_cast<int>(mainWindow.width() * 0.65) + 1
                    && !loadTable->horizontalScrollBar()->isVisible();
                selectGroup(QStringLiteral("Ground"));
                const auto narrowedAgain = split->sizes().value(0) == narrowWidth
                    && !expand->isVisible() && !expand->isChecked() && pageTitle() == QStringLiteral("Ground");
                // Picking a narrow card family after a wide one takes ⇔ away.
                selectGroup(QStringLiteral("Other"));
                auto* families = mainWindow.findChild<QWidget*>(QStringLiteral("cardsOther"))
                    ->findChild<QTreeWidget*>(QStringLiteral("structuredCardFamilies"));
                const auto pickFamily = [&](const QString& prefix) {
                    for (QTreeWidgetItemIterator item(families); *item; ++item)
                        if ((*item)->text(0).startsWith(prefix)) families->setCurrentItem(*item);
                    application.processEvents();
                    return expand->isVisible();
                };
                const auto familyRefits = pickFamily(QStringLiteral("GH")) && !pickFamily(QStringLiteral("XQ"));
                // Right-click Add on the empty Networks group adds an NT before FR and selects its row.
                QTreeWidgetItem* networksGroup = nullptr;
                for (auto index = 0; index < tree->topLevelItemCount(); ++index)
                    if (tree->topLevelItem(index)->text(0) == QStringLiteral("Networks"))
                        networksGroup = tree->topLevelItem(index);
                QTimer::singleShot(0, [] {
                    if (auto* menu = qobject_cast<QMenu*>(QApplication::activePopupWidget())) {
                        menu->actions().front()->trigger();
                        menu->close();
                    }
                });
                emit tree->customContextMenuRequested(tree->visualItemRect(networksGroup).center());
                application.processEvents();
                const auto treeAddOpensForm = beforeRun(QStringLiteral("NT 1 6 2 6 0.02"))
                    && pageTitle() == QStringLiteral("Networks") && networkTable->currentRow() == 0
                    && !networkTable->selectedItems().isEmpty();
                // A wide page that is not a table, Requests, gets ⇔ too.
                const auto* paneWidget = static_cast<necwb::ui::PropertiesPane*>(
                    mainWindow.findChild<QWidget*>(QStringLiteral("propertiesPane")));
                auto* paneScroll = paneWidget->findChild<QScrollArea*>();
                selectGroup(QStringLiteral("Requests"));
                const auto requestsOffered = pageTitle() == QStringLiteral("Requests") && expand->isVisible();
                expand->click();
                application.processEvents();
                const auto requestsWidened = split->sizes().value(0) >= std::min(paneWidget->fullWidth(),
                        static_cast<int>(mainWindow.width() * 0.65))
                    && !paneScroll->horizontalScrollBar()->isVisible();
                // Frequency fits, and the taller Requests page leaves it no scroll bar.
                selectGroup(QStringLiteral("Frequency"));
                const auto pageWidening = requestsOffered && requestsWidened
                    && split->sizes().value(0) == narrowWidth && !expand->isVisible()
                    && !paneScroll->verticalScrollBar()->isVisible();
                selectGroup(QStringLiteral("Loads"));
                // Edit X of the load and the segment of the source: the r and v symbols stay.
                loadTable->item(0, 7)->setText(QStringLiteral("10"));
                application.processEvents();
                sourceTable->item(0, 4)->setText(QStringLiteral("5"));
                application.processEvents();
                const auto symbolsKept = text().contains(QStringLiteral("LD 4 1 3 3 r 10 0"))
                    && text().contains(QStringLiteral("EX 0 1 5 0 v 0"));
                // An expression typed into a load's number cell stays in the deck and shows its
                // value; right-click offers Replace on it and Make Variable on a plain number; a
                // changed variable updates it.
                const auto waitFor = [&](const auto& done) {
                    QElapsedTimer waited;
                    waited.start();
                    while (!done() && waited.elapsed() < 3000) application.processEvents(QEventLoop::AllEvents, 20);
                    return done();
                };
                loadTable->item(0, 8)->setText(QStringLiteral("r * 2"));
                const auto typedKept = waitFor([&] { return text().contains(QStringLiteral("LD 4 1 3 3 r 10 r*2")); })
                    && waitFor([&] { return loadTable->item(0, 8)->text() == QStringLiteral("100"); })
                    && loadTable->item(0, 8)->data(necwb::ui::CellExpressionRole).toString() == QStringLiteral("r*2")
                    && loadTable->item(0, 6)->text() == QStringLiteral("50");
                const auto menuOffers = [&](int column) {
                    QStringList offered;
                    QTimer::singleShot(100, [&offered] {
                        if (auto* menu = qobject_cast<QMenu*>(QApplication::activePopupWidget())) {
                            for (const auto* action : menu->actions()) offered << action->text();
                            menu->close();
                        }
                    });
                    emit loadTable->customContextMenuRequested(
                        loadTable->visualItemRect(loadTable->item(0, column)).center());
                    application.processEvents();
                    return offered;
                };
                const auto typedMenu = menuOffers(8);
                const auto plainMenu = menuOffers(7);
                const auto loadMenus = typedMenu == QStringList{QStringLiteral("Change Variable…"),
                        QStringLiteral("Replace With Current Numeric Value")}
                    && plainMenu == QStringList{QStringLiteral("Make Variable…")};
                // The first variable row is r.
                auto* rValue = mainWindow.findChild<QDoubleSpinBox*>(QStringLiteral("variableValue"));
                const auto setR = [&](double value) {
                    rValue->setValue(value);
                    emit rValue->editingFinished();
                    application.processEvents();
                };
                setR(60.0);
                const auto variableFollowed = waitFor([&] { return loadTable->item(0, 8)->text() == QStringLiteral("120"); });
                setR(50.0);
                const auto loadSymbols = typedKept && loadMenus && variableFollowed
                    && waitFor([&] { return loadTable->item(0, 8)->text() == QStringLiteral("100"); });
                if (!loadSymbols)
                    qWarning() << "load symbols" << typedKept << typedMenu << plainMenu << variableFollowed
                               << loadTable->item(0, 8)->text() << text();
                // A load's segment takes a variable or an expression when it comes to a whole
                // number, and refuses one that does not; the type code takes neither.
                const auto segmentMenu = menuOffers(4);
                const auto typeMenu = menuOffers(2);
                loadTable->item(0, 4)->setText(QStringLiteral("r/25+1"));
                const auto segmentTyped = waitFor([&] { return text().contains(QStringLiteral("LD 4 1 r/25+1 3 r 10 r*2")); })
                    && waitFor([&] { return loadTable->item(0, 4)->text() == QStringLiteral("3"); });
                QString refusal;
                QTimer::singleShot(200, [&refusal] {
                    if (auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) {
                        refusal = box->text();
                        box->close();
                    }
                });
                loadTable->item(0, 5)->setText(QStringLiteral("r/20"));
                waitFor([&] { return !refusal.isEmpty(); });
                application.processEvents();
                const auto segmentSymbols = segmentMenu == QStringList{QStringLiteral("Make Variable…")}
                    && typeMenu.isEmpty() && segmentTyped
                    && refusal == QStringLiteral("r/20 cannot be used here: LD field 4, r/20 = 2.5, must be a whole "
                        "number: it is a tag, segment, count or type code")
                    && text().contains(QStringLiteral("LD 4 1 r/25+1 3 r 10 r*2"))
                    && loadTable->item(0, 5)->text() == QStringLiteral("3");
                if (!segmentSymbols)
                    qWarning() << "segment symbols" << segmentMenu << typeMenu << segmentTyped << refusal << text();
                // A click selects the load in the tree and keeps the table; Return opens nothing,
                // and a double-click edits the cell.
                selectGroup(QStringLiteral("Loads"));
                loadTable->selectRow(0);
                application.processEvents();
                const auto selection = tree->currentItem() == nullptr
                        || tree->currentItem()->parent() == nullptr
                    ? QString{} : tree->currentItem()->parent()->text(0);
                const auto rowSelects = selection == QStringLiteral("Loads") && loadTable->isVisible();
                loadTable->setFocus();
                QTest::keyClick(loadTable, Qt::Key_Return);
                application.processEvents();
                const auto editing = [loadTable] {
                    const auto editors = loadTable->viewport()->findChildren<QLineEdit*>();
                    return std::ranges::any_of(editors, [](const QLineEdit* editor) { return editor->isVisible(); });
                };
                const auto returnQuiet = pageTitle() == QStringLiteral("Loads") && loadTable->isVisible()
                    && !editing();
                loadTable->scrollToItem(loadTable->item(0, 7));
                const QPointF cell = loadTable->visualItemRect(loadTable->item(0, 7)).center();
                for (const auto type : {QEvent::MouseButtonPress, QEvent::MouseButtonRelease,
                         QEvent::MouseButtonDblClick, QEvent::MouseButtonRelease}) {
                    QMouseEvent event(type, cell, loadTable->viewport()->mapToGlobal(cell), Qt::LeftButton,
                        type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton, Qt::NoModifier);
                    QApplication::sendEvent(loadTable->viewport(), &event);
                }
                application.processEvents();
                const auto doubleClickEdits = editing() && pageTitle() == QStringLiteral("Loads");
                if (auto* cellEditor = loadTable->viewport()->findChild<QLineEdit*>())
                    QTest::keyClick(cellEditor, Qt::Key_Escape);
                application.processEvents();
                const auto lineOpensForm = returnQuiet && doubleClickEdits && !editing();
                if (!lineOpensForm) qWarning() << "return/double-click" << returnQuiet << doubleClickEdits << pageTitle()
                    << loadTable->viewport()->findChildren<QWidget*>().size() << QApplication::focusWidget()
                    << loadTable->currentRow() << loadTable->currentColumn() << (loadTable->item(0, 7)->flags() & Qt::ItemIsEditable).toInt();
                emit view->excitationSelected(5);
                application.processEvents();
                const auto geometrySelects = sourceTable->currentRow() == 0
                    && pageTitle() == QStringLiteral("Sources");
                // New cards from every table land with the others, before FR and RP.
                for (const auto& [group, table] : std::initializer_list<std::pair<QString, QWidget*>>{
                         {QStringLiteral("Sources"), sources}, {QStringLiteral("Loads"), loads},
                         {QStringLiteral("Trans. lines"), lines}, {QStringLiteral("Networks"), networks}}) {
                    selectGroup(group);
                    table->findChild<QPushButton*>(QStringLiteral("structuredAddCardButton"))->click();
                    application.processEvents();
                }
                const auto tableAddsPlaced = beforeRun(QStringLiteral("EX 0 1 6 0 1 0"))
                    && beforeRun(QStringLiteral("LD 0 1 1 11 0 0 0"))
                    && beforeRun(QStringLiteral("TL 1 6 2 6 50"))
                    && beforeRun(QStringLiteral("NT 1 6 2 6 0.02"));
                // With the table widened, a right-clicked load and a TL picked by its two ends
                // land before FR and show as their rows, the table still widened.
                selectGroup(QStringLiteral("Loads"));
                expand->click();
                application.processEvents();
                emit view->addLoadRequested(2, 6);
                application.processEvents();
                const auto rowIs = [](QTableWidget* table, const QStringList& fields) {
                    const auto row = table->currentRow();
                    if (row < 0 || table->selectedItems().isEmpty()) return false;
                    for (auto field = 0; field < fields.size(); ++field)
                        if (table->item(row, field + 2)->text() != fields[field]) return false;
                    return true;
                };
                const auto loadAdded = beforeRun(QStringLiteral("LD 4 2 6 6 50 0 0"))
                    && pageTitle() == QStringLiteral("Loads")
                    && rowIs(loadTable, {QStringLiteral("4"), QStringLiteral("2"), QStringLiteral("6")})
                    && split->sizes().value(0) > narrowWidth;
                selectGroup(QStringLiteral("Trans. lines"));
                emit view->transmissionLineEndpointRequested(1, 4);
                emit view->transmissionLineEndpointRequested(2, 4);
                application.processEvents();
                const auto linePicked = beforeRun(QStringLiteral("TL 1 4 2 4 50"))
                    && pageTitle() == QStringLiteral("Transmission lines")
                    && rowIs(lineTable, {QStringLiteral("1"), QStringLiteral("4"), QStringLiteral("2"), QStringLiteral("4")})
                    && split->sizes().value(0) > narrowWidth;
                if (!linePicked) qWarning() << "line picked" << pageTitle() << lineTable->currentRow()
                    << (lineTable->currentRow() >= 0 ? lineTable->item(lineTable->currentRow(), 2)->text() : QString{})
                    << split->sizes().value(0) << narrowWidth << text();
                expand->click();
                application.processEvents();
                // An item picked in the tree is its row in its group's table, selected and in view.
                const auto treeSelectsRow = [&](const QString& group, QTableWidget* table, const QString& title) {
                    auto* groupRow = tree->findItems(group, Qt::MatchExactly).value(0);
                    if (groupRow == nullptr || groupRow->childCount() < 2) return false;
                    auto* item = groupRow->child(groupRow->childCount() - 1);
                    tree->setCurrentItem(item);
                    emit tree->itemClicked(item, 0);
                    application.processEvents();
                    const auto row = table->currentRow();
                    const auto picked = pageTitle() == title && table->isVisible()
                        && row == table->rowCount() - 1 && !table->selectedItems().isEmpty()
                        && table->viewport()->rect().intersects(table->visualItemRect(table->item(row, 0)));
                    if (!picked) qWarning() << "tree row" << group << pageTitle() << row << table->rowCount();
                    return picked;
                };
                auto* wireTable = mainWindow.findChild<QTableWidget*>(QStringLiteral("wireCardTable"));
                const auto treeRows = treeSelectsRow(QStringLiteral("Wires"), wireTable, QStringLiteral("Wires"))
                    && treeSelectsRow(QStringLiteral("Sources"), sourceTable, QStringLiteral("Sources"))
                    && treeSelectsRow(QStringLiteral("Loads"), loadTable, QStringLiteral("Loads"))
                    && treeSelectsRow(QStringLiteral("Trans. lines"), lineTable, QStringLiteral("Transmission lines"))
                    && treeSelectsRow(QStringLiteral("Networks"), networkTable, QStringLiteral("Networks"));
                // The line under the table explains the selected row: a source's volts and the
                // segment it shares, a wire's diameter; nothing with no row selected.
                const auto noteOf = [&](const QString& page) {
                    const auto* note = mainWindow.findChild<QWidget*>(page)->findChild<QLabel*>(QStringLiteral("cardRowNote"));
                    return note == nullptr ? QStringLiteral("?") : note->text();
                };
                treeSelectsRow(QStringLiteral("Sources"), sourceTable, QStringLiteral("Sources"));
                const auto sourceNote = noteOf(QStringLiteral("cardsEX"));
                selectGroup(QStringLiteral("Wires"));
                wireTable->selectRow(0);
                application.processEvents();
                const auto wireNote = noteOf(QStringLiteral("cardsWires"));
                selectGroup(QStringLiteral("Ground"));
                selectGroup(QStringLiteral("Wires"));
                const auto notesFollow = sourceNote.startsWith(QString::fromUtf8("1 V ∠ 0°"))
                    && sourceNote.contains(QStringLiteral(" · "))
                    && wireNote.startsWith(QString::fromUtf8("Ø 0.002 m")) && wireNote.contains(QStringLiteral("long"))
                    && noteOf(QStringLiteral("cardsWires")).isEmpty();
                if (!notesFollow) qWarning() << "row notes" << sourceNote << wireNote << noteOf(QStringLiteral("cardsWires"));
                // With nothing in the pane, the header folds the variables to one line with Live
                // still there, and back.
                // A new name typed into a wire cell asks for its value under the cell, starting
                // at the number it replaces: Create adds it after the SY cards, Esc changes nothing.
                selectGroup(QStringLiteral("Wires"));
                auto* wireCells = mainWindow.findChild<QTableWidget*>(QStringLiteral("wireCardTable"));
                const auto typeName = [&](int row, int column, const QString& name, bool create) {
                    QString guess;
                    QTimer::singleShot(100, [&guess, create] {
                        auto* box = qobject_cast<QDialog*>(QApplication::activePopupWidget());
                        if (box == nullptr) return;
                        guess = box->findChild<QLineEdit*>(QStringLiteral("symbolValue"))->text();
                        if (create) box->findChild<QPushButton*>(QStringLiteral("symbolCreate"))->click();
                        else box->reject();
                    });
                    wireCells->item(row, column)->setText(name);
                    application.processEvents();
                    return guess;
                };
                const auto created = typeName(1, 2, QStringLiteral("len"), true) == QStringLiteral("0.3")
                    && text().startsWith(QStringLiteral("SY r=50, v=1\nSY len=0.3\nGW 1"))
                    && text().contains(QStringLiteral("GW 2 11 len -0.5"));
                const auto deckBefore = text();
                const auto cancelled = typeName(0, 4, QStringLiteral("w"), false) == QStringLiteral("0")
                    && text() == deckBefore && wireCells->item(0, 4)->text() == QStringLiteral("0");
                const auto namesTyped = created && cancelled;
                // In the narrow column a new name's box, Create too, stays inside the table.
                selectGroup(QStringLiteral("Sources"));
                auto realColumn = -1;
                for (auto column = 0; column < sourceTable->columnCount(); ++column)
                    if (sourceTable->horizontalHeaderItem(column)->text() == QStringLiteral("Real V")) realColumn = column;
                QRect boxShown, createShown, viewportShown, cellShown;
                auto boxPastCell = false;
                if (realColumn >= 0) {
                    sourceTable->scrollToItem(sourceTable->item(0, realColumn));
                    viewportShown = QRect(sourceTable->viewport()->mapToGlobal(QPoint(0, 0)),
                        sourceTable->viewport()->size());
                    const auto cell = sourceTable->visualItemRect(sourceTable->item(0, realColumn));
                    cellShown = QRect(sourceTable->viewport()->mapToGlobal(cell.topLeft()), cell.size());
                    const auto cellLeft = cellShown.left();
                    QTimer::singleShot(100, [&] {
                        auto* box = qobject_cast<QDialog*>(QApplication::activePopupWidget());
                        if (box == nullptr) return;
                        auto* create = box->findChild<QPushButton*>(QStringLiteral("symbolCreate"));
                        boxShown = box->frameGeometry();
                        createShown = QRect(create->mapToGlobal(QPoint(0, 0)), create->size());
                        boxPastCell = cellLeft + box->width() > viewportShown.right();
                        box->reject();
                    });
                    sourceTable->item(0, realColumn)->setText(QStringLiteral("newname/2"));
                    application.processEvents();
                }
                // Inside the table from side to side, and under the cell, or over it when the
                // screen has no room below; a short table leaves the box hanging past its rows.
                const auto across = [&viewportShown](const QRect& shown) {
                    return shown.left() >= viewportShown.left() && shown.right() <= viewportShown.right();
                };
                const auto boxInside = !boxShown.isEmpty() && across(boxShown) && across(createShown)
                    && (boxShown.top() > cellShown.bottom() || boxShown.bottom() < cellShown.top())
                    && !text().contains(QStringLiteral("newname"));
                if (!boxInside || !boxPastCell)
                    qWarning() << "symbol box" << boxShown << createShown << viewportShown << cellShown << boxPastCell;
                // Clicking rows in Wires and Sources selects their items in the tree, which keeps
                // the height it opened with, and the table stays where it was.
                const auto clickRows = [&](QTableWidget* table) {
                    const auto at = table->mapTo(&mainWindow, QPoint(0, 0));
                    auto still = true;
                    for (auto row = 0; row < table->rowCount(); ++row) {
                        QTest::mouseClick(table->viewport(), Qt::LeftButton, {},
                            table->visualItemRect(table->item(row, 0)).center());
                        application.processEvents();
                        still = still && table->isVisible() && table->mapTo(&mainWindow, QPoint(0, 0)) == at
                            && tree->height() == openedTreeHeight && tree->currentItem() != nullptr
                            && tree->currentItem()->parent() != nullptr;
                    }
                    return still;
                };
                selectGroup(QStringLiteral("Wires"));
                const auto wiresStill = clickRows(wireCells);
                selectGroup(QStringLiteral("Sources"));
                const auto sourcesStill = clickRows(sourceTable);
                const auto treeKeepsHeight = wiresStill && sourcesStill && openedTreeHeight > 0;
                if (!treeKeepsHeight) qWarning() << "tree height" << wiresStill << sourcesStill << openedTreeHeight << tree->height();
                selectGroup(QStringLiteral("Wires"));
                // A wire picked in the table is selected in the tree; clicking it there keeps the table.
                wireCells->selectRow(0);
                application.processEvents();
                auto* wireRow = tree->findItems(QStringLiteral("Wire 1"), Qt::MatchExactly | Qt::MatchRecursive).value(0);
                const auto tableKept = wireRow != nullptr && tree->currentItem() == wireRow
                    && pageTitle() == QStringLiteral("Wires");
                if (wireRow != nullptr) emit tree->itemClicked(wireRow, 0);
                application.processEvents();
                const auto wireOpened = tableKept && pageTitle() == QStringLiteral("Wires")
                    && wireCells->currentRow() == 0;
                if (!wireOpened) qWarning() << "wire click" << tableKept << pageTitle();
                selectGroup(QStringLiteral("Deck"));
                QMouseEvent click(QEvent::MouseButtonRelease, QPointF(5, 5), header->mapToGlobal(QPointF(5, 5)),
                    Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
                QApplication::sendEvent(header, &click);
                application.processEvents();
                const auto folded = section->height() <= header->height() + 2 && live->isVisible()
                    && settings.value(QStringLiteral("variables/folded")).toBool();
                QApplication::sendEvent(header, &click);
                application.processEvents();
                const auto unfolded = section->height() > header->height() + 2
                    && !settings.value(QStringLiteral("variables/folded")).toBool();
                // New empties the pane, and the Variables bar sits right under the tree, folded
                // or not, with the spare height below it.
                deck->document()->setModified(false);
                mainWindow.findChild<QAction*>(QStringLiteral("newModelAction"))->trigger();
                application.processEvents();
                const auto* pane = mainWindow.findChild<QWidget*>(QStringLiteral("propertiesPane"));
                const auto underTree = [&] {
                    return section->geometry().top() == tree->geometry().bottom() + 1
                        && section->geometry().bottom() < section->parentWidget()->height() - 1;
                };
                const auto unfoldedUnder = underTree();
                QApplication::sendEvent(header, &click);
                application.processEvents();
                const auto foldedUnder = underTree() && section->height() <= header->height() + 2;
                QApplication::sendEvent(header, &click);
                application.processEvents();
                const auto newEmpties = pane->isHidden() && tree->selectedItems().isEmpty()
                    && unfoldedUnder && foldedUnder;
                if (!newEmpties)
                    qWarning() << "new" << pane->isHidden() << tree->selectedItems().size() << unfoldedUnder
                               << foldedUnder << tree->geometry() << section->geometry();
                cardTables = bottomPanelPlain && groupShows && widened && narrowedAgain && pageWidening
                    && familyRefits && treeAddOpensForm
                    && symbolsKept && loadSymbols && segmentSymbols && rowSelects && lineOpensForm && geometrySelects
                    && tableAddsPlaced && loadAdded && linePicked && namesTyped && boxInside && boxPastCell
                    && treeKeepsHeight && wireOpened && folded && unfolded && treeWholeRows && treeRows
                    && notesFollow && newEmpties;
                if (!cardTables) {
                    qWarning() << "card tables" << bottomPanelPlain << groupShows << widened << pageWidening
                               << familyRefits << treeAddOpensForm
                               << narrowWidth << wideWidth << narrowedAgain << symbolsKept
                               << rowSelects << selection << lineOpensForm << geometrySelects
                               << pageTitle() << tableAddsPlaced << loadAdded << linePicked
                               << namesTyped << folded << unfolded << text();
                }
            }
            if (deck != nullptr) deck->document()->setModified(false);
            mainWindow.close();
        }
        settings.setValue(QStringLiteral("files/recentModels"), savedRecent);
        settings.remove(QStringLiteral("ui/bottomPanel"));
        settings.remove(QStringLiteral("variables/folded"));
        settings.remove(QStringLiteral("mainWindow/v2"));
        settings.sync();
    }
    if (!cardTables)
        return NECWB_SMOKE_FAILURE("card tables in the pane, expand, placement and folding");
    return 0;
}

auto modelTree(QApplication& application) -> int
{
    necwb::model::AntennaModel antenna;
    antenna.addWire({1, {0.0, 0.0, -0.5}, {0.0, 0.0, 0.5}, 11, 0.001, 1});
    // The model tree: group summaries, a row per item, the studies with Run buttons, and
    // selection that the window can hold back while an edit is unfinished.
    necwb::ui::ModelColumn modelColumn;
    auto* modelTree = modelColumn.tree();
    auto* propertiesPane = modelColumn.pane();
    using Study = necwb::ui::ModelTree::Study;
    using StudyState = necwb::ui::ModelTree::StudyState;
    using necwb::ui::ModelNode;
    using necwb::ui::ModelSelection;
    const auto modelTreeCompact = hasCompactMargins(modelColumn, 0);
    modelColumn.resize(460, 700);
    necwb::model::ModelSetup setup;
    setup.frequency = {0, 3, 14.0, 0.1, 1};
    setup.excitations = {{0, 1, 6, 1.0, 0.0, 3}};
    setup.radiationPatterns = {{19, 37, 0.0, 0.0, 5.0, 10.0, 5}};
    const auto modelTreeDocument = necwb::nec::NecParser{}.parse(
        "GW 1 11 0 0 -.5 0 0 .5 .001\nGE 0\nEX 0 1 6 0 1 0\n"
        "FR 0 3 0 0 14 .1\nRP 0 19 37 1000 0 0 5 10\nEN\n");
    modelTree->setModel(antenna, setup, modelTreeDocument);
    std::vector<ModelNode> addedTo;
    modelTree->setAddCallback([&](ModelNode node) { addedTo.push_back(node); });
    QAction averageGainAction(QStringLiteral("Run Average Gain Test…"), &modelColumn),
        convergenceAction(QStringLiteral("Segmentation Convergence…"), &modelColumn);
    // Run calls the tree's own callback, not the menu command that also opens the view.
    auto treeAverageGainTriggered = false, treeConvergenceTriggered = false, menuTriggered = false;
    modelTree->setStudyAction(Study::AverageGain, &averageGainAction,
        [&] { treeAverageGainTriggered = true; });
    modelTree->setStudyAction(Study::Convergence, &convergenceAction,
        [&] { treeConvergenceTriggered = true; });
    for (auto* action : {&averageGainAction, &convergenceAction})
        QObject::connect(action, &QAction::triggered, [&] { menuTriggered = true; });
    std::vector<ModelSelection> reportedSelections;
    std::optional<ModelSelection> activatedSelection;
    auto allowSelectionChange = true;
    modelTree->setSelectionChangingCallback([&](const ModelSelection&) { return allowSelectionChange; });
    modelTree->setSelectionChangedCallback(
        [&](const ModelSelection& selection) { reportedSelections.push_back(selection); });
    modelTree->setActivatedCallback(
        [&](const ModelSelection& selection) { activatedSelection = selection; });
    modelColumn.show();
    application.processEvents();
    const auto group = [modelTree](const QString& name) -> QTreeWidgetItem* {
        for (auto index = 0; index < modelTree->topLevelItemCount(); ++index)
            if (modelTree->topLevelItem(index)->text(0) == name) return modelTree->topLevelItem(index);
        return nullptr;
    };
    const auto summary = [&group](const QString& name) {
        const auto* item = group(name);
        return item == nullptr ? QString{} : item->text(1);
    };
    QStringList groupNames;
    for (auto index = 0; index < modelTree->topLevelItemCount(); ++index)
        groupNames.append(modelTree->topLevelItem(index)->text(0));
    const auto modelTreeGroups = groupNames == QStringList{QStringLiteral("Frequency"),
        QStringLiteral("Wires"), QStringLiteral("Sources"), QStringLiteral("Loads"),
        QStringLiteral("Trans. lines"), QStringLiteral("Networks"), QStringLiteral("Ground"),
        QStringLiteral("Requests"), QStringLiteral("Z0"), QStringLiteral("Feed"), QStringLiteral("Other"),
        QStringLiteral("Variables"), QStringLiteral("Deck"), QStringLiteral("Validation")};
    // Counts only, the detail in tooltips; an empty group is its name alone, dim.
    const auto dim = modelTree->palette().color(QPalette::PlaceholderText);
    const auto* loadsGroup = group(QStringLiteral("Loads"));
    const auto modelTreeSummaries = summary(QStringLiteral("Wires")) == QStringLiteral("1")
        && group(QStringLiteral("Wires"))->toolTip(1) == QStringLiteral("1 wire · 11 segments")
        && summary(QStringLiteral("Sources")) == QStringLiteral("1")
        && summary(QStringLiteral("Other")) == QStringLiteral("3")
        && group(QStringLiteral("Other"))->toolTip(0) == QStringLiteral("3 cards: GE, FR, RP")
        && summary(QStringLiteral("Deck")) == QStringLiteral("6")
        && summary(QStringLiteral("Loads")).isEmpty() && loadsGroup->foreground(0).color() == dim
        && loadsGroup->toolTip(0) == QStringLiteral("No loads. Right-click to add a load.")
        && group(QStringLiteral("Wires"))->foreground(0).color() != dim
        && group(QStringLiteral("Wires"))->childCount() == 1
        && group(QStringLiteral("Wires"))->child(0)->text(0) == QStringLiteral("Wire 1")
        && group(QStringLiteral("Sources"))->childCount() == 1
        && group(QStringLiteral("Validation"))->childCount() == 2;
    // Right-click Add on an empty group, on a row of a full one, and none on Deck.
    const auto rightClick = [&](QTreeWidgetItem* item) {
        QTimer::singleShot(0, [] {
            if (auto* menu = qobject_cast<QMenu*>(QApplication::activePopupWidget()))
                if (!menu->actions().isEmpty()) menu->actions().front()->trigger();
            if (auto* menu = qobject_cast<QMenu*>(QApplication::activePopupWidget())) menu->close();
        });
        emit modelTree->customContextMenuRequested(modelTree->visualItemRect(item).center());
        application.processEvents();
    };
    group(QStringLiteral("Sources"))->setExpanded(true);
    rightClick(group(QStringLiteral("Loads")));
    rightClick(group(QStringLiteral("Sources"))->child(0));
    rightClick(group(QStringLiteral("Deck")));
    group(QStringLiteral("Sources"))->setExpanded(false);
    const auto treeAdds = addedTo == std::vector{ModelNode::Loads, ModelNode::Sources};
    if (!modelTreeSummaries || !treeAdds) {
        QStringList shown;
        for (auto index = 0; index < modelTree->topLevelItemCount(); ++index)
            shown << modelTree->topLevelItem(index)->text(0) + QLatin1Char('=')
                    + modelTree->topLevelItem(index)->text(1) + QLatin1Char('/')
                    + modelTree->topLevelItem(index)->toolTip(0);
        qWarning() << "model tree" << shown << addedTo.size();
    }
    // The setup rows show their values, the detail in tooltips.
    const auto setupRowsShown = summary(QStringLiteral("Frequency")) == QStringLiteral("14–14.2 MHz · 3 pts")
        && summary(QStringLiteral("Ground")) == QStringLiteral("Free space")
        && summary(QStringLiteral("Requests")) == QStringLiteral("Pattern 19×37")
        && summary(QStringLiteral("Z0")) == QStringLiteral("50 Ω")
        && summary(QStringLiteral("Feed")) == QStringLiteral("none")
        && group(QStringLiteral("Z0"))->toolTip(0) == QStringLiteral("Reference impedance for SWR: the default 50 Ω")
        && group(QStringLiteral("Ground"))->foreground(0).color() != dim;
    modelTree->setStudyStatus(Study::AverageGain, StudyState::Complete,
        QStringLiteral("1.000 @ 14.100 MHz"));
    modelTree->setStudyStatus(Study::Convergence, StudyState::Stale);
    const auto* averageGainState = modelTree->findChild<QLabel*>(
        QStringLiteral("modelTreeAverageGainState"));
    const auto* convergenceState = modelTree->findChild<QLabel*>(
        QStringLiteral("modelTreeConvergenceState"));
    // Only a finished study can go stale.
    const auto studiesShown = averageGainState->text() == QStringLiteral("1.000 @ 14.100 MHz")
        && convergenceState->text() == QStringLiteral("not run");
    const auto widthBeforeLongStudy = modelTree->minimumSizeHint().width();
    const auto longStudy = QStringLiteral(
        "Not yet stable across two consecutive refinements. Review the trend or add levels.");
    modelTree->setStudyStatus(Study::Convergence, StudyState::Complete, longStudy);
    application.processEvents();
    const auto longStudyKeepsWidth = modelTree->minimumSizeHint().width() == widthBeforeLongStudy
        && convergenceState->toolTip() == longStudy;
    modelTree->clearStudy(Study::AverageGain);
    const auto studyCleared = averageGainState->text() == QStringLiteral("not run");
    for (const auto* name : {"modelTreeAverageGainRun", "modelTreeConvergenceRun"}) {
        if (auto* run = modelTree->findChild<QToolButton*>(QString::fromLatin1(name))) run->click();
    }
    // Clicking a study's result line opens it, like clicking its name.
    activatedSelection.reset();
    modelTree->scrollToItem(group(QStringLiteral("Validation"))->child(1));
    application.processEvents();
    QTest::mouseClick(const_cast<QLabel*>(convergenceState), Qt::LeftButton);
    application.processEvents();
    const auto studyRunButtons = treeAverageGainTriggered && treeConvergenceTriggered
        && !menuTriggered && activatedSelection
        && activatedSelection->node == ModelNode::Convergence;
    if (!studyRunButtons)
        qWarning() << "tree studies" << treeAverageGainTriggered << treeConvergenceTriggered
                   << menuTriggered << activatedSelection.has_value();
    // A row picked by the user is reported; one picked by the window is not.
    const auto fittedHeight = modelTree->height();
    group(QStringLiteral("Wires"))->setExpanded(true);
    application.processEvents();
    // Whole rows, no more than it was fitted to, and no taller once a group opens.
    const auto rowPixels = modelTree->heightForRows(1) - modelTree->heightForRows(0);
    const auto treeKeepsHeight = fittedHeight > 0 && rowPixels > 0
        && (fittedHeight - modelTree->heightForRows(0)) % rowPixels == 0
        && fittedHeight <= modelTree->heightForRows(modelTree->fittedRows())
        && modelTree->height() == fittedHeight;
    modelTree->setCurrentItem(group(QStringLiteral("Wires"))->child(0));
    const auto wireReported = !reportedSelections.empty()
        && reportedSelections.back() == ModelSelection{ModelNode::Wire, 1};
    allowSelectionChange = false;
    modelTree->setCurrentItem(group(QStringLiteral("Deck")));
    const auto selectionHeld = modelTree->currentSelection()
        && *modelTree->currentSelection() == ModelSelection{ModelNode::Wire, 1};
    allowSelectionChange = true;
    const auto reportedBefore = reportedSelections.size();
    modelTree->select({ModelNode::Source, -1, 3});
    const auto windowSelectionQuiet = reportedSelections.size() == reportedBefore
        && modelTree->currentSelection()
        && *modelTree->currentSelection() == ModelSelection{ModelNode::Source, -1, 3};
    modelTree->setModel(antenna, setup, modelTreeDocument);
    const auto selectionSurvivesRebuild = modelTree->currentSelection()
        && *modelTree->currentSelection() == ModelSelection{ModelNode::Source, -1, 3};
    modelTree->setCurrentItem(group(QStringLiteral("Deck")));
    emit modelTree->itemClicked(group(QStringLiteral("Deck")), 0);
    const auto deckActivated = activatedSelection
        && activatedSelection->node == ModelNode::Deck;
    QImage modelTreeImage(460, 700, QImage::Format_ARGB32_Premultiplied);
    modelTreeImage.fill(Qt::transparent); QPainter modelTreePainter(&modelTreeImage);
    modelColumn.render(&modelTreePainter); modelTreePainter.end();
    const auto modelTreeStateVisible = modelTreeGroups && modelTreeSummaries && studiesShown
        && studyCleared && studyRunButtons && treeAdds && setupRowsShown;
    // The properties pane: leaving applies a valid edit, an invalid one asks first, Enter
    // applies and Esc reverts. A page marks its unapplied edits on its Apply button.
    auto* editPage = new QWidget;
    auto* editValue = new QLineEdit(QStringLiteral("1"), editPage);
    auto* editApply = new QPushButton(QStringLiteral("Apply"), editPage);
    auto* editLayout = new QVBoxLayout(editPage);
    editLayout->addWidget(editValue);
    editLayout->addWidget(editApply);
    auto applications = 0;
    QString appliedValue = editValue->text();
    QObject::connect(editApply, &QPushButton::clicked, editApply, [&] {
        bool number{};
        static_cast<void>(editValue->text().toDouble(&number));
        if (!number) return;
        ++applications;
        appliedValue = editValue->text();
        necwb::ui::setPendingEditIndicator(editApply, false);
    });
    propertiesPane->setDiscardCallback([&](QWidget* page) {
        if (page != editPage) return;
        editValue->setText(appliedValue);
        necwb::ui::setPendingEditIndicator(editApply, false);
    });
    const auto editTo = [&](const QString& text) {
        editValue->setText(text);
        necwb::ui::setPendingEditIndicator(editApply, true);
    };
    modelColumn.showPage(editPage, QStringLiteral("Page"));
    application.processEvents();
    editTo(QStringLiteral("0.75"));
    const auto validEditApplied = propertiesPane->commitPendingEdits() && applications == 1
        && appliedValue == QStringLiteral("0.75");
    const auto answerInvalidEdit = [](QMessageBox::StandardButton answer) {
        QTimer::singleShot(0, [answer] {
            if (auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget()))
                box->button(answer)->click();
        });
    };
    editTo(QStringLiteral("x"));
    answerInvalidEdit(QMessageBox::Cancel);
    const auto invalidEditHeld = !propertiesPane->commitPendingEdits()
        && editApply->property("pendingChanges").toBool() && applications == 1;
    answerInvalidEdit(QMessageBox::Discard);
    const auto invalidEditDiscarded = propertiesPane->commitPendingEdits()
        && editValue->text() == QStringLiteral("0.75") && applications == 1;
    editTo(QStringLiteral("0.6"));
    QKeyEvent enter(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
    QApplication::sendEvent(propertiesPane, &enter);
    const auto enterApplies = applications == 2 && appliedValue == QStringLiteral("0.6");
    editTo(QStringLiteral("0.9"));
    QKeyEvent escape(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
    QApplication::sendEvent(propertiesPane, &escape);
    const auto escapeReverts = applications == 2 && editValue->text() == QStringLiteral("0.6");
    modelColumn.showPage(nullptr, {});
    application.processEvents();
    const auto paneHides = propertiesPane->isHidden() && propertiesPane->currentPage() == nullptr;
    // With the pane empty the variables take the free height: every row, no scroll bar.
    std::vector<necwb::nec::SymbolDefinition> manyVariables;
    for (auto index = 1; index <= 8; ++index)
        manyVariables.push_back({"v" + std::to_string(index), "1", 1.0, static_cast<std::size_t>(index)});
    auto* columnVariables = modelColumn.variables();
    columnVariables->setVariables(manyVariables);
    application.processEvents();
    const auto* variablesScroll = columnVariables->findChild<QScrollArea*>();
    const auto allRowsShown = [&] {
        return variablesScroll != nullptr && variablesScroll->verticalScrollBar()->maximum() == 0
            && columnVariables->height() >= columnVariables->unfoldedHeight();
    };
    const auto rowsWithPaneEmpty = allRowsShown();
    // So they do beside a short page, which needs only its own height.
    modelColumn.showPage(editPage, QStringLiteral("Page"));
    application.processEvents();
    const auto variablesTakeFreeHeight = rowsWithPaneEmpty && allRowsShown()
        && !propertiesPane->isHidden();
    modelColumn.showPage(nullptr, {});
    if (!variablesTakeFreeHeight)
        qWarning() << "variables with the pane empty" << rowsWithPaneEmpty << columnVariables->height()
                   << columnVariables->unfoldedHeight() << columnVariables->sizeHint()
                   << columnVariables->maximumHeight() << modelColumn.height()
                   << modelTree->height();
    columnVariables->setVariables({});
    // A cell edit changes only its own field: the others keep their exact values, even in a
    // deck unit that does not round-trip, such as inches.
    necwb::model::AntennaModel preciseModel;
    preciseModel.addWire({4, {0.1234567890123457, 0.0, -0.5}, {0.1, 0.0, 0.5}, 11, 0.00123456, 1});
    necwb::ui::WireCardEditor preciseTable;
    preciseTable.setDeckScale(0.0254, QStringLiteral("in"));
    preciseTable.setModel(preciseModel);
    std::optional<necwb::model::Wire> preciseApplied;
    QObject::connect(&preciseTable, &necwb::ui::WireCardEditor::wireEdited,
        [&preciseApplied](const auto&, const necwb::model::Wire& updated) { preciseApplied = updated; });
    if (auto* cells = preciseTable.findChild<QTableWidget*>(QStringLiteral("wireCardTable")))
        cells->item(0, 7)->setText(QStringLiteral("20"));
    application.processEvents();
    const auto& preciseWire = preciseModel.wires().front();
    const auto untouchedFieldsExact = preciseApplied && preciseApplied->start == preciseWire.start
        && preciseApplied->end.x == preciseWire.end.x && preciseApplied->end.y == preciseWire.end.y
        && preciseApplied->radius == preciseWire.radius && preciseApplied->segments == 11
        && std::abs(preciseApplied->end.z - 20 * 0.0254) < 1.0e-12;
    // The variables: a slider for each plain number and the value of each formula. A drag,
    // a typed value or a burst of steps is one change.
    necwb::ui::VariablesSection variablesSection;
    std::vector<std::pair<std::string, double>> variableChanges;
    std::vector<std::pair<QString, necwb::ui::VariablesSection::Range>> rangeChanges;
    std::optional<necwb::ui::VariablesSection::Range> optimizerRange;
    variablesSection.setValueChangedCallback([&](const necwb::nec::SymbolDefinition& variable,
                                                 double value) {
        variableChanges.emplace_back(variable.name, value);
    });
    variablesSection.setRangeChangedCallback([&](const QString& name, const auto& range) {
        rangeChanges.emplace_back(name, range);
    });
    variablesSection.setRangeProvider([&](const QString& name) {
        return name == QStringLiteral("len") ? optimizerRange : std::nullopt;
    });
    variablesSection.setVariables({{"len", "0.5", 0.5, 1}, {"twice", "len*2", 1.0, 1},
        {"offset", "0", 0.0, 2}});
    variablesSection.resize(460, 200);
    variablesSection.show();
    application.processEvents();
    const auto variableSliders = variablesSection.findChildren<QSlider*>(
        QStringLiteral("variableSlider"));
    const auto variableBoxes = variablesSection.findChildren<QDoubleSpinBox*>(
        QStringLiteral("variableValue"));
    const auto* formula = variablesSection.findChild<QLabel*>(QStringLiteral("variableFormula"));
    const auto variablesShown = variableSliders.size() == 2 && variableBoxes.size() == 2
        && formula != nullptr && formula->text() == QStringLiteral("= len*2 → 1.000")
        // ±25% around 0.5, and -1 to 1 around zero: both start in the middle.
        && variableSliders[0]->value() == 500 && variableSliders[1]->value() == 500;
    auto* lengthSlider = variableSliders.value(0);
    auto* lengthBox = variableBoxes.value(0);
    if (lengthSlider == nullptr || lengthBox == nullptr)
        return NECWB_SMOKE_FAILURE("variable controls");
    lengthSlider->setSliderDown(true);
    lengthSlider->setValue(600);
    lengthSlider->setValue(800);
    application.processEvents();
    const auto noChangeDuringDrag = variableChanges.empty()
        && std::abs(lengthBox->value() - 0.575) < 1.0e-12;
    lengthSlider->setSliderDown(false);
    application.processEvents();
    const auto dragIsOneChange = variableChanges.size() == 1
        && variableChanges.back() == std::pair{std::string{"len"}, 0.575};
    lengthBox->setValue(0.55);
    emit lengthBox->editingFinished();
    application.processEvents();
    const auto typedValueChanges = variableChanges.size() == 2
        && variableChanges.back().second == 0.55;
    lengthSlider->setValue(510);
    lengthSlider->setValue(520);
    application.processEvents();
    const auto stepsWait = variableChanges.size() == 2;
    QEventLoop stepPause;
    QTimer::singleShot(600, &stepPause, &QEventLoop::quit);
    stepPause.exec();
    const auto stepsAreOneChange = variableChanges.size() == 3
        && std::abs(variableChanges.back().second - 0.505) < 1.0e-12;
    optimizerRange = necwb::ui::VariablesSection::Range{0.4, 0.9};
    variablesSection.refreshRanges();
    const auto optimizerRangeUsed = lengthSlider->value() == 200;
    QTimer::singleShot(0, [] {
        auto* popup = QApplication::activePopupWidget();
        if (popup == nullptr) return;
        auto* minimum = popup->findChild<QDoubleSpinBox*>(QStringLiteral("variableRangeMinimum"));
        auto* maximum = popup->findChild<QDoubleSpinBox*>(QStringLiteral("variableRangeMaximum"));
        auto* set = popup->findChild<QPushButton*>(QStringLiteral("variableRangeSet"));
        if (minimum == nullptr || maximum == nullptr || set == nullptr) return;
        minimum->setValue(-2.0);
        maximum->setValue(2.0);
        set->click();
    });
    if (auto* rangeButton = variablesSection.findChildren<QToolButton*>(
            QStringLiteral("variableRange")).value(1))
        rangeButton->click();
    const auto rangeEditReported = rangeChanges.size() == 1
        && rangeChanges.front().first == QStringLiteral("offset")
        && rangeChanges.front().second == necwb::ui::VariablesSection::Range{-2.0, 2.0}
        && variableSliders[1]->value() == 500;
    // Reset: saving keeps the opened values, and a variable added since keeps its first value.
    variablesSection.markBaseline();
    variablesSection.setVariables({{"len", "0.5", 0.5, 1}, {"twice", "len*2", 1.0, 1},
        {"offset", "0", 0.0, 2}, {"w", "1", 1.0, 1}});
    variablesSection.setVariables({{"len", "0.6", 0.6, 1}, {"twice", "len*2", 1.2, 1},
        {"offset", "0", 0.0, 2}, {"w", "2", 2.0, 1}});
    const auto* variablesReset = variablesSection.findChild<QToolButton*>(
        QStringLiteral("variablesReset"));
    const auto resetKeepsAdded = variablesReset != nullptr && variablesReset->isEnabled()
        && variablesReset->toolTip().contains(QStringLiteral("len 0.6 → 0.5"))
        && variablesReset->toolTip().contains(QStringLiteral("w 2 → 1"));
    // The toolbar: one row with the engine; Configure… is a command, not an engine.
    QMenu recentModels;
    QAction toolOpen(QStringLiteral("&Open…")), toolSave(QStringLiteral("&Save")),
        toolRun(QStringLiteral("&Run Analysis")), toolStop(QStringLiteral("S&top")),
        toolSweep(QStringLiteral("Quick Frequency &Sweep…")), toolCheck(QStringLiteral("&Check Model")),
        toolOptimize(QStringLiteral("&Optimize"));
    necwb::ui::WorkbenchToolBar toolBar({.open = &toolOpen, .recentModels = &recentModels,
        .save = &toolSave, .run = &toolRun, .stop = &toolStop, .sweep = &toolSweep,
        .check = &toolCheck, .optimize = &toolOptimize});
    QString selectedBackend;
    auto configureRequested = false;
    toolBar.setBackendSelectedCallback([&](const QString& id) { selectedBackend = id; });
    toolBar.setConfigureCallback([&] { configureRequested = true; });
    // Only the engine in use is named for where it was found.
    // Every engine under its own label, side by side, whichever is in use.
    const QHash<QString, QString> bundledLabels{{QStringLiteral("nec2"), QStringLiteral("nec2c 1.3.3 (bundled)")},
        {QStringLiteral("opennec"), QStringLiteral("OpenNEC 2.5.0 (bundled)")}};
    toolBar.setBackend(QStringLiteral("nec2"), bundledLabels,
        QStringLiteral("nec2c 1.3.3 (55be1e0) · bundled · /opt/nec2c"));
    auto* backend = toolBar.findChild<QComboBox*>(QStringLiteral("toolBarBackend"));
    const auto bundledNamed = backend != nullptr
        && backend->itemText(backend->findData(QStringLiteral("nec2"))) == QStringLiteral("nec2c 1.3.3 (bundled)")
        && backend->itemText(backend->findData(QStringLiteral("opennec"))) == QStringLiteral("OpenNEC 2.5.0 (bundled)")
        && backend->itemText(backend->findData(QStringLiteral("nec2dxs"))) == QStringLiteral("4nec2 NEC2dXS")
        && backend->toolTip().contains(QStringLiteral("1.3.3 (55be1e0) · bundled"));
    toolBar.setBackend(QStringLiteral("opennec"), {{QStringLiteral("opennec"), QStringLiteral("OpenNEC")}},
        QStringLiteral("OpenNEC · not found"));
    auto* toolOpenButton = toolBar.findChild<QToolButton*>(QStringLiteral("toolBarOpen"));
    const auto backendShownQuietly = bundledNamed
        && backend->currentData().toString() == QStringLiteral("opennec") && selectedBackend.isEmpty()
        && backend->itemText(backend->findData(QStringLiteral("nec2"))) == QStringLiteral("NEC-2 / nec2c")
        && backend->toolTip().contains(QStringLiteral("not found"));
    if (backend != nullptr) {
        emit backend->activated(backend->findData(QStringLiteral("nec2dxs")));
        emit backend->activated(backend->count() - 1);
    }
    const auto toolBarValid = backendShownQuietly && selectedBackend == QStringLiteral("nec2dxs")
        && configureRequested && backend->currentData().toString() == QStringLiteral("nec2dxs")
        && toolOpenButton != nullptr && toolOpenButton->menu() == &recentModels
        && toolRun.iconText() == QStringLiteral("Run") && toolRun.text() == QStringLiteral("&Run Analysis");
    const std::array modelTreeChecks{std::pair{"groups", modelTreeGroups},
        std::pair{"summaries", modelTreeSummaries}, std::pair{"studies", studiesShown},
        std::pair{"long study keeps width", longStudyKeepsWidth},
        std::pair{"study cleared", studyCleared}, std::pair{"study run buttons", studyRunButtons},
        std::pair{"tree keeps height", treeKeepsHeight}, std::pair{"wire reported", wireReported},
        std::pair{"selection held", selectionHeld},
        std::pair{"window selection quiet", windowSelectionQuiet},
        std::pair{"selection survives rebuild", selectionSurvivesRebuild},
        std::pair{"deck activated", deckActivated}, std::pair{"tree adds", treeAdds},
        std::pair{"setup rows", setupRowsShown},
        std::pair{"valid edit applied", validEditApplied},
        std::pair{"invalid edit held", invalidEditHeld},
        std::pair{"invalid edit discarded", invalidEditDiscarded},
        std::pair{"enter applies", enterApplies}, std::pair{"escape reverts", escapeReverts},
        std::pair{"pane hides", paneHides}, std::pair{"variables shown", variablesShown},
        std::pair{"variables take the free height", variablesTakeFreeHeight},
        std::pair{"no change during drag", noChangeDuringDrag},
        std::pair{"drag is one change", dragIsOneChange},
        std::pair{"typed value changes", typedValueChanges}, std::pair{"steps wait", stepsWait},
        std::pair{"steps are one change", stepsAreOneChange},
        std::pair{"optimizer range used", optimizerRangeUsed},
        std::pair{"range edit reported", rangeEditReported},
        std::pair{"reset keeps added variables", resetKeepsAdded},
        std::pair{"untouched fields exact", untouchedFieldsExact},
        std::pair{"toolbar", toolBarValid}};
    for (const auto& [name, passed] : modelTreeChecks) {
        if (passed) continue;
        std::fprintf(stderr, "model tree %s failed: groups \"%s\", wires \"%s\"\n", name,
            qUtf8Printable(groupNames.join(QStringLiteral(", "))),
            qUtf8Printable(summary(QStringLiteral("Wires"))));
        return NECWB_SMOKE_FAILURE("model tree");
    }
    const auto passed = !modelTreeImage.isNull()
        && modelTreeStateVisible
        && modelTreeCompact;
    if (!passed) return NECWB_SMOKE_FAILURE("final integrated smoke state");
    return 0;
}

}

auto editingSteps() -> std::vector<SmokeStep>
{
    return {
        {"unified source undo history", &sourceUndoHistory},
        {"line under a table", &lineUnderTable},
        {"cell edits keep SY symbols", &cellEditsKeepSymbols},
        {"GX wire", &gxWire},
        {"variable slider", &variableSlider},
        {"source placed along its wire", &sourcePlacement},
        {"automatic segmentation", &automaticSegmentation},
        {"variables live", &variablesLive},
        {"variables take the free height", &variablesHeight},
        {"card tables in the pane", &cardTables},
        {"model tree, properties pane and toolbar", &modelTree},
    };
}
