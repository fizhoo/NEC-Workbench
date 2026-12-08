// Plot smoke tests, group setup (necwb_plot_tests --group setup): the structured card, setup,
// parameter and analysis request editors.
#include "PlotSmokeSupport.h"

namespace {

auto setupForms(QApplication& application) -> int
{
    auto result = sampleResult();
    necwb::ui::StructuredCardEditor structuredCards({{}, true});
    const auto structuredCardsCompact = hasCompactMargins(structuredCards, 6);
    structuredCards.resize(900, 500);
    structuredCards.setDocument(necwb::nec::NecParser{}.parse(
        "GW 1 11 0 0 -0.5 0 0 0.5 0.001\nEX 0 1 6 0 1 0\nFR 0 1 0 0 14.1 0\nEN\n"));
    QString editedCard;
    QString addedCard;
    std::size_t deletedLine{};
    QObject::connect(&structuredCards, &necwb::ui::StructuredCardEditor::cardEdited,
        [&editedCard](std::size_t, const QString& text) { editedCard = text; });
    QObject::connect(&structuredCards, &necwb::ui::StructuredCardEditor::cardEdited,
        [&structuredCards](std::size_t, const QString& text) {
            structuredCards.setDocument(necwb::nec::NecParser{}.parse(
                "GW 1 11 0 0 -0.5 0 0 0.5 0.001\nGE 0\n"
                + text.toStdString() + "\nFR 0 1 0 0 14.1 0\nEN\n"));
        });
    QObject::connect(&structuredCards, &necwb::ui::StructuredCardEditor::cardAddRequested,
        [&addedCard](const QString& text) { addedCard = text; });
    QObject::connect(&structuredCards, &necwb::ui::StructuredCardEditor::cardDeleteRequested,
        [&deletedLine](std::size_t sourceLine) { deletedLine = sourceLine; });
    auto* structuredTable = structuredCards.findChild<QTableWidget*>(QStringLiteral("structuredCardTable"));
    auto* structuredFamilies = structuredCards.findChild<QTreeWidget*>(
        QStringLiteral("structuredCardFamilies"));
    auto* structuredAdd = structuredCards.findChild<QPushButton*>(
        QStringLiteral("structuredAddCardButton"));
    const auto selectStructuredFamily = [](QTreeWidget* tree, const QString& prefix) {
        QTreeWidgetItemIterator item(tree);
        while (*item != nullptr) {
            if ((*item)->childCount() == 0 && (*item)->text(0).startsWith(prefix)) {
                tree->setCurrentItem(*item);
                return true;
            }
            ++item;
        }
        return false;
    };
    if (structuredTable == nullptr || structuredFamilies == nullptr || structuredAdd == nullptr
        || !selectStructuredFamily(structuredFamilies, QStringLiteral("EX")))
        return NECWB_SMOKE_FAILURE("structured card controls");
    application.processEvents();
    const auto structuredHierarchyValid = structuredFamilies->topLevelItemCount() == 6
        && structuredFamilies->topLevelItem(0)->text(0) == QStringLiteral("Geometry")
        && structuredFamilies->topLevelItem(3)->text(0) == QStringLiteral("Loads & Networks")
        && structuredFamilies->topLevelItem(4)->childCount() == 4;
    if (structuredTable->rowCount() != 1 || !structuredAdd->isEnabled())
        return NECWB_SMOKE_FAILURE("structured card family selection");
    const auto structuredSelectionWorks = structuredCards.selectCard(3)
        && structuredFamilies->currentItem()->text(0).startsWith(QStringLiteral("FR"))
        && structuredTable->currentRow() == 0;
    application.processEvents();
    const auto duplicateFrequencyBlocked = !structuredAdd->isEnabled();
    selectStructuredFamily(structuredFamilies, QStringLiteral("EX"));
    application.processEvents();
    // A segment takes a name, but not a number that is not whole.
    structuredTable->item(0, 4)->setText(QStringLiteral("2.5"));
    application.processEvents();
    const auto invalidEditBlocked = editedCard.isEmpty()
        && structuredTable->item(0, 4)->toolTip() == QStringLiteral("Enter a whole number.");
    structuredTable->item(0, 4)->setText(QStringLiteral("7"));
    structuredCards.show(); application.processEvents();
    structuredTable->item(0, 8)->setText(QStringLiteral("2.5"));
    application.processEvents();
    // A number as the parser reads it, "+1" too, goes into the deck; anything else does not.
    const auto tableAccepts = [&](const QString& text) {
        editedCard.clear();
        structuredTable->item(0, 8)->setText(text);
        application.processEvents();
        return editedCard.contains(QLatin1Char(' ') + text);
    };
    const auto tableNumbers = tableAccepts(QStringLiteral("+1")) && tableAccepts(QStringLiteral("1e-3"))
        && tableAccepts(QStringLiteral("-0.5")) && !tableAccepts(QStringLiteral("abc"))
        && !tableAccepts(QStringLiteral("1..2"));
    tableAccepts(QStringLiteral("2.5"));
    // An NT with zero admittances would open the wire at its ports, so Add NT writes a 50 Ω
    // series connection.
    selectStructuredFamily(structuredFamilies, QStringLiteral("NT"));
    application.processEvents();
    structuredAdd->click();
    application.processEvents();
    if (!structuredAdd->isEnabled() || addedCard != QStringLiteral("NT 1 6 1 6 0.02 0 -0.02 0 0.02 0"))
        return NECWB_SMOKE_FAILURE("Add NT writes a 50 ohm series network");
    selectStructuredFamily(structuredFamilies, QStringLiteral("LD"));
    application.processEvents();
    structuredAdd->click();
    application.processEvents();
    selectStructuredFamily(structuredFamilies, QStringLiteral("EX"));
    application.processEvents();
    structuredTable->selectRow(0);
    structuredCards.findChild<QPushButton*>(QStringLiteral("structuredDeleteCardButton"))->click();
    application.processEvents();
    structuredTable->openPersistentEditor(structuredTable->item(0, 2));
    application.processEvents();
    const auto cardDropdowns = structuredTable->findChildren<QComboBox*>();
    const auto descriptiveDropdown = cardDropdowns.size() == 1
        && cardDropdowns.front()->currentText().contains(QStringLiteral("Applied voltage source"))
        && cardDropdowns.front()->count() == 6;
    structuredTable->closePersistentEditor(structuredTable->item(0, 2));
    QImage structuredImage(900, 500, QImage::Format_ARGB32_Premultiplied);
    structuredImage.fill(Qt::transparent); QPainter structuredPainter(&structuredImage);
    structuredCards.render(&structuredPainter); structuredPainter.end();
    necwb::ui::StructuredCardEditor extendedCards({{}, true});
    extendedCards.setDocument(necwb::nec::NecParser{}.parse(
        "FR 0 101 0 0 3.0 0.05 8.0 0 0 0\n"));
    auto* extendedFamilies = extendedCards.findChild<QTreeWidget*>(
        QStringLiteral("structuredCardFamilies"));
    auto* extendedTable = extendedCards.findChild<QTableWidget*>(QStringLiteral("structuredCardTable"));
    QString extendedFrequency;
    QObject::connect(&extendedCards, &necwb::ui::StructuredCardEditor::cardEdited,
        [&extendedFrequency](std::size_t, const QString& text) { extendedFrequency = text; });
    selectStructuredFamily(extendedFamilies, QStringLiteral("FR"));
    application.processEvents();
    extendedTable->item(0, 6)->setText(QStringLiteral("3.1"));
    application.processEvents();
    const auto trailingFieldsPreserved = extendedFrequency
        == QStringLiteral("FR 0 101 0 0 3.1 0.05 8.0 0 0 0");
    necwb::ui::StructuredCardEditor generatedGeometryCards({{}, true});
    generatedGeometryCards.setDeckUnitLabel(QStringLiteral("m"));
    generatedGeometryCards.setDocument(necwb::nec::NecParser{}.parse(
        "GA 1 9 0.5 0 180 0.001\n"
        "GH 2 80 0.03 0.30 0.02 0.02 0.02 0.02 0.001\nGE 0\n"));
    auto* generatedGeometryFamilies = generatedGeometryCards.findChild<QTreeWidget*>(
        QStringLiteral("structuredCardFamilies"));
    auto* generatedGeometryTable = generatedGeometryCards.findChild<QTableWidget*>(
        QStringLiteral("structuredCardTable"));
    auto* generatedGeometryAdd = generatedGeometryCards.findChild<QPushButton*>(
        QStringLiteral("structuredAddCardButton"));
    QString editedArc;
    QString addedGeneratedGeometry;
    QObject::connect(&generatedGeometryCards, &necwb::ui::StructuredCardEditor::cardEdited,
        [&editedArc](std::size_t, const QString& text) { editedArc = text; });
    QObject::connect(&generatedGeometryCards, &necwb::ui::StructuredCardEditor::cardAddRequested,
        [&addedGeneratedGeometry](const QString& text) { addedGeneratedGeometry = text; });
    const auto arcFamilyFound = selectStructuredFamily(
        generatedGeometryFamilies, QStringLiteral("GA"));
    application.processEvents();
    const auto arcFieldsLabeled = arcFamilyFound && generatedGeometryTable->rowCount() == 1
        && generatedGeometryTable->columnCount() == 8
        && generatedGeometryTable->horizontalHeaderItem(4)->text().contains(QStringLiteral("Arc Radius"))
        && generatedGeometryTable->horizontalHeaderItem(5)->text().contains(QStringLiteral("Start Angle"))
        && generatedGeometryTable->item(0, 4)->toolTip().contains(QStringLiteral("deck length"));
    generatedGeometryTable->item(0, 6)->setText(QStringLiteral("170"));
    application.processEvents();
    const auto arcEditCommitted = editedArc == QStringLiteral("GA 1 9 0.5 0 170 0.001");
    const auto helixFamilyFound = selectStructuredFamily(
        generatedGeometryFamilies, QStringLiteral("GH"));
    application.processEvents();
    const auto helixFieldsLabeled = helixFamilyFound && generatedGeometryTable->rowCount() == 1
        && generatedGeometryTable->columnCount() == 11
        && generatedGeometryTable->horizontalHeaderItem(4)->text() == QStringLiteral("Turn Spacing (m)")
        && generatedGeometryTable->horizontalHeaderItem(5)->text() == QStringLiteral("Axial Length (m)")
        && generatedGeometryTable->item(0, 5)->toolTip().contains(QStringLiteral("spiral"));
    generatedGeometryAdd->click();
    application.processEvents();
    const auto helixDefaultValid = addedGeneratedGeometry.startsWith(QStringLiteral("GH 3 "));
    selectStructuredFamily(generatedGeometryFamilies, QStringLiteral("Other NEC-2 Geometry"));
    application.processEvents();
    const auto generatedCardsExcludedFromOther = generatedGeometryTable->rowCount() == 0;
    NECWB_SMOKE_STEP();
    {
        // Long machine-written numbers display at 6 significant figures, but editing
        // still gets the exact deck text.
        using necwb::ui::compactNumberText;
        const auto rulesValid = compactNumberText(QStringLiteral("0.498372615524837"))
                == QStringLiteral("0.498373")
            && compactNumberText(QStringLiteral("-0.520")) == QStringLiteral("-0.520")
            && compactNumberText(QStringLiteral("0.00041")) == QStringLiteral("0.00041")
            && compactNumberText(QStringLiteral("space_driv*2")) == QStringLiteral("space_driv*2");
        necwb::ui::WireCardEditor compactWires;
        compactWires.resize(900, 300);
        necwb::model::AntennaModel compactModel;
        compactModel.addWire({1, {0.498372615524837, -0.5, 0.0},
            {0.498372615524837, 0.5, 0.0}, 11, 0.001, 1});
        compactWires.setModel(compactModel);
        compactWires.show();
        application.processEvents();
        auto* table = compactWires.findChild<QTableWidget*>(QStringLiteral("wireCardTable"));
        auto editsExactText = false;
        auto columnCompact = false;
        if (table != nullptr) {
            const auto index = table->model()->index(0, 2);
            auto* delegate = table->itemDelegateForIndex(index);
            auto* editor = delegate->createEditor(table->viewport(), QStyleOptionViewItem{}, index);
            delegate->setEditorData(editor, index);
            auto* line = qobject_cast<QLineEdit*>(editor);
            editsExactText = line != nullptr
                && line->text() == QStringLiteral("0.498372615524837");
            columnCompact = table->columnWidth(2)
                < table->fontMetrics().horizontalAdvance(QStringLiteral("0.498372615524837"));
            delete editor;
        }
        if (!rulesValid || !editsExactText || !columnCompact)
            return NECWB_SMOKE_FAILURE("compact card numbers");
    }
    necwb::ui::WireCardEditor wireEditor;
    wireEditor.resize(900, 400);
    necwb::model::AntennaModel wireModel;
    wireModel.addWire({1, {-1.0, 0.0, 0.0}, {1.0, 0.0, 0.0}, 11, 0.001, 1});
    wireEditor.setModel(wireModel);
    auto wireEditCommitted = false;
    auto structuredGaugeRadius = 0.0;
    QObject::connect(&wireEditor, &necwb::ui::WireCardEditor::wireEdited,
        [&wireEditor, &wireEditCommitted, &structuredGaugeRadius](
            const necwb::model::Wire&, const necwb::model::Wire& updated) {
            necwb::model::AntennaModel refreshed;
            refreshed.addWire(updated);
            wireEditor.setModel(refreshed);
            wireEditCommitted = true;
            structuredGaugeRadius = updated.radius;
        });
    auto* wireTable = wireEditor.findChild<QTableWidget*>(QStringLiteral("wireCardTable"));
    if (wireTable == nullptr || wireTable->rowCount() != 1)
        return NECWB_SMOKE_FAILURE("wire card rows");
    auto* structuredGauge = qobject_cast<QComboBox*>(wireTable->cellWidget(0, 9));
    if (structuredGauge == nullptr) return NECWB_SMOKE_FAILURE("wire gauge editor");
    // Custom, then AWG 0000 (-3) to 40.
    auto structuredGaugeRangeValid = structuredGauge->count() == 45;
    for (auto index = 1; index < structuredGauge->count(); ++index)
        structuredGaugeRangeValid = structuredGaugeRangeValid
            && structuredGauge->itemData(index).toInt() == index - 4;
    structuredGauge->setCurrentIndex(structuredGauge->findData(20));
    wireEditor.show(); application.processEvents();
    const auto structuredGaugeCommitted = std::abs(
        structuredGaugeRadius - necwb::model::awgRadiusMeters(20)) < 1.0e-12;
    wireTable->item(0, 8)->setText(QStringLiteral("0.002"));
    application.processEvents();
    auto* customGauge = qobject_cast<QComboBox*>(wireTable->cellWidget(0, 9));
    const auto customRadiusPreserved = customGauge != nullptr && customGauge->currentIndex() == 0;
    necwb::ui::WireCardEditor symbolicWireEditor;
    symbolicWireEditor.setSymbolicGeometryFields({{1, {{3, "height"}, {4, "2*3"}}}});
    symbolicWireEditor.setSymbols({{"height", "10", 10.0, 1}, {"len", "4", 4.0, 1},
        {"dlen", "0.1", 0.1, 1}, {"rlen", "4.123456789012", 4.123456789012, 1}});
    symbolicWireEditor.setModel(wireModel);
    std::vector<std::pair<std::size_t, QString>> expressionsEntered;
    auto symbolicWireEdited = false;
    QObject::connect(symbolicWireEditor.symbolCells(), &necwb::ui::SymbolCells::fieldExpressionEntered,
        [&](std::size_t, std::size_t field, const QString&, const QString& expression, necwb::ui::PromptPlace) {
            expressionsEntered.emplace_back(field, expression);
        });
    QObject::connect(&symbolicWireEditor, &necwb::ui::WireCardEditor::wireEdited,
        [&](const auto&, const auto&) { symbolicWireEdited = true; });
    auto* symbolicWireTable = symbolicWireEditor.findChild<QTableWidget*>(
        QStringLiteral("wireCardTable"));
    auto* symbolicGauge = symbolicWireTable == nullptr ? nullptr
        : qobject_cast<QComboBox*>(symbolicWireTable->cellWidget(0, 9));
    const auto symbolicGaugeEnabled = symbolicGauge != nullptr && symbolicGauge->isEnabled();
    // An expression cell shows its value, styled, and edits as written with the symbols offered.
    auto* heightCell = symbolicWireTable == nullptr ? nullptr : symbolicWireTable->item(0, 3);
    auto symbolicCoordinatesLocked = heightCell != nullptr
        && (heightCell->flags() & Qt::ItemIsEditable)
        && heightCell->data(necwb::ui::CellExpressionRole).toString() == QStringLiteral("height")
        && !heightCell->icon().isNull() && heightCell->font().italic()
        && heightCell->toolTip().startsWith(QStringLiteral("ƒx height = "));
    if (heightCell != nullptr) {
        symbolicWireEditor.show();
        symbolicWireTable->editItem(heightCell);
        auto* cellEditor = symbolicWireTable->viewport()->findChild<QLineEdit*>();
        auto* completer = cellEditor == nullptr ? nullptr : cellEditor->findChild<QCompleter*>();
        symbolicCoordinatesLocked = symbolicCoordinatesLocked && cellEditor != nullptr
            && cellEditor->text() == QStringLiteral("height") && completer != nullptr
            && completer->model()->index(0, 0).data().toString() == QStringLiteral("height = 10");
        // The symbols match anywhere in the name, and only the word being typed is completed.
        if (completer != nullptr) {
            const auto offered = [completer] {
                QStringList names;
                for (auto row = 0; completer->setCurrentRow(row); ++row) names << completer->currentCompletion();
                return names;
            };
            cellEditor->clear();
            QTest::keyClicks(cellEditor, QStringLiteral("LEN"));
            const auto midName = offered() == QStringList{QStringLiteral("len"), QStringLiteral("dlen"),
                QStringLiteral("rlen")};
            // The list is as wide as its longest "name = value", past the narrower cell.
            const auto* popup = completer->popup();
            const auto longest = popup->fontMetrics().horizontalAdvance(QStringLiteral("rlen = 4.123456789012"));
            const auto popupWide = popup->isVisible() && popup->width() >= longest
                && longest > cellEditor->width();
            if (!popupWide) qWarning() << "completer width" << popup->isVisible() << popup->width() << longest << cellEditor->width();
            cellEditor->setText(QStringLiteral("len/"));
            QTest::keyClicks(cellEditor, QStringLiteral("h"));
            const auto wordOnly = completer->completionPrefix() == QStringLiteral("h")
                && offered() == QStringList{QStringLiteral("height")};
            emit completer->activated(QStringLiteral("height"));
            const auto wordReplaced = cellEditor->text() == QStringLiteral("len/height");
            // The SY functions are offered with their bracket, and the built-in pi.
            cellEditor->setText(QStringLiteral("len/"));
            QTest::keyClicks(cellEditor, QStringLiteral("SQ"));
            const auto functionsOffered = offered() == QStringList{QStringLiteral("sqr("), QStringLiteral("sqrt(")};
            emit completer->activated(QStringLiteral("sqrt("));
            const auto functionTyped = cellEditor->text() == QStringLiteral("len/sqrt(");
            cellEditor->setText(QStringLiteral("2*"));
            QTest::keyClicks(cellEditor, QStringLiteral("p"));
            const auto piOffered = offered().contains(QStringLiteral("pi"));
            if (!midName || !wordOnly || !wordReplaced || !functionsOffered || !functionTyped || !piOffered)
                qWarning() << "symbol completer" << midName << wordOnly << wordReplaced << functionsOffered
                           << functionTyped << piOffered << offered() << cellEditor->text();
            symbolicCoordinatesLocked = symbolicCoordinatesLocked && midName && popupWide && wordOnly
                && wordReplaced && functionsOffered && functionTyped && piOffered;
            cellEditor->setText(QStringLiteral("height"));
        }
        symbolicWireTable->closePersistentEditor(heightCell);
        // A name, a number over an expression, the expression unchanged, and a plain number.
        symbolicWireTable->item(0, 2)->setText(QStringLiteral("len/2"));
        application.processEvents();
        symbolicWireTable->item(0, 4)->setText(QStringLiteral("5"));
        application.processEvents();
        symbolicWireTable->item(0, 3)->setText(QStringLiteral("height"));
        application.processEvents();
        symbolicWireTable->item(0, 5)->setText(QStringLiteral("4"));
        application.processEvents();
        symbolicCoordinatesLocked = symbolicCoordinatesLocked && symbolicWireEdited
            && expressionsEntered == std::vector<std::pair<std::size_t, QString>>{
                {2, QStringLiteral("len/2")}, {4, QStringLiteral("5")}};
        symbolicWireEditor.hide();
    }
    QImage wireImage(900, 400, QImage::Format_ARGB32_Premultiplied);
    wireImage.fill(Qt::transparent); QPainter wirePainter(&wireImage);
    wireEditor.render(&wirePainter); wirePainter.end();
    necwb::model::AntennaModel gaugeModel;
    const auto gaugeRadius = necwb::model::awgRadiusMeters(12);
    const necwb::model::Wire gaugeWire{2, {-1.0, 0.0, 0.0}, {1.0, 0.0, 0.0},
        11, gaugeRadius, 1};
    gaugeModel.addWire(gaugeWire);
    // An AWG radius shows as its gauge, and the line under the table gives its diameter.
    necwb::ui::WireCardEditor gaugeTable;
    gaugeTable.setModel(gaugeModel);
    gaugeTable.selectWire(2);
    auto* gaugeEditor = gaugeTable.findChild<QComboBox*>(QStringLiteral("wireGaugeEditor"));
    const auto* gaugeNote = gaugeTable.findChild<QLabel*>(QStringLiteral("cardRowNote"));
    const auto gaugeDropdownValid = gaugeEditor != nullptr && gaugeEditor->currentData().toInt() == 12
        && gaugeNote != nullptr && gaugeNote->text().startsWith(QString::fromUtf8("Ø 0.00205"))
        && gaugeNote->text().contains(QStringLiteral("AWG"));
    if (!gaugeDropdownValid) qWarning() << "gauge" << (gaugeNote ? gaugeNote->text() : QString{});
    QTabWidget setupHost;
    necwb::ui::SetupEditor setupEditor(&setupHost);
    setupHost.addTab(setupEditor.referenceImpedancePage(), QStringLiteral("Z0"));
    setupHost.addTab(setupEditor.environmentPage(), QStringLiteral("Environment"));
    setupHost.addTab(setupEditor.frequencyPage(), QStringLiteral("Frequency"));
    setupHost.resize(900, 650);
    setupHost.show();
    application.processEvents();
    const auto setupColumnsValid = setupHost.count() == 3
        && !setupEditor.isVisible()
        && setupEditor.referenceImpedancePage()->objectName() == QStringLiteral("referenceImpedancePage")
        && setupEditor.environmentPage()->objectName() == QStringLiteral("environmentEditorPage")
        && setupEditor.frequencyPage()->objectName() == QStringLiteral("frequencyEditorPage");
    auto* groundPreset = setupEditor.environmentPage()->findChild<QComboBox*>(
        QStringLiteral("groundPresetControl"));
    auto* groundPermittivity = setupEditor.environmentPage()->findChild<QDoubleSpinBox*>(
        QStringLiteral("groundRelativePermittivity"));
    auto* groundConductivity = setupEditor.environmentPage()->findChild<QDoubleSpinBox*>(
        QStringLiteral("groundConductivity"));
    auto* sourceReferenceImpedance = setupEditor.referenceImpedancePage()->findChild<QDoubleSpinBox*>(
        QStringLiteral("sourceReferenceImpedance"));
    auto* applyReferenceImpedance = setupEditor.referenceImpedancePage()->findChild<QPushButton*>(
        QStringLiteral("applyReferenceImpedanceButton"));
    if (groundPreset == nullptr || groundPermittivity == nullptr
        || groundConductivity == nullptr || sourceReferenceImpedance == nullptr
        || applyReferenceImpedance == nullptr)
        return NECWB_SMOKE_FAILURE("model setup controls");
    auto referenceImpedanceSignalValid = false;
    QObject::connect(&setupEditor, &necwb::ui::SetupEditor::referenceImpedanceChanged,
        [&referenceImpedanceSignalValid](const auto& reference) {
            referenceImpedanceSignalValid = reference.sourceLine == 0
                && std::abs(reference.ohms - 200.0) < 1.0e-12;
        });
    sourceReferenceImpedance->setValue(200.0);
    const auto referenceImpedancePending = setupEditor.hasPendingEdits(
        setupEditor.referenceImpedancePage())
        && applyReferenceImpedance->property("pendingChanges").toBool();
    applyReferenceImpedance->click();
    const auto referenceImpedanceControlValid = referenceImpedanceSignalValid
        && !setupEditor.hasPendingEdits(setupEditor.referenceImpedancePage());
    const auto saltWaterIndex = groundPreset->findText(
        QStringLiteral("Salt water"), Qt::MatchStartsWith);
    groundPreset->setCurrentIndex(saltWaterIndex);
    const auto groundPresetValuesValid = groundPreset->count() == 10
        && saltWaterIndex > 0
        && std::abs(groundPermittivity->value() - 81.0) < 1.0e-9
        && std::abs(groundConductivity->value() - 5.0) < 1.0e-12;
    groundConductivity->setValue(4.5);
    const auto customGroundDetected = groundPreset->currentIndex() == 0;
    auto* applyGround = setupEditor.environmentPage()->findChild<QPushButton*>(
        QStringLiteral("applyGroundButton"));
    const auto groundApplyHighlighted = applyGround != nullptr
        && applyGround->property("pendingChanges").toBool()
        && setupEditor.hasPendingEdits(setupEditor.environmentPage());
    setupEditor.discardPendingEdits(setupEditor.environmentPage());
    const auto groundDiscardRestored = !setupEditor.hasPendingEdits(
        setupEditor.environmentPage())
        && std::abs(groundConductivity->value() - 0.005) < 1.0e-12;
    // The setup pages fit the column at its narrowest without ⇔; a wider page shows it.
    auto setupPagesFit = true;
    NECWB_SMOKE_STEP();
    {
        necwb::ui::PropertiesPane fitPane;
        fitPane.resize(360, 600);
        necwb::ui::AnalysisSetupEditor solverPage;
        QWidget widePage;
        widePage.setMinimumWidth(800);
        fitPane.show();
        auto* fitExpand = fitPane.findChild<QToolButton*>(QStringLiteral("paneExpandButton"));
        for (auto* page : std::initializer_list<QWidget*>{setupEditor.frequencyPage(),
                 setupEditor.environmentPage(), setupEditor.referenceImpedancePage(), &solverPage}) {
            page->setParent(nullptr);
            fitPane.showPage(page, QStringLiteral("Setup"));
            application.processEvents();
            if (fitPane.fullWidth() > 360 || fitExpand->isVisible()) {
                qWarning() << "setup page too wide" << page->objectName() << fitPane.fullWidth();
                setupPagesFit = false;
            }
        }
        fitPane.showPage(&widePage, QStringLiteral("Wide"));
        application.processEvents();
        setupPagesFit = setupPagesFit && fitExpand->isVisible() && fitPane.fullWidth() > 800;
        for (auto* page : {setupEditor.frequencyPage(), setupEditor.environmentPage(),
                 setupEditor.referenceImpedancePage()}) page->setParent(&setupEditor);
        widePage.setParent(nullptr);
        solverPage.setParent(nullptr);
    }
    necwb::ui::ParameterEditor parameterEditor;
    const auto parameterEditorCompact = hasCompactMargins(parameterEditor, 8);
    parameterEditor.setResolution(necwb::nec::NecSymbolResolver{}.resolve(
        "SY LENGTH=10, HALF=LENGTH/2\nGW 1 11 -HALF 0 0 HALF 0 0 .001\nGE 0\nEN\n"));
    parameterEditor.resize(760, 520);
    parameterEditor.show();
    application.processEvents();
    auto* parameterTable = parameterEditor.findChild<QTableWidget*>(QStringLiteral("parameterTable"));
    auto* applyParameter = parameterEditor.findChild<QPushButton*>(
        QStringLiteral("applyParameterButton"));
    auto* revertParameter = parameterEditor.findChild<QPushButton*>(
        QStringLiteral("revertParameterButton"));
    auto parameterSignalValid = false;
    QObject::connect(&parameterEditor, &necwb::ui::ParameterEditor::parameterChanged,
        [&parameterSignalValid](std::size_t sourceLine, const QString& originalName,
            const QString& name, const QString& expression) {
            parameterSignalValid = sourceLine == 1 && originalName == QStringLiteral("HALF")
                && name == QStringLiteral("HALF") && expression == QStringLiteral("LENGTH/2+1");
        });
    if (parameterTable == nullptr || applyParameter == nullptr
        || revertParameter == nullptr)
        return NECWB_SMOKE_FAILURE("parameter editor controls");
    parameterTable->selectRow(1);
    application.processEvents();
    parameterTable->item(1, 1)->setText(QStringLiteral("LENGTH/2+1"));
    parameterTable->selectRow(0);
    application.processEvents();
    const auto parameterEditPending = parameterEditor.hasPendingEdits()
        && parameterTable->currentRow() == 1
        && applyParameter->isEnabled() && revertParameter->isEnabled()
        && applyParameter->property("pendingChanges").toBool()
        && parameterTable->item(1, 2)->text() == QStringLiteral("Apply to resolve");
    applyParameter->click();
    revertParameter->click();
    const auto parameterRevertValid = !parameterEditor.hasPendingEdits()
        && parameterTable->item(1, 1)->text() == QStringLiteral("LENGTH/2")
        && parameterTable->item(1, 2)->text() == QStringLiteral("5.000");
    const auto parameterEditorValid = parameterTable->columnCount() == 3
        && parameterTable->rowCount() == 2
        && parameterTable->item(0, 0)->text() == QStringLiteral("LENGTH")
        && parameterTable->item(1, 2)->text() == QStringLiteral("5.000")
        && parameterTable->editTriggers().testFlag(QAbstractItemView::DoubleClicked)
        && !parameterTable->item(1, 2)->flags().testFlag(Qt::ItemIsEditable)
        && parameterEditPending && parameterRevertValid && parameterSignalValid;
    necwb::ui::ParameterEditor emptyParameterEditor;
    emptyParameterEditor.setResolution(necwb::nec::NecSymbolResolver{}.resolve(
        "GW 1 11 -1 0 0 1 0 0 .001\nGE 0\nEN\n"));
    auto* emptyParameterTable = emptyParameterEditor.findChild<QTableWidget*>(
        QStringLiteral("parameterTable"));
    auto* addParameter = emptyParameterEditor.findChild<QPushButton*>(
        QStringLiteral("addParameterButton"));
    auto* applyNewParameter = emptyParameterEditor.findChild<QPushButton*>(
        QStringLiteral("applyParameterButton"));
    auto newParameterSignalValid = false;
    QObject::connect(&emptyParameterEditor, &necwb::ui::ParameterEditor::parameterChanged,
        [&newParameterSignalValid](std::size_t sourceLine, const QString& originalName,
            const QString& name, const QString& expression) {
            newParameterSignalValid = sourceLine == 0 && originalName.isEmpty()
                && name == QStringLiteral("LENGTH") && expression == QStringLiteral("10");
        });
    if (emptyParameterTable == nullptr || addParameter == nullptr
        || applyNewParameter == nullptr || !addParameter->isEnabled())
        return NECWB_SMOKE_FAILURE("new parameter controls");
    addParameter->click();
    emptyParameterTable->item(0, 0)->setText(QStringLiteral("LENGTH"));
    emptyParameterTable->item(0, 1)->setText(QStringLiteral("10"));
    const auto emptyParameterDraftValid = emptyParameterTable->rowCount() == 1
        && applyNewParameter->isEnabled() && emptyParameterEditor.hasPendingEdits();
    applyNewParameter->click();
    const auto newParameterValid = emptyParameterDraftValid && newParameterSignalValid;
    necwb::model::ModelSetup requestSetup;
    requestSetup.frequency = necwb::model::FrequencyDefinition{0, 1, 14.15, 0.0, 4};
    requestSetup.radiationPatterns = {
        {37, 36, 0.0, 0.0, 5.0, 10.0, 5},
        {1, 360, 62.0, 0.0, 0.0, 1.0, 6}};
    necwb::ui::AnalysisRequestEditor requestEditor;
    const auto requestEditorCompact = hasCompactMargins(requestEditor, 12);
    requestEditor.setData(requestSetup);
    requestEditor.resize(900, 760);
    requestEditor.show();
    application.processEvents();
    auto* requestTable = requestEditor.findChild<QTableWidget*>(
        QStringLiteral("radiationRequestsTable"));
    auto* addPattern = requestEditor.findChild<QPushButton*>(
        QStringLiteral("addRadiationPatternButton"));
    auto* applyPattern = requestEditor.findChild<QPushButton*>(
        QStringLiteral("applyRadiationPatternButton"));
    auto* deletePattern = requestEditor.findChild<QPushButton*>(
        QStringLiteral("deleteRadiationPatternButton"));
    auto* patternType = requestEditor.findChild<QComboBox*>(
        QStringLiteral("radiationPatternType"));
    auto* resetPattern = requestEditor.findChild<QPushButton*>(
        QStringLiteral("resetRadiationPatternButton"));
    auto* thetaStart = requestEditor.findChild<QDoubleSpinBox*>(
        QStringLiteral("radiationThetaStart"));
    auto* thetaEnd = requestEditor.findChild<QDoubleSpinBox*>(
        QStringLiteral("radiationThetaEnd"));
    auto* phiEnd = requestEditor.findChild<QDoubleSpinBox*>(
        QStringLiteral("radiationPhiEnd"));
    auto* frequencyPolicyGroup = requestEditor.findChild<QGroupBox*>(
        QStringLiteral("radiationFrequencyPolicyGroup"));
    auto* patternFrequencyMode = requestEditor.findChild<QComboBox*>(
        QStringLiteral("radiationFrequencyMode"));
    auto* patternSingleFrequency = requestEditor.findChild<QDoubleSpinBox*>(
        QStringLiteral("radiationSingleFrequency"));
    auto* patternContinuousStart = requestEditor.findChild<QDoubleSpinBox*>(
        QStringLiteral("radiationContinuousStart"));
    auto* patternContinuousStop = requestEditor.findChild<QDoubleSpinBox*>(
        QStringLiteral("radiationContinuousStop"));
    auto* patternContinuousStep = requestEditor.findChild<QDoubleSpinBox*>(
        QStringLiteral("radiationContinuousStep"));
    auto* patternSelectedFrequencies = requestEditor.findChild<QListWidget*>(
        QStringLiteral("radiationSelectedFrequencies"));
    auto* addPatternBandCenters = requestEditor.findChild<QPushButton*>(
        QStringLiteral("radiationAddAmateurBandCenters"));
    auto* applyPatternFrequencies = requestEditor.findChild<QPushButton*>(
        QStringLiteral("applyRadiationFrequenciesButton"));
    auto* resetPatternFrequencies = requestEditor.findChild<QPushButton*>(
        QStringLiteral("resetRadiationFrequenciesButton"));
    auto* clearPatternFrequencies = requestEditor.findChild<QPushButton*>(
        QStringLiteral("radiationClearFrequencies"));
    auto* selectedPatternGroup = requestEditor.findChild<QGroupBox*>(
        QStringLiteral("selectedRadiationPatternGroup"));
    auto* thetaGroup = requestEditor.findChild<QGroupBox*>(QStringLiteral("radiationThetaGroup"));
    auto* phiGroup = requestEditor.findChild<QGroupBox*>(QStringLiteral("radiationPhiGroup"));
    if (requestTable == nullptr || addPattern == nullptr || applyPattern == nullptr
        || deletePattern == nullptr
        || patternType == nullptr || resetPattern == nullptr || thetaStart == nullptr
        || thetaEnd == nullptr || phiEnd == nullptr || frequencyPolicyGroup == nullptr
        || patternFrequencyMode == nullptr || patternSingleFrequency == nullptr
        || patternContinuousStart == nullptr || patternContinuousStop == nullptr
        || patternContinuousStep == nullptr || patternSelectedFrequencies == nullptr
        || addPatternBandCenters == nullptr || applyPatternFrequencies == nullptr
        || resetPatternFrequencies == nullptr
        || clearPatternFrequencies == nullptr
        || selectedPatternGroup == nullptr || thetaGroup == nullptr || phiGroup == nullptr)
        return NECWB_SMOKE_FAILURE("analysis request controls");
    const auto patternRequestLayoutValid = frequencyPolicyGroup->geometry().top()
            < requestTable->geometry().top()
        && thetaGroup->geometry().top() == phiGroup->geometry().top()
        && thetaGroup->geometry().left() < phiGroup->geometry().left();
    const auto patternFrequenciesInitializeFromModel = patternFrequencyMode->currentData().toInt() == 0
        && std::abs(patternSingleFrequency->value() - 14.15) < 1.0e-9
        && patternSelectedFrequencies->count() == 1
        && std::abs(patternSelectedFrequencies->item(0)->data(Qt::UserRole).toDouble()
            - 14.15) < 1.0e-9;
    const auto frequencyApplyInitiallyClean =
        !applyPatternFrequencies->property("pendingChanges").toBool();
    auto emittedPattern = necwb::model::RadiationPatternRequest{};
    QObject::connect(&requestEditor, &necwb::ui::AnalysisRequestEditor::patternChanged,
        [&emittedPattern](const auto& pattern) { emittedPattern = pattern; });
    requestTable->selectRow(1);
    application.processEvents();
    thetaStart->setValue(63.0);
    thetaEnd->setValue(63.0);
    const auto applyPatternHighlightsPending =
        applyPattern->property("pendingChanges").toBool();
    const auto customizedHorizontalRemainsHorizontal = patternType->currentData().toInt() == 1
        && resetPattern->isEnabled();
    resetPattern->click();
    const auto horizontalPresetRestored = thetaStart->value() == 90.0
        && thetaEnd->value() == 90.0 && patternType->currentData().toInt() == 1;
    requestTable->selectRow(0);
    application.processEvents();
    phiEnd->setValue(0.0);
    const auto unclassifiedGridBecomesCustom = patternType->currentData().toInt() == 3
        && resetPattern->isEnabled();
    resetPattern->click();
    const auto fullGridPresetRestored = patternType->currentData().toInt() == 0
        && phiEnd->value() == 355.0;
    addPattern->click();
    patternType->setCurrentIndex(patternType->findData(1));
    const auto patternDraftPreviewVisible = requestTable->item(
            requestTable->currentRow(), 0)->text().contains(QStringLiteral("Azimuth cut"))
        && requestTable->item(requestTable->currentRow(), 0)->text().contains(
            QStringLiteral("Draft"));
    applyPattern->click();
    const auto applyPatternClearsPending =
        !applyPattern->property("pendingChanges").toBool()
        && !requestTable->item(requestTable->currentRow(), 0)->text().contains(
            QStringLiteral("Draft"));
    const auto patternEditorBaseValid = requestTable->rowCount() == 3
        && requestTable->item(0, 0)->text() == QStringLiteral("Full 3D pattern")
        && requestTable->item(1, 0)->text() == QStringLiteral("Azimuth cut")
        && emittedPattern.sourceLine == 0 && emittedPattern.thetaCount == 1
        && emittedPattern.phiCount == 360 && emittedPattern.phiStep == 1.0;
    auto* cutAngle = requestEditor.findChild<QDoubleSpinBox*>(
        QStringLiteral("radiationCutAngle"));
    auto* cutAngleHint = requestEditor.findChild<QLabel*>(
        QStringLiteral("radiationCutAngleHint"));
    auto* cutsThroughPeak = requestEditor.findChild<QPushButton*>(
        QStringLiteral("addCutsThroughPeakButton"));
    auto cutAngleEntersElevation = false;
    auto cutsThroughPeakAdded = false;
    if (cutAngle != nullptr && cutAngleHint != nullptr && cutsThroughPeak != nullptr) {
        requestTable->selectRow(1);
        application.processEvents();
        const auto showsElevation = cutAngle->isVisibleTo(&requestEditor)
            && cutAngle->value() == 28.0 && cutAngleHint->text() == QStringLiteral("NEC θ 62°");
        cutAngle->setValue(10.0);
        cutAngleEntersElevation = showsElevation && thetaStart->value() == 80.0
            && thetaEnd->value() == 80.0 && cutAngleHint->text() == QStringLiteral("NEC θ 80°");
        requestEditor.discardPendingEdits();
        const auto disabledWithoutRun = !cutsThroughPeak->isEnabled();
        std::vector<necwb::model::RadiationPatternRequest> addedCuts;
        const auto connection = QObject::connect(&requestEditor,
            &necwb::ui::AnalysisRequestEditor::patternChanged,
            [&addedCuts](const auto& pattern) { addedCuts.push_back(pattern); });
        requestEditor.setLatestPatternPeak(necwb::analysis::PatternDirection{12.0, 30.0});
        cutsThroughPeak->click();
        QObject::disconnect(connection);
        cutsThroughPeakAdded = disabledWithoutRun && addedCuts.size() == 2
            && addedCuts[0].thetaCount == 1 && addedCuts[0].thetaStart == 78.0
            && addedCuts[0].phiCount == 360 && addedCuts[0].phiStep == 1.0
            && addedCuts[1].thetaCount == 181 && addedCuts[1].phiCount == 2
            && addedCuts[1].phiStart == 30.0 && addedCuts[1].phiStep == 180.0;
    }
    patternFrequencyMode->setCurrentIndex(patternFrequencyMode->findData(3));
    patternContinuousStart->setValue(7.0);
    patternContinuousStop->setValue(7.2);
    patternContinuousStep->setValue(0.1);
    const auto frequencyApplyHighlightsPending =
        applyPatternFrequencies->property("pendingChanges").toBool()
        && requestEditor.hasPendingEdits();
    applyPatternFrequencies->click();
    const auto continuousPatternPlan = requestEditor.radiationFrequencyPlan();
    const auto continuousPatternPoints =
        necwb::analysis::frequencyPlanPoints(continuousPatternPlan);
    patternFrequencyMode->setCurrentIndex(patternFrequencyMode->findData(1));
    patternSingleFrequency->setValue(14.2);
    applyPatternFrequencies->click();
    const auto singlePatternPoints = necwb::analysis::frequencyPlanPoints(
        requestEditor.radiationFrequencyPlan());
    patternFrequencyMode->setCurrentIndex(patternFrequencyMode->findData(2));
    patternSelectedFrequencies->clear();
    auto bandCenterDialogValid = false;
    QTimer::singleShot(0, &requestEditor, [&requestEditor, &bandCenterDialogValid] {
        auto* dialog = requestEditor.findChild<QDialog*>(
            QStringLiteral("radiationAmateurBandCenterDialog"));
        if (dialog == nullptr) return;
        auto* twentyMeters = dialog->findChild<QCheckBox*>(
            QStringLiteral("radiationAmateurBandCenterCheck4"));
        auto* addSelected = dialog->findChild<QPushButton*>(
            QStringLiteral("radiationAddSelectedBandCenters"));
        auto* summary = dialog->findChild<QLabel*>(
            QStringLiteral("radiationAmateurBandCenterSummary"));
        if (twentyMeters == nullptr || addSelected == nullptr || summary == nullptr) return;
        const auto noneTicked = !addSelected->isEnabled()
            && summary->text() == QStringLiteral("0 center frequency point(s)");
        twentyMeters->setChecked(true);
        bandCenterDialogValid = noneTicked && addSelected->isEnabled()
            && twentyMeters->text().contains(QStringLiteral("(14.175 MHz)"))
            && summary->text() == QStringLiteral("1 center frequency point(s)");
        addSelected->click();
    });
    addPatternBandCenters->click();
    application.processEvents();
    const auto bandCentersPopulateList = bandCenterDialogValid
        && patternSelectedFrequencies->count() == 1
        && patternSelectedFrequencies->item(0)->text().contains(QStringLiteral("14.175"))
        && patternSelectedFrequencies->viewMode() == QListView::IconMode
        && patternSelectedFrequencies->visualItemRect(
            patternSelectedFrequencies->item(0)).isValid()
        && applyPatternFrequencies->property("pendingChanges").toBool();
    applyPatternFrequencies->click();
    const auto bandCenterPoints = necwb::analysis::frequencyPlanPoints(
        requestEditor.radiationFrequencyPlan());
    clearPatternFrequencies->click();
    const auto clearAllEmptiesList = patternSelectedFrequencies->count() == 0
        && requestEditor.hasPendingEdits() && !applyPatternFrequencies->isEnabled();
    requestEditor.discardPendingEdits();
    const auto discardedFrequencyEditRestored = patternSelectedFrequencies->count() == 1
        && !requestEditor.hasPendingEdits();
    auto deletedPatternLine = std::size_t{};
    QObject::connect(&requestEditor,
        &necwb::ui::AnalysisRequestEditor::patternDeleteRequested,
        [&deletedPatternLine](std::size_t sourceLine) { deletedPatternLine = sourceLine; });
    requestTable->selectRow(0);
    deletePattern->click();
    const auto deletionDraftVisible = requestTable->item(0, 0)->text().contains(
            QStringLiteral("Pending deletion"))
        && deletePattern->text() == QStringLiteral("Restore Pattern")
        && applyPattern->property("pendingChanges").toBool()
        && deletedPatternLine == 0;
    deletePattern->click();
    const auto deletionDraftRestores = !requestTable->item(0, 0)->text().contains(
            QStringLiteral("Pending deletion"))
        && deletePattern->text() == QStringLiteral("Delete Pattern")
        && !requestEditor.hasPendingEdits();
    deletePattern->click();
    applyPattern->click();
    const auto deletionAppliesExplicitly = deletedPatternLine == 5;
    requestEditor.setData(requestSetup);
    const auto sameModelRefreshPreservesPatternFrequencies =
        patternFrequencyMode->currentData().toInt() == 2
        && patternSelectedFrequencies->count() == 1
        && std::abs(patternSelectedFrequencies->item(0)->data(Qt::UserRole).toDouble()
            - 14.175) < 1.0e-9;
    resetPatternFrequencies->click();
    const auto resetActionRestoresModelFrequencies = patternFrequencyMode->currentData().toInt() == 0
        && std::abs(patternSingleFrequency->value() - 14.15) < 1.0e-9
        && !requestEditor.hasPendingEdits();
    auto newRequestSetup = requestSetup;
    newRequestSetup.frequency = necwb::model::FrequencyDefinition{0, 1, 300.0, 0.0, 4};
    requestEditor.resetFrequencySelectionForModel();
    requestEditor.setData(newRequestSetup);
    const auto newModelResetsPatternFrequencies = patternFrequencyMode->currentData().toInt() == 0
        && std::abs(patternSingleFrequency->value() - 300.0) < 1.0e-9
        && patternSelectedFrequencies->count() == 1
        && std::abs(patternSelectedFrequencies->item(0)->data(Qt::UserRole).toDouble()
            - 300.0) < 1.0e-9;
    const auto patternFrequencySelectionValid = continuousPatternPoints.size() == 3
        && std::abs(continuousPatternPoints[1] - 7.1) < 1.0e-9
        && singlePatternPoints.size() == 1
        && std::abs(singlePatternPoints.front() - 14.2) < 1.0e-9
        && bandCenterPoints.size() == 1
        && std::abs(bandCenterPoints.front() - 14.175) < 1.0e-9;
    const auto multiplePatternEditorValid = patternEditorBaseValid && patternRequestLayoutValid
        && customizedHorizontalRemainsHorizontal && horizontalPresetRestored
        && unclassifiedGridBecomesCustom && fullGridPresetRestored
        && frequencyApplyInitiallyClean && applyPatternHighlightsPending
        && patternDraftPreviewVisible && applyPatternClearsPending
        && frequencyApplyHighlightsPending && bandCentersPopulateList
        && clearAllEmptiesList && discardedFrequencyEditRestored
        && deletionDraftVisible && deletionDraftRestores && deletionAppliesExplicitly
        && patternFrequencySelectionValid && patternFrequenciesInitializeFromModel
        && sameModelRefreshPreservesPatternFrequencies && resetActionRestoresModelFrequencies
        && newModelResetsPatternFrequencies && cutAngleEntersElevation && cutsThroughPeakAdded;
    auto* shutdownRequestEditor = new necwb::ui::AnalysisRequestEditor;
    shutdownRequestEditor->setData(requestSetup);
    auto* shutdownFrequencyMode = shutdownRequestEditor->findChild<QComboBox*>(
        QStringLiteral("radiationFrequencyMode"));
    auto* shutdownFrequencyList = shutdownRequestEditor->findChild<QListWidget*>(
        QStringLiteral("radiationSelectedFrequencies"));
    if (shutdownFrequencyMode == nullptr || shutdownFrequencyList == nullptr)
        return NECWB_SMOKE_FAILURE("analysis request shutdown");
    shutdownFrequencyMode->setCurrentIndex(shutdownFrequencyMode->findData(2));
    shutdownFrequencyList->clear();
    delete shutdownRequestEditor;
    application.processEvents();
    necwb::model::AntennaModel attachmentModel;
    attachmentModel.addWire({1, {-1.0, 0.0, 0.0}, {1.0, 0.0, 0.0}, 11, 0.001, 1});
    attachmentModel.addWire({2, {-1.0, 1.0, 0.0}, {1.0, 1.0, 0.0}, 11, 0.001, 2});
    necwb::ui::AutoSegmentationDialog segmentationDialog(
        "GW 1 11 -1 0 0 1 0 0 0.001\nGW 2 11 -1 1 0 1 1 0 0.001\nGE 0\nEN\n",
        attachmentModel, {}, 30.0);
    auto* applySegmentation = segmentationDialog.findChild<QPushButton*>(
        QStringLiteral("applySegmentationButton"));
    if (applySegmentation == nullptr)
        return NECWB_SMOKE_FAILURE("automatic segmentation controls");
    applySegmentation->click();
    application.processEvents();
    const auto segmentationApplyAccepted = segmentationDialog.result() == QDialog::Accepted;
    necwb::model::ModelSetup attachmentSetup;
    attachmentSetup.loads.push_back({4, 1, 6, 6, 50.0, 0.0, 0.0, 7});
    attachmentSetup.transmissionLines.push_back({1, 3, 2, 9, 50.0, 3.048,
        0.0, 0.0, 0.0, 0.0, 8});
    necwb::ui::GeometryView attachment2D(necwb::geometry::ProjectionPlane::XY);
    necwb::ui::Geometry3DView attachment3D;
    attachment2D.resize(700, 450); attachment3D.resize(700, 450);
    attachment2D.setModel(attachmentModel); attachment3D.setModel(attachmentModel);
    attachment2D.setAttachments(attachmentSetup.loads, attachmentSetup.transmissionLines);
    attachment3D.setAttachments(attachmentSetup.loads, attachmentSetup.transmissionLines);
    attachment2D.setPendingTransmissionLineEndpoint(std::pair{1, 2});
    attachment3D.setPendingTransmissionLineEndpoint(std::pair{1, 2});
    attachment2D.selectLoad(7); attachment3D.selectTransmissionLine(8);
    attachment2D.show(); attachment3D.show(); application.processEvents();
    QImage attachmentImage(700, 450, QImage::Format_ARGB32_Premultiplied);
    attachmentImage.fill(Qt::transparent); QPainter attachmentPainter(&attachmentImage);
    attachment2D.render(&attachmentPainter); attachment3D.render(&attachmentPainter);
    attachmentPainter.end();
    NECWB_SMOKE_STEP();
    {
        auto sharedSetup = attachmentSetup;
        sharedSetup.loads.push_back({4, 1, 3, 3, 300.0, 0.0, 0.0, 9});
        sharedSetup.networks.push_back({1, 9, 2, 3, 0.01, 0.0, 0.0, 0.0, 1e10, 0.0, 10});
        necwb::ui::GeometryView network2D(necwb::geometry::ProjectionPlane::XY);
        network2D.resize(400, 300);
        network2D.setModel(attachmentModel);
        network2D.setAttachments(sharedSetup.loads, {}, sharedSetup.networks);
        network2D.setSharedSegments(
            necwb::model::describeSharedSegments(attachmentModel, sharedSetup));
        QImage networkImage(400, 300, QImage::Format_ARGB32_Premultiplied);
        networkImage.fill(Qt::transparent);
        QPainter networkPainter(&networkImage);
        network2D.render(&networkPainter);
        networkPainter.end();
    }
    // A card table: the selected row's type relabels the headers and the line under the table
    // explains what shares its segment; a cell edit changes only its own field, keeping the
    // others exact and an SY symbol as written; a value that is not a number is held back.
    auto cardFormValid = false;
    NECWB_SMOKE_STEP();
    {
        necwb::model::ModelSetup sharedSetup;
        sharedSetup.excitations.push_back({0, 1, 6, 1.0, 0.0, 3});
        sharedSetup.loads.push_back({4, 1, 6, 6, 50.0, 0.0, 0.0, 4});
        const std::string cardSource = "SY r=50\nGW 1 11 0 0 -.5 0 0 .5 .001\nEX 0 1 6 0 1 0\n"
            "LD 4 1 6 6 r 0\nLD 0 1 3 3 12.3456789  0 0\nLD 5 1 1 11 5.8e7\nEN\n";
        const auto cardDocument = necwb::nec::NecParser{}.parse(cardSource);
        const auto cardResolved = necwb::nec::NecParser{}.parse(
            necwb::nec::NecSymbolResolver{}.resolve(cardSource).resolvedSource);
        necwb::ui::StructuredCardEditor loadCards({{QStringLiteral("LD")}});
        loadCards.setDocument(cardDocument, &cardResolved);
        loadCards.setModel(attachmentModel, necwb::model::describeSharedSegments(attachmentModel, sharedSetup));
        loadCards.show();
        application.processEvents();
        QStringList edited;
        QObject::connect(&loadCards, &necwb::ui::StructuredCardEditor::cardEdited,
            [&edited](std::size_t, const QString& text) { edited << text; });
        auto* cells = loadCards.findChild<QTableWidget*>(QStringLiteral("structuredCardTable"));
        const auto* note = loadCards.findChild<QLabel*>(QStringLiteral("cardRowNote"));
        if (cells != nullptr && note != nullptr && cells->rowCount() == 3) {
            const auto headers = [cells] {
                return QStringList{cells->horizontalHeaderItem(6)->text(),
                    cells->horizontalHeaderItem(7)->text(), cells->horizontalHeaderItem(8)->text()};
            };
            const auto usual = headers() == QStringList{QStringLiteral("R Ω"), QStringLiteral("L H"), QStringLiteral("C F")};
            cells->selectRow(0);
            const auto typed = headers() == QStringList{QStringLiteral("R Ω"), QStringLiteral("X Ω"), QStringLiteral("Unused")};
            const auto shared = !note->text().isEmpty();
            cells->selectRow(1);
            const auto series = headers() == QStringList{QStringLiteral("R Ω"), QStringLiteral("L H"), QStringLiteral("C F")}
                && note->text().isEmpty();
            cells->clearSelection();
            const auto cleared = usual && headers() == QStringList{QStringLiteral("R Ω"), QStringLiteral("L H"), QStringLiteral("C F")}
                && note->text().isEmpty();
            cells->item(0, 7)->setText(QStringLiteral("25"));
            cells->item(1, 7)->setText(QStringLiteral("1e-6"));
            application.processEvents();
            // A type 5 load has only σ: its other fields are unused and it edits without them;
            // a field filled in past the card's last one writes zeros up to it.
            cells->selectRow(2);
            const auto conductivity = headers() == QStringList{QString::fromUtf8("σ S/m"),
                QStringLiteral("Unused"), QStringLiteral("Unused")};
            cells->item(2, 6)->setText(QStringLiteral("3.5e7"));
            cells->item(2, 8)->setText(QStringLiteral("1"));
            application.processEvents();
            const auto exact = conductivity && edited == QStringList{QStringLiteral("LD 4 1 6 6 r 25"),
                QStringLiteral("LD 0 1 3 3 12.3456789  1e-6 0"), QStringLiteral("LD 5 1 1 11 3.5e7"),
                QStringLiteral("LD 5 1 1 11 3.5e7 0 1")};
            const auto editedCards = edited;
            edited.clear();
            cells->item(1, 4)->setText(QStringLiteral("x"));
            application.processEvents();
            const auto invalidHeld = edited.isEmpty();
            cardFormValid = typed && shared && series && cleared && exact && invalidHeld;
            if (!cardFormValid)
                qWarning() << "card table" << headers() << typed << shared << series << cleared
                           << exact << editedCards << invalidHeld << note->text();
        }
    }
    const auto passed = structuredCardsCompact
        && parameterEditorCompact
        && requestEditorCompact
        && !structuredImage.isNull()
        && invalidEditBlocked
        && tableNumbers
        && duplicateFrequencyBlocked
        && structuredSelectionWorks
        && structuredHierarchyValid
        && descriptiveDropdown
        && trailingFieldsPreserved
        && arcFieldsLabeled
        && arcEditCommitted
        && helixFieldsLabeled
        && helixDefaultValid
        && generatedCardsExcludedFromOther
        && editedCard == QStringLiteral("EX 0 1 7 0 1 0 2.5")
        && addedCard == QStringLiteral("LD 0 1 1 11 0 0 0")
        && deletedLine == 3
        && !wireImage.isNull()
        && wireEditCommitted
        && gaugeDropdownValid
        && structuredGaugeRangeValid
        && structuredGaugeCommitted
        && customRadiusPreserved
        && symbolicCoordinatesLocked
        && symbolicGaugeEnabled
        && setupColumnsValid
        && groundPresetValuesValid
        && customGroundDetected
        && groundApplyHighlighted
        && groundDiscardRestored
        && setupPagesFit
        && referenceImpedancePending
        && referenceImpedanceControlValid
        && parameterEditorValid
        && newParameterValid
        && multiplePatternEditorValid
        && segmentationApplyAccepted
        && !attachmentImage.isNull()
        && cardFormValid;
    if (!passed) qWarning() << "structured smoke state" << invalidEditBlocked << tableNumbers << editedCard
        << addedCard << deletedLine << "wire committed" << wireEditCommitted
        << "segmentation apply" << segmentationApplyAccepted
        << "setup pages" << setupColumnsValid << setupPagesFit << referenceImpedancePending
        << referenceImpedanceControlValid
        << "ground presets" << groundPresetValuesValid << customGroundDetected
        << groundPreset->count() << groundPreset->currentIndex()
        << groundPermittivity->value() << groundConductivity->value();
    if (!passed) return NECWB_SMOKE_FAILURE("final integrated smoke state");
    return 0;
}

}

auto setupSteps() -> std::vector<SmokeStep>
{
    return {
        {"card, setup, parameter and request editors", &setupForms},
    };
}
