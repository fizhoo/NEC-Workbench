// Plot smoke tests, group optimization (necwb_plot_tests --group optimization): the candidate
// plots and the optimizer workspace.
#include "PlotSmokeSupport.h"

namespace {

auto candidatePlots(QApplication& application) -> int
{
    necwb::ui::CandidatePlotsView candidatePlots;
    candidatePlots.resize(760, 360);
    const std::vector<necwb::ui::CandidatePlotPoint> candidatePoints{
        {1, 10.0, {.score = 1.2, .swr = 1.5, .swrComponent = 0.9,
            .resistanceComponent = 0.2, .reactanceComponent = 0.1}},
        {2, 11.0, {.score = 1.6, .swr = 1.8, .swrComponent = 1.1,
            .resistanceComponent = 0.3, .reactanceComponent = 0.2}},
        {0, 9.0, {.score = 2.0, .swr = 2.5, .swrComponent = 1.5,
            .resistanceComponent = 0.3, .reactanceComponent = 0.2}},
    };
    candidatePlots.setCandidates(QStringLiteral("LENGTH"), QStringLiteral("ft"),
        candidatePoints, 1);
    candidatePlots.show();
    application.processEvents();
    QImage candidatePlotImage(candidatePlots.size(), QImage::Format_ARGB32_Premultiplied);
    candidatePlotImage.fill(Qt::transparent);
    QPainter candidatePlotPainter(&candidatePlotImage);
    candidatePlots.render(&candidatePlotPainter);
    candidatePlotPainter.end();
    auto* candidateScorePlot = candidatePlots.findChild<QWidget*>(
        QStringLiteral("optimizationCandidateScorePlot"));
    const auto candidatePlotValid = !candidatePlotImage.isNull()
        && candidateScorePlot != nullptr
        && candidateScorePlot->property("pointCount").toInt() == 3
        && candidateScorePlot->property("xValuesAscending").toBool()
        && candidateScorePlot->property("bestX").toDouble() == 10.0
        && candidateScorePlot->property("leftAxisMinimum").toDouble() == 0.0
        && candidateScorePlot->property("leftAxisMaximum").toDouble() >= 2.0;
    const auto passed = candidatePlotValid;
    if (!passed) qWarning() << "candidate plot" << candidatePlotValid
        << (candidateScorePlot == nullptr ? QVariant{} : candidateScorePlot->property("pointCount"))
        << (candidateScorePlot == nullptr ? QVariant{} : candidateScorePlot->property("bestX"))
        << (candidateScorePlot == nullptr ? QVariant{} : candidateScorePlot->property("leftAxisMinimum"))
        << (candidateScorePlot == nullptr ? QVariant{} : candidateScorePlot->property("leftAxisMaximum"));
    if (!passed) return NECWB_SMOKE_FAILURE("final integrated smoke state");
    return 0;
}

auto optimizationWorkspace(QApplication& application) -> int
{
    auto result = sampleResult();
    necwb::ui::ResultsSummaryView resultsSummary;
    resultsSummary.resize(700, 420);
    resultsSummary.setResults(result, QStringLiteral("test-run"));
    resultsSummary.setSelectedFrequency(14.1);
    auto* historicalInputPanel = resultsSummary.findChild<QWidget*>(
        QStringLiteral("historicalInputSnapshotPanel"));
    const auto historicalInputInitiallyHidden = historicalInputPanel != nullptr
        && historicalInputPanel->isHidden();
    resultsSummary.setHistoricalInputSnapshot(QStringLiteral("CM authored\nEN\n"),
        QStringLiteral("CM generated\nEN\n"));
    auto* historicalInputSource = resultsSummary.findChild<QComboBox*>(
        QStringLiteral("historicalInputSnapshotSource"));
    auto* historicalInputText = resultsSummary.findChild<QPlainTextEdit*>(
        QStringLiteral("historicalInputSnapshotText"));
    const auto authoredInputShown = historicalInputPanel != nullptr
        && !historicalInputPanel->isHidden() && historicalInputSource != nullptr
        && historicalInputSource->count() == 2 && historicalInputText != nullptr
        && historicalInputText->isReadOnly()
        && historicalInputText->toPlainText().contains(QStringLiteral("authored"));
    if (historicalInputSource != nullptr) historicalInputSource->setCurrentIndex(1);
    const auto generatedInputShown = historicalInputText != nullptr
        && historicalInputText->toPlainText().contains(QStringLiteral("generated"));
    resultsSummary.show();
    application.processEvents();
    QImage summaryImage(resultsSummary.size(), QImage::Format_ARGB32_Premultiplied);
    summaryImage.fill(Qt::transparent);
    QPainter summaryPainter(&summaryImage);
    resultsSummary.render(&summaryPainter);
    summaryPainter.end();
    QSettings{}.remove(QStringLiteral("optimization/candidateReviewSizeV1"));
    QSettings{}.remove(QStringLiteral("optimization/candidateReviewGeometryV1"));
    necwb::ui::OptimizationWorkspace optimization;
    optimization.resize(1000, 700);
    optimization.show();
    application.processEvents();
    const auto optimizationSource = QStringLiteral("SY LONG_FT=95\n"
                       "SY FT=0.3048\n"
                       "SY HALF=LONG_FT*FT/2\n"
                       "GW 1 21 -HALF 0 10 HALF 0 10 0.001\n"
                       "GE 0\nEX 0 1 11 0 1 0\nFR 0 1 0 0 7.15 0\nEN\n");
    optimization.setContext(optimizationSource,
        QStringLiteral("symbol-units.nec"), QStringLiteral("nec2"), {}, 120, false);
    application.processEvents();
    auto* optimizationConfiguration = optimization.findChild<QWidget*>(
        QStringLiteral("optimizationConfigurationPanel"));
    auto* optimizationWorkspaceSplitter = optimization.findChild<QSplitter*>(
        QStringLiteral("optimizationWorkspaceSplitter"));
    auto* optimizationResultsPanel = optimization.findChild<QWidget*>(
        QStringLiteral("optimizationResultsPanel"));
    auto* optimizationConfigurationScrollArea = optimization.findChild<QScrollArea*>(
        QStringLiteral("optimizationConfigurationScrollArea"));
    auto* optimizationSetupContent = optimization.findChild<QWidget*>(
        QStringLiteral("optimizationSetupContent"));
    auto* optimizationVariableSection = optimization.findChild<QWidget*>(
        QStringLiteral("optimizationVariableSection"));
    auto* optimizationFrequencySection = optimization.findChild<QWidget*>(
        QStringLiteral("optimizationFrequencySection"));
    auto* optimizationObjectiveSection = optimization.findChild<QWidget*>(
        QStringLiteral("optimizationObjectiveSection"));
    auto* optimizationResultsTable = optimization.findChild<QTableWidget*>(
        QStringLiteral("optimizationResultsTable"));
    auto* optimizationCandidateHint = optimization.findChild<QLabel*>(
        QStringLiteral("optimizationCandidateHint"));
    auto* optimizationResultsSplitter = optimization.findChild<QSplitter*>(
        QStringLiteral("optimizationResultsSplitter"));
    auto* optimizationCandidatePlots = optimization.findChild<QWidget*>(
        QStringLiteral("optimizationCandidatePlots"));
    auto* optimizationRun = optimization.findChild<QPushButton*>(
        QStringLiteral("optimizationRun"));
    auto* optimizationCandidateDetailsWindow = topLevelDialog(
        QStringLiteral("optimizationCandidateDetailsWindow"));
    const auto optimizationCandidateReviewDefaultSize =
        optimizationCandidateDetailsWindow == nullptr
        ? QSize{} : optimizationCandidateDetailsWindow->size();
    const auto availableScreenSize = QApplication::primaryScreen() == nullptr
        ? QSize{860, 620}
        : QApplication::primaryScreen()->availableGeometry().size();
    const auto expectedCandidateReviewSize = QSize{860, 620}.boundedTo(
        QSize{qMax(1, qRound(availableScreenSize.width() * 0.90)),
            qMax(1, qRound(availableScreenSize.height() * 0.88))});
    const auto optimizationMargins = optimization.layout()->contentsMargins();
    const auto candidateReviewMargins = optimizationCandidateDetailsWindow == nullptr
        ? QMargins{} : optimizationCandidateDetailsWindow->layout()->contentsMargins();
    auto* optimizationComparePanel = optimizationCandidateDetailsWindow == nullptr
        ? nullptr : optimizationCandidateDetailsWindow->findChild<QWidget*>(
            QStringLiteral("optimizationComparePanel"));
    auto* optimizationBaselineStatus = optimizationCandidateDetailsWindow == nullptr
        ? nullptr : optimizationCandidateDetailsWindow->findChild<QLabel*>(
            QStringLiteral("optimizationBaselineStatus"));
    auto* optimizationCandidateDetails = optimizationCandidateDetailsWindow == nullptr
        ? nullptr : optimizationCandidateDetailsWindow->findChild<QTableWidget*>(
            QStringLiteral("optimizationCandidateDetails"));
    auto* optimizationCandidateDetailViews = optimizationCandidateDetailsWindow == nullptr
        ? nullptr : optimizationCandidateDetailsWindow->findChild<QTabWidget*>(
            QStringLiteral("optimizationCandidateDetailViews"));
    auto* optimizationCandidateReferenceControl = optimizationCandidateDetailsWindow == nullptr
        ? nullptr : optimizationCandidateDetailsWindow->findChild<QCheckBox*>(
            QStringLiteral("sweepShowReference"));
    auto* optimizationCompareWithStartingModel =
        optimizationCandidateDetailsWindow == nullptr
        ? nullptr : optimizationCandidateDetailsWindow->findChild<QCheckBox*>(
            QStringLiteral("optimizationCompareWithStartingModel"));
    const auto candidateComparisonDefaultsOff =
        optimizationCompareWithStartingModel != nullptr
        && !optimizationCompareWithStartingModel->isChecked();
    auto* optimizationCandidateDirectionalPlots = optimizationCandidateDetailsWindow == nullptr
        ? nullptr : optimizationCandidateDetailsWindow->findChild<QWidget*>(
            QStringLiteral("optimizationCandidateDirectionalPlots"));
    auto* optimizationApplyCandidate = optimizationCandidateDetailsWindow == nullptr
        ? nullptr : optimizationCandidateDetailsWindow->findChild<QPushButton*>(
            QStringLiteral("optimizationApplyCandidate"));
    auto* optimizationCompareBreakdown = optimizationCandidateDetailsWindow == nullptr
        ? nullptr : optimizationCandidateDetailsWindow->findChild<QLabel*>(
            QStringLiteral("optimizationCompareBreakdown"));
    auto* optimizationApplyCandidateAndRun = optimizationCandidateDetailsWindow == nullptr
        ? nullptr : optimizationCandidateDetailsWindow->findChild<QPushButton*>(
            QStringLiteral("optimizationApplyCandidateAndRun"));
    auto* optimizationCandidateHeader = optimizationCandidateDetailsWindow == nullptr
        ? nullptr : optimizationCandidateDetailsWindow->findChild<QLabel*>(
            QStringLiteral("optimizationCandidateDetailLabel"));
    auto* optimizationCompareTabs = optimizationComparePanel == nullptr
        ? nullptr : optimizationComparePanel->findChild<QTabWidget*>();
    auto* optimizationVariables = optimization.findChild<QTableWidget*>(
        QStringLiteral("optimizationVariablesTable"));
    auto* optimizationParameterSettings = optimization.findChild<QWidget*>(
        QStringLiteral("optimizationParameterSettings"));
    // The frequency summary keeps its own line breaks and shows each line whole.
    const auto summaryFitsText = [](const QLabel* label) {
        return label != nullptr && !label->wordWrap() && label->text().contains(QLatin1Char('\n'))
            && label->width() >= label->sizeHint().width()
            && label->height() >= label->sizeHint().height();
    };
    auto* optimizationMakeVariable = optimization.findChild<QPushButton*>(
        QStringLiteral("optimizationMakeVariable"));
    auto* optimizationObjectiveSettings = optimization.findChild<QWidget*>(
        QStringLiteral("optimizationObjectiveSettings"));
    auto* optimizationObjectivePreset = optimization.findChild<QComboBox*>(
        QStringLiteral("optimizationObjectivePreset"));
    auto* optimizationPresetSwrLimit = optimization.findChild<QDoubleSpinBox*>(
        QStringLiteral("optimizationPresetSwrLimit"));
    auto* optimizationDirectionSetupPanel = optimization.findChild<QWidget*>(
        QStringLiteral("optimizationDirectionSetupPanel"));
    auto* optimizationObjectiveCriteria = optimization.findChild<QTableWidget*>(
        QStringLiteral("optimizationObjectiveCriteria"));
    auto* optimizationSwrWeight = optimization.findChild<QDoubleSpinBox*>(
        QStringLiteral("optimizationSwrWeight"));
    auto* optimizationResistanceWeight = optimization.findChild<QDoubleSpinBox*>(
        QStringLiteral("optimizationResistanceWeight"));
    auto* optimizationResistanceTarget = optimization.findChild<QDoubleSpinBox*>(
        QStringLiteral("optimizationResistanceTarget"));
    auto* optimizationReactanceWeight = optimization.findChild<QDoubleSpinBox*>(
        QStringLiteral("optimizationReactanceWeight"));
    auto* optimizationReactanceTarget = optimization.findChild<QDoubleSpinBox*>(
        QStringLiteral("optimizationReactanceTarget"));
    auto* optimizationSearchBudgetLabel = optimization.findChild<QLabel*>(
        QStringLiteral("optimizationSearchBudgetLabel"));
    auto* optimizationStudySummary = optimization.findChild<QLabel*>(
        QStringLiteral("optimizationStudySummary"));
    auto* optimizationFrequencyMode = optimization.findChild<QComboBox*>(
        QStringLiteral("optimizationFrequencyMode"));
    auto* optimizationFrequencySummary = optimization.findChild<QLabel*>(
        QStringLiteral("optimizationFrequencySummary"));
    auto* optimizationEditFrequencies = optimization.findChild<QPushButton*>(
        QStringLiteral("optimizationEditFrequencies"));
    auto* optimizationFrequencyDialog = optimization.findChild<QDialog*>(
        QStringLiteral("optimizationFrequencyDialog"));
    auto* optimizationSwrGoal = optimization.findChild<QComboBox*>(
        QStringLiteral("optimizationGoal0"));
    auto* optimizationGainGoal = optimization.findChild<QComboBox*>(
        QStringLiteral("optimizationGoal3"));
    auto* optimizationSwrAggregation = optimization.findChild<QComboBox*>(
        QStringLiteral("optimizationAggregation0"));
    auto* optimizationGainAggregation = optimization.findChild<QComboBox*>(
        QStringLiteral("optimizationAggregation3"));
    auto* optimizationSwrValue = optimization.findChild<QDoubleSpinBox*>(
        QStringLiteral("optimizationObjectiveValue0"));
    auto* optimizationResetObjectiveDefaults = optimization.findChild<QPushButton*>(
        QStringLiteral("optimizationResetObjectiveDefaults"));
    auto* optimizationObjectiveSummary = optimization.findChild<QLabel*>(
        QStringLiteral("optimizationObjectiveSummary"));
    auto* optimizationObjectiveWarning = optimization.findChild<QLabel*>(
        QStringLiteral("optimizationObjectiveWarning"));
    auto* optimizationObjectiveExplanation = optimization.findChild<QLabel*>(
        QStringLiteral("optimizationObjectiveExplanation"));
    auto* optimizationEditObjective = optimization.findChild<QPushButton*>(
        QStringLiteral("optimizationEditObjective"));
    auto* optimizationObjectiveDialog = optimization.findChild<QDialog*>(
        QStringLiteral("optimizationObjectiveDialog"));
    auto* optimizationDirectionalFrequencyNote = optimization.findChild<QLabel*>(
        QStringLiteral("optimizationDirectionalFrequencyNote"));
    auto* optimizationDirectionSetupSummary = optimization.findChild<QLabel*>(
        QStringLiteral("optimizationDirectionSetupSummary"));
    auto* optimizationChooseDirection = optimization.findChild<QPushButton*>(
        QStringLiteral("optimizationChooseDirection"));
    auto* optimizationFindMaximumGain = optimization.findChild<QPushButton*>(
        QStringLiteral("optimizationFindMaximumGain"));
    auto* optimizationUseLatestPatternPeak = optimization.findChild<QPushButton*>(
        QStringLiteral("optimizationUseLatestPatternPeak"));
    auto* optimizationLatestPatternPeakStatus = optimization.findChild<QLabel*>(
        QStringLiteral("optimizationLatestPatternPeakStatus"));
    auto* optimizationFrontToBackWeight = optimization.findChild<QDoubleSpinBox*>(
        QStringLiteral("optimizationFrontToBackWeight"));
    auto* optimizationFrontToRearWeight = optimization.findChild<QDoubleSpinBox*>(
        QStringLiteral("optimizationFrontToRearWeight"));
    auto* optimizationFrequencyTable = optimization.findChild<QListWidget*>(
        QStringLiteral("optimizationFrequencyTable"));
    auto* optimizationAddAmateurBand = optimization.findChild<QPushButton*>(
        QStringLiteral("optimizationAddAmateurBand"));
    auto* optimizationClearFrequencies = optimization.findChild<QPushButton*>(
        QStringLiteral("optimizationClearFrequencies"));
    auto* optimizationExplicitFrequencies = optimization.findChild<QWidget*>(
        QStringLiteral("optimizationExplicitFrequencyPanel"));
    auto* optimizationContinuousFrequencies = optimization.findChild<QWidget*>(
        QStringLiteral("optimizationContinuousFrequencyPanel"));
    auto* optimizationContinuousStart = optimization.findChild<QDoubleSpinBox*>(
        QStringLiteral("optimizationContinuousStart"));
    auto* optimizationContinuousStop = optimization.findChild<QDoubleSpinBox*>(
        QStringLiteral("optimizationContinuousStop"));
    auto* optimizationContinuousStep = optimization.findChild<QDoubleSpinBox*>(
        QStringLiteral("optimizationContinuousStep"));
    auto* optimizationWorkload = optimization.findChild<QLabel*>(
        QStringLiteral("optimizationWorkload"));
    auto* optimizationApplyBest = optimization.findChild<QPushButton*>(
        QStringLiteral("optimizationApplyBest"));
    auto* optimizationSearchMethods = optimization.findChild<QComboBox*>(
        QStringLiteral("optimizationSearchMethod"));
    auto* optimizationScoreToleranceLabel = optimization.findChild<QLabel*>(
        QStringLiteral("optimizationScoreToleranceLabel"));
    auto* optimizationResetSearchDefaults = optimization.findChild<QPushButton*>(
        QStringLiteral("optimizationResetSearchDefaults"));
    auto* optimizationAdaptiveMaximum = optimization.findChild<QSpinBox*>(
        QStringLiteral("optimizationAdaptiveMaximumEvaluations"));
    auto* optimizationCandidateCount = optimization.findChild<QSpinBox*>(
        QStringLiteral("optimizationCandidateCount"));
    auto* optimizationAdaptiveScoreTolerance = optimization.findChild<QDoubleSpinBox*>(
        QStringLiteral("optimizationAdaptiveScoreTolerance"));
    auto* optimizationDifferentialEvolutionSettings = optimization.findChild<QWidget*>(
        QStringLiteral("optimizationDifferentialEvolutionSettings"));
    auto* optimizationDifferentialEvolutionPopulation = optimization.findChild<QSpinBox*>(
        QStringLiteral("optimizationDifferentialEvolutionPopulation"));
    auto* optimizationDifferentialEvolutionGenerations = optimization.findChild<QSpinBox*>(
        QStringLiteral("optimizationDifferentialEvolutionGenerations"));
    auto* optimizationDifferentialEvolutionMutation = optimization.findChild<QDoubleSpinBox*>(
        QStringLiteral("optimizationDifferentialEvolutionMutation"));
    auto* optimizationDifferentialEvolutionCrossover = optimization.findChild<QDoubleSpinBox*>(
        QStringLiteral("optimizationDifferentialEvolutionCrossover"));
    auto* optimizationDifferentialEvolutionScoreTolerance =
        optimization.findChild<QDoubleSpinBox*>(
            QStringLiteral("optimizationDifferentialEvolutionScoreTolerance"));
    auto* optimizationDifferentialEvolutionSeed = optimization.findChild<QSpinBox*>(
        QStringLiteral("optimizationDifferentialEvolutionSeed"));
    if (optimizationResultsTable != nullptr) optimizationResultsTable->setRowCount(1);
    optimization.setContext(optimizationSource,
        QStringLiteral("symbol-units.nec"), QStringLiteral("nec2"), {}, 120, false);
    auto parameterizationHelpInvoked = false;
    optimization.setParameterizationHelpCallback(
        [&parameterizationHelpInvoked] { parameterizationHelpInvoked = true; });
    if (optimizationMakeVariable != nullptr)
        optimizationMakeVariable->click();
    const auto optimizerResultsPreserved = optimizationResultsTable != nullptr
        && optimizationResultsTable->rowCount() == 1;
    if (optimizationResultsTable != nullptr) optimizationResultsTable->setRowCount(0);
    if (optimizationFrequencyMode != nullptr) optimizationFrequencyMode->setCurrentIndex(1);
    QString amateurBandSummary;
    QTimer::singleShot(0, &optimization, [&optimization, &amateurBandSummary] {
        auto* dialog = optimization.findChild<QDialog*>(
            QStringLiteral("optimizationAmateurBandDialog"));
        if (dialog == nullptr) return;
        auto* fortyMeters = dialog->findChild<QCheckBox*>(
            QStringLiteral("optimizationAmateurBandCheck2"));
        auto* addSelected = dialog->findChild<QPushButton*>(
            QStringLiteral("optimizationAddSelectedBands"));
        if (fortyMeters != nullptr) fortyMeters->setChecked(true);
        if (auto* summary = dialog->findChild<QLabel*>(
                QStringLiteral("optimizationAmateurBandSummary")))
            amateurBandSummary = summary->text();
        if (addSelected != nullptr) addSelected->click();
    });
    if (optimizationAddAmateurBand != nullptr) optimizationAddAmateurBand->click();
    const auto& fortyMeterPreset = necwb::analysis::amateurBandPresets()[2];
    const auto fortyMeterPoints = necwb::analysis::frequencyPlanPoints({
        .mode = necwb::analysis::FrequencyPlanMode::Explicit, .pointsMHz = {},
        .ranges = {{fortyMeterPreset.startMHz, fortyMeterPreset.endMHz,
            fortyMeterPreset.stepMHz}}}).size();
    if (amateurBandSummary != QStringLiteral("1 bands · %1 frequency points").arg(fortyMeterPoints)) {
        qWarning() << "amateur band summary" << amateurBandSummary;
        return NECWB_SMOKE_FAILURE("optimization amateur band summary");
    }
    QStringList selectedFrequencies;
    if (optimizationFrequencyTable != nullptr) {
        for (auto row = 0; row < optimizationFrequencyTable->count(); ++row)
            selectedFrequencies.push_back(optimizationFrequencyTable->item(row)->text());
    }
    const auto refreshedOptimizationSource = QStringLiteral("CM refreshed model\n")
        + optimizationSource;
    optimization.setContext(refreshedOptimizationSource,
        QStringLiteral("symbol-units.nec"), QStringLiteral("nec2"), {}, 120, false);
    auto sameModelFrequenciesPreserved = optimizationFrequencyMode != nullptr
        && optimizationFrequencyMode->currentData().toInt() == 1
        && optimizationFrequencyTable != nullptr
        && optimizationFrequencyTable->count() == selectedFrequencies.size();
    for (auto row = 0; sameModelFrequenciesPreserved
         && row < optimizationFrequencyTable->count(); ++row) {
        sameModelFrequenciesPreserved = optimizationFrequencyTable->item(row)->text()
            == selectedFrequencies.at(row);
    }
    necwb::ui::AnalysisRunStore optimizationRunStore;
    auto optimizationBaseline = optimizationRunStore.create(QStringLiteral("nec2"),
        QStringLiteral("historical.nec"), QStringLiteral("optimization-baseline"));
    optimizationBaseline.status = QStringLiteral("Completed");
    optimizationRunStore.save(optimizationBaseline);
    auto historicalOptimization = optimizationRunStore.create(QStringLiteral("nec2"),
        QStringLiteral("historical.nec"), QStringLiteral("optimization-session"));
    historicalOptimization.status = QStringLiteral("Completed");
    optimizationRunStore.save(historicalOptimization);
    auto historicalCandidate = optimizationRunStore.create(QStringLiteral("nec2"),
        QStringLiteral("historical.nec"), QStringLiteral("optimization-candidate"),
        historicalOptimization.id);
    historicalCandidate.status = QStringLiteral("Completed");
    optimizationRunStore.save(historicalCandidate);
    auto historicalCandidateTwo = optimizationRunStore.create(QStringLiteral("nec2"),
        QStringLiteral("historical.nec"), QStringLiteral("optimization-candidate"),
        historicalOptimization.id);
    historicalCandidateTwo.status = QStringLiteral("Completed");
    optimizationRunStore.save(historicalCandidateTwo);
    QFile historicalMetadata(QDir(historicalOptimization.directory).filePath(
        QStringLiteral("optimization-session.json")));
    const auto historicalMetadataWritten = historicalMetadata.open(
            QIODevice::WriteOnly | QIODevice::Truncate)
        && historicalMetadata.write(QStringLiteral(
            "{\"frequencyMode\":\"explicit\",\"frequenciesMHz\":[7,14],"
            "\"variable\":\"LONG_FT\",\"variables\":[{\"name\":\"LONG_FT\","
            "\"resolvedValue\":95,\"minimum\":80,\"maximum\":110,"
            "\"tolerance\":0.01},{\"name\":\"FT\",\"resolvedValue\":0.3048,"
            "\"minimum\":0.25,\"maximum\":0.35,\"tolerance\":0.001}],"
            "\"baselineRunId\":\"%1\"}").arg(optimizationBaseline.id).toUtf8()) > 0;
    historicalMetadata.close();
    QFile candidateMetadata(QDir(historicalCandidate.directory).filePath(
        QStringLiteral("optimization.json")));
    const auto candidateMetadataWritten = candidateMetadata.open(
            QIODevice::WriteOnly | QIODevice::Truncate)
        && candidateMetadata.write(
            "{\"variable\":\"LONG_FT\",\"value\":90,\"variables\":[{"
            "\"name\":\"LONG_FT\",\"value\":90},{\"name\":\"FT\",\"value\":0.3}],"
            "\"objective\":\"worst-point-across-frequencies\","
            "\"referenceImpedance\":50,\"swrWeight\":1,\"resistanceWeight\":1,"
            "\"resistanceTargetOhms\":50}") > 0;
    candidateMetadata.close();
    QFile candidateMetadataTwo(QDir(historicalCandidateTwo.directory).filePath(
        QStringLiteral("optimization.json")));
    const auto candidateMetadataTwoWritten = candidateMetadataTwo.open(
            QIODevice::WriteOnly | QIODevice::Truncate)
        && candidateMetadataTwo.write(
            "{\"variable\":\"LONG_FT\",\"value\":92,\"variables\":[{"
            "\"name\":\"LONG_FT\",\"value\":92},{\"name\":\"FT\",\"value\":0.31}],"
            "\"objective\":\"worst-point-across-frequencies\","
            "\"referenceImpedance\":50,\"swrWeight\":1,\"resistanceWeight\":1,"
            "\"resistanceTargetOhms\":50}") > 0;
    candidateMetadataTwo.close();
    const QByteArray candidateOutput =
        " FREQUENCY : 7.0000E+00 MHz\n"
        " --------- ANTENNA INPUT PARAMETERS ---------\n"
        " 1 11 1.0E+00 0.0E+00 1.0E-02 0.0E+00 5.0E+01 0.0E+00 0 0 5.0E-03\n"
        " FREQUENCY : 1.4000E+01 MHz\n"
        " --------- ANTENNA INPUT PARAMETERS ---------\n"
        " 1 11 1.0E+00 0.0E+00 1.0E-02 0.0E+00 7.5E+01 1.5E+01 0 0 5.0E-03\n";
    QFile candidateOutputFile(QDir(historicalCandidate.directory).filePath(
        QStringLiteral("model.out")));
    const auto candidateOutputWritten = candidateOutputFile.open(
            QIODevice::WriteOnly | QIODevice::Truncate)
        && candidateOutputFile.write(candidateOutput) == candidateOutput.size();
    candidateOutputFile.close();
    QFile candidateOutputFileTwo(QDir(historicalCandidateTwo.directory).filePath(
        QStringLiteral("model.out")));
    const auto candidateOutputTwoWritten = candidateOutputFileTwo.open(
            QIODevice::WriteOnly | QIODevice::Truncate)
        && candidateOutputFileTwo.write(candidateOutput) == candidateOutput.size();
    candidateOutputFileTwo.close();
    QFile baselineOutputFile(QDir(optimizationBaseline.directory).filePath(
        QStringLiteral("model.out")));
    const auto baselineOutputWritten = baselineOutputFile.open(
            QIODevice::WriteOnly | QIODevice::Truncate)
        && baselineOutputFile.write(candidateOutput) == candidateOutput.size();
    baselineOutputFile.close();
    const auto historicalFrequencySelectionLoaded = historicalMetadataWritten
        && candidateMetadataWritten && candidateMetadataTwoWritten
        && candidateOutputWritten && candidateOutputTwoWritten && baselineOutputWritten
        && optimization.loadSession(historicalOptimization.id)
        && optimizationFrequencyTable != nullptr
        && optimizationFrequencyTable->count() == 2;
    // Sessions written before the variable table recorded one sweep variable with
    // top-level bounds, and candidates could use the retired SWR-at-frequency objective.
    auto legacyOptimization = optimizationRunStore.create(QStringLiteral("nec2"),
        QStringLiteral("legacy.nec"), QStringLiteral("optimization-session"));
    legacyOptimization.status = QStringLiteral("Completed");
    optimizationRunStore.save(legacyOptimization);
    auto legacyCandidate = optimizationRunStore.create(QStringLiteral("nec2"),
        QStringLiteral("legacy.nec"), QStringLiteral("optimization-candidate"),
        legacyOptimization.id);
    legacyCandidate.status = QStringLiteral("Completed");
    optimizationRunStore.save(legacyCandidate);
    QFile legacyMetadata(QDir(legacyOptimization.directory).filePath(
        QStringLiteral("optimization-session.json")));
    const auto legacyMetadataWritten = legacyMetadata.open(
            QIODevice::WriteOnly | QIODevice::Truncate)
        && legacyMetadata.write(
            "{\"version\":4,\"variable\":\"HALF\",\"minimum\":4,\"maximum\":6,"
            "\"parameterTolerance\":0.05,\"candidateCount\":5,"
            "\"frequencyMode\":\"explicit\",\"frequenciesMHz\":[14.2]}") > 0;
    legacyMetadata.close();
    QFile legacyCandidateMetadata(QDir(legacyCandidate.directory).filePath(
        QStringLiteral("optimization.json")));
    const auto legacyCandidateWritten = legacyCandidateMetadata.open(
            QIODevice::WriteOnly | QIODevice::Truncate)
        && legacyCandidateMetadata.write(
            "{\"variable\":\"HALF\",\"value\":5,\"objective\":\"swr-at-frequency\","
            "\"targetFrequencyMHz\":14.2,\"referenceImpedance\":50,\"swrWeight\":1,"
            "\"forwardThetaDegrees\":80,\"forwardPhiDegrees\":10,"
            "\"directionalEvaluationMode\":2}") > 0;
    legacyCandidateMetadata.close();
    QFile legacyOutput(QDir(legacyCandidate.directory).filePath(QStringLiteral("model.out")));
    const auto legacyOutputWritten = legacyOutput.open(
            QIODevice::WriteOnly | QIODevice::Truncate)
        && legacyOutput.write(candidateOutput) == candidateOutput.size();
    legacyOutput.close();
    necwb::ui::OptimizationWorkspace legacySessionWorkspace;
    auto* legacySummary = legacySessionWorkspace.findChild<QLabel*>(
        QStringLiteral("optimizationStudySummary"));
    auto* legacyResults = legacySessionWorkspace.findChild<QTableWidget*>(
        QStringLiteral("optimizationResultsTable"));
    const auto legacySessionLoaded = legacyMetadataWritten && legacyCandidateWritten
        && legacyOutputWritten
        && legacySessionWorkspace.loadSession(legacyOptimization.id)
        && legacySummary != nullptr
        && legacySummary->text().contains(QStringLiteral("Variables: HALF"))
        && legacySummary->text().contains(QStringLiteral("Objective: SWR"))
        && legacyResults != nullptr && legacyResults->rowCount() == 1;
    QFile cachedCandidateMetadata(QDir(historicalCandidate.directory).filePath(
        QStringLiteral("optimization.json")));
    const auto historicalCandidateResultCached = cachedCandidateMetadata.open(
            QIODevice::ReadOnly)
        && QJsonDocument::fromJson(cachedCandidateMetadata.readAll()).object().contains(
            QStringLiteral("objectiveEvaluation"));
    const auto historicalSetupHidden = historicalFrequencySelectionLoaded
        && optimizationConfiguration != nullptr
        && optimizationConfiguration->isHidden();
    auto* workspaceCandidateScorePlot = optimization.findChild<QWidget*>(
        QStringLiteral("optimizationCandidateScorePlot"));
    const auto historicalObjectiveBreakdownLoaded = historicalFrequencySelectionLoaded
        && workspaceCandidateScorePlot != nullptr
        && workspaceCandidateScorePlot->minimumHeight() >= 240
        && workspaceCandidateScorePlot->property("pointCount").toInt() == 2
        && workspaceCandidateScorePlot->property("seriesCount").toInt() == 3
        && workspaceCandidateScorePlot->property("xAxisLabel").toString()
            == QStringLiteral("Evaluation Number");
    const auto historicalBaselineLoaded = historicalFrequencySelectionLoaded
        && optimizationBaselineStatus != nullptr
        && optimizationBaselineStatus->text().contains(
            QStringLiteral("saved with this optimization session"));
    if (optimizationCompareWithStartingModel != nullptr)
        optimizationCompareWithStartingModel->click();
    application.processEvents();
    const auto historicalBaselineDeltaLoaded = historicalBaselineLoaded
        && optimizationCompareBreakdown != nullptr
        && optimizationCompareBreakdown->text().contains(
            QStringLiteral("Comparison with starting model"));
    const auto candidateScoreTooltip = optimizationResultsTable == nullptr
        || optimizationResultsTable->item(0, 1) == nullptr
        ? QString{} : optimizationResultsTable->item(0, 1)->toolTip();
    if (optimizationResultsTable != nullptr)
        optimizationResultsTable->horizontalHeader()->sectionClicked(1);
    application.processEvents();
    const auto numericCandidateSortingEnabled = optimizationResultsTable != nullptr
        && optimizationResultsTable->horizontalHeader()->isSortIndicatorShown()
        && optimizationResultsTable->horizontalHeader()->sortIndicatorSection() == 1
        && optimizationResultsTable->horizontalHeader()->sortIndicatorOrder()
            == Qt::AscendingOrder
        && candidateScoreTooltip.contains(QStringLiteral("Full objective score:"));
    if (optimizationResultsTable != nullptr)
        optimizationResultsTable->horizontalHeader()->sectionClicked(9);
    application.processEvents();
    const auto informationalCandidateColumnsStayUnsorted = optimizationResultsTable != nullptr
        && optimizationResultsTable->horizontalHeader()->sortIndicatorSection() == 1;
    optimization.leaveHistoricalSession();
    auto activeFrequenciesRestored = optimizationFrequencyMode != nullptr
        && optimizationFrequencyMode->currentData().toInt() == 1
        && optimizationFrequencyTable != nullptr
        && optimizationFrequencyTable->count() == selectedFrequencies.size();
    for (auto row = 0; activeFrequenciesRestored
         && row < optimizationFrequencyTable->count(); ++row) {
        activeFrequenciesRestored = optimizationFrequencyTable->item(row)->text()
            == selectedFrequencies.at(row);
    }
    auto appliedCandidateValues = false;
    optimization.setApplyParameterCallback(
        [&optimization, &refreshedOptimizationSource, &appliedCandidateValues](
            const std::vector<std::pair<QString, double>>& values) {
            appliedCandidateValues = values.size() == 2
                && values.front().first == QStringLiteral("LONG_FT")
                && values.front().second == 90.0
                && values[1].first == QStringLiteral("FT")
                && values[1].second == 0.3;
            auto appliedSource = refreshedOptimizationSource;
            appliedSource.replace(QStringLiteral("LONG_FT=95"), QStringLiteral("LONG_FT=90"));
            appliedSource.replace(QStringLiteral("FT=0.3048"), QStringLiteral("FT=0.3"));
            optimization.setContext(appliedSource, QStringLiteral("symbol-units.nec"),
                QStringLiteral("nec2"), QCoreApplication::applicationFilePath(), 120, true);
            return true;
        });
    optimization.setApplyAndRunCallback([](const auto&) { return true; });
    optimization.setBaselineRunCallback([](const auto&, const auto&) { return true; });
    optimization.setContext(refreshedOptimizationSource,
        QStringLiteral("symbol-units.nec"), QStringLiteral("nec2"),
        QCoreApplication::applicationFilePath(), 120, true);
    const auto candidateRowWithValue = [optimizationResultsTable](QString value) {
        if (optimizationResultsTable == nullptr) return -1;
        for (auto row = 0; row < optimizationResultsTable->rowCount(); ++row) {
            const auto* item = optimizationResultsTable->item(row, 0);
            if (item != nullptr && item->text().contains(value)) return row;
        }
        return -1;
    };
    const auto firstCandidateRow = candidateRowWithValue(QStringLiteral("90.000"));
    const auto secondCandidateRow = candidateRowWithValue(QStringLiteral("92.000"));
    optimizationResultsTable->setCurrentCell(firstCandidateRow, 0);
    optimizationResultsTable->cellDoubleClicked(firstCandidateRow, 0);
    application.processEvents();
    auto* candidateImpedancePlot = optimizationComparePanel->findChild<QWidget*>(
        QStringLiteral("impedanceSweepPlot"));
    const auto candidateDetailsLoaded = optimizationCandidateDetails->rowCount() == 2
        && candidateImpedancePlot != nullptr
        && candidateImpedancePlot->property("seriesCount").toInt() > 0
        && optimizationCandidateReferenceControl != nullptr
        && optimizationCandidateReferenceControl->isHidden()
        && optimizationCompareWithStartingModel != nullptr
        && optimizationCompareWithStartingModel->isChecked()
        && optimizationCompareBreakdown != nullptr
        && optimizationCandidateDetailViews->currentIndex() == 0
        && !optimizationCompareTabs->isTabVisible(2)
        && optimizationCompareTabs->tabToolTip(2).contains(
            QStringLiteral("no directional objective data"))
        && optimizationApplyCandidate->isEnabled()
        && optimizationApplyCandidateAndRun->isEnabled();
    const auto firstCandidateHeader = optimizationCandidateHeader == nullptr
        ? QString{} : optimizationCandidateHeader->text();
    if (secondCandidateRow >= 0)
        optimizationResultsTable->setCurrentCell(secondCandidateRow, 0);
    application.processEvents();
    const auto visibleReviewTracksSelection = optimizationCandidateHeader != nullptr
        && optimizationCandidateHeader->text() != firstCandidateHeader
        && optimizationCandidateHeader->text().contains(QStringLiteral("92.000"));
    if (firstCandidateRow >= 0)
        optimizationResultsTable->setCurrentCell(firstCandidateRow, 0);
    application.processEvents();
    if (optimizationObjectivePreset != nullptr)
        optimizationObjectivePreset->setCurrentText(
            QStringLiteral("Maximize Peak Gain in Cut"));
    necwb::analysis::AnalysisResult candidateDirectionPattern;
    candidateDirectionPattern.radiation = {
        {.frequencyMHz = 7.15, .thetaDegrees = 55.0, .phiDegrees = 0.0,
            .totalGainDb = 6.2},
        {.frequencyMHz = 7.15, .thetaDegrees = 90.0, .phiDegrees = 0.0,
            .totalGainDb = -999.99},
    };
    optimization.setLatestAnalysisResult(candidateDirectionPattern);
    application.processEvents();
    optimizationApplyCandidate->click();
    application.processEvents();
    const auto candidateApplyStatusReported = std::ranges::any_of(
        optimization.findChildren<QLabel*>(), [](const auto* label) {
            return label->text().contains(
                QStringLiteral("baseline will be rebuilt"));
        });
    const auto candidateApplyPreservesDirection = optimizationRun != nullptr
        && optimizationRun->isEnabled()
        && optimizationRun->text() == QStringLiteral("Rebuild Baseline && Optimize")
        && !optimizationRun->toolTip().contains(
            QStringLiteral("Direction setup required"))
        && candidateApplyStatusReported;
    const auto candidateApplyPreservesDetails = candidateDetailsLoaded
        && visibleReviewTracksSelection && appliedCandidateValues
        && optimizationResultsTable->rowCount() == 2
        && optimizationCandidateDetails->rowCount() == 2
        && candidateImpedancePlot->property("seriesCount").toInt() > 0;
    if (!candidateApplyPreservesDirection)
        return NECWB_SMOKE_FAILURE("candidate apply preserves direction");
    if (optimizationObjectivePreset != nullptr)
        optimizationObjectivePreset->setCurrentText(
            QStringLiteral("Keep SWR Below Limit"));
    application.processEvents();
    optimizationCandidateDetailsWindow->hide();
    optimization.restoreCandidateDetailsWindow();
    application.processEvents();
    const auto hiddenCandidateDetailsRestored = optimizationCandidateDetailsWindow->isVisible();
    optimizationCandidateDetailsWindow->showMinimized();
    application.processEvents();
    optimization.restoreCandidateDetailsWindow();
    application.processEvents();
    const auto minimizedCandidateDetailsRestored = optimizationCandidateDetailsWindow->isVisible()
        && !optimizationCandidateDetailsWindow->isMinimized();
    optimizationCandidateDetailsWindow->resize(700, 500);
    application.processEvents();
    optimizationCandidateDetailsWindow->close();
    application.processEvents();
    optimizationCandidateDetailsWindow->hide();
    QSettings{}.remove(QStringLiteral("optimization/candidateReviewSizeV1"));
    QSettings{}.remove(QStringLiteral("optimization/candidateReviewGeometryV1"));
    NECWB_SMOKE_STEP();
    {
        necwb::ui::OptimizationWorkspace persistenceWorkspace;
    }
    QSettings candidateReviewSettings;
    candidateReviewSettings.sync();
    const auto savedCandidateReviewSize = candidateReviewSettings.value(
        QStringLiteral("optimization/candidateReviewSizeV1")).toSize();
    const auto savedCandidateReviewGeometry = candidateReviewSettings.value(
        QStringLiteral("optimization/candidateReviewGeometryV1")).toByteArray();
    const auto candidateReviewGeometryPersisted =
        candidateReviewSettings.status() == QSettings::NoError
        && (!savedCandidateReviewGeometry.isEmpty() || savedCandidateReviewSize.isValid());
    optimization.setContext(refreshedOptimizationSource,
        QStringLiteral("symbol-units.nec"), QStringLiteral("nec2"), {}, 120, false);
    optimizationRunStore.removeGroup(
        historicalOptimization.id, historicalOptimization.directory);
    QTimer::singleShot(0, &optimization, [&optimization] {
        auto* dialog = optimization.findChild<QDialog*>(
            QStringLiteral("optimizationFrequencyDialog"));
        auto* mode = optimization.findChild<QComboBox*>(
            QStringLiteral("optimizationFrequencyMode"));
        if (mode != nullptr) mode->setCurrentIndex(2);
        if (dialog != nullptr) dialog->reject();
    });
    if (optimizationEditFrequencies != nullptr) optimizationEditFrequencies->click();
    const auto frequencyCancelRestored = optimizationFrequencyMode != nullptr
        && optimizationFrequencyMode->currentData().toInt() == 1
        && optimizationFrequencyTable != nullptr
        && optimizationFrequencyTable->count() == selectedFrequencies.size();
    optimization.resize(760, 560);
    application.processEvents();
    const auto frequencyControlsStructured = optimizationExplicitFrequencies != nullptr
        && optimizationAddAmateurBand != nullptr
        && optimizationExplicitFrequencies->isAncestorOf(optimizationAddAmateurBand);
    if (optimizationFrequencyDialog != nullptr) optimizationFrequencyDialog->show();
    application.processEvents();
    const auto frequencyShortcuts = optimizationFrequencyTable == nullptr
        ? QList<QShortcut*>{} : optimizationFrequencyTable->findChildren<QShortcut*>();
    const auto hasDeleteShortcut = std::ranges::any_of(frequencyShortcuts, [](const auto* shortcut) {
        return shortcut->key() == QKeySequence(Qt::Key_Delete);
    });
    const auto hasBackspaceShortcut = std::ranges::any_of(
        frequencyShortcuts, [](const auto* shortcut) {
            return shortcut->key() == QKeySequence(Qt::Key_Backspace);
        });
    if (optimizationFrequencyMode != nullptr) optimizationFrequencyMode->setCurrentIndex(2);
    if (optimizationContinuousStart != nullptr) optimizationContinuousStart->setValue(14.0);
    if (optimizationContinuousStop != nullptr) optimizationContinuousStop->setValue(14.35);
    if (optimizationContinuousStep != nullptr) optimizationContinuousStep->setValue(0.01);
    application.processEvents();
    const auto continuousSweepValid = optimizationContinuousFrequencies != nullptr
        && optimizationContinuousFrequencies->isVisible()
        && optimizationExplicitFrequencies != nullptr
        && !optimizationExplicitFrequencies->isVisible()
        && optimizationWorkload != nullptr
        && optimizationWorkload->text().contains(
            QStringLiteral("7 candidates × 36 frequencies"));
    if (optimizationFrequencyDialog != nullptr) optimizationFrequencyDialog->hide();
    QTimer::singleShot(0, &optimization, [&optimization] {
        auto* dialog = optimization.findChild<QDialog*>(
            QStringLiteral("optimizationObjectiveDialog"));
        auto* goal = optimization.findChild<QComboBox*>(
            QStringLiteral("optimizationGoal0"));
        auto* reference = optimization.findChild<QDoubleSpinBox*>(
            QStringLiteral("optimizationReferenceImpedance"));
        if (goal != nullptr) goal->setCurrentIndex(1);
        if (reference != nullptr) reference->setValue(75.0);
        if (dialog != nullptr) dialog->reject();
    });
    if (optimizationEditObjective != nullptr) optimizationEditObjective->click();
    const auto objectiveCancelRestored = optimizationSwrGoal != nullptr
        && optimizationSwrGoal->currentText() == QStringLiteral("Good Enough ≤")
        && optimizationObjectivePreset != nullptr
        && optimizationObjectivePreset->currentText()
            == QStringLiteral("Keep SWR Below Limit")
        && optimizationObjectiveSummary != nullptr
        && optimizationObjectiveSummary->text().contains(QStringLiteral("50.000"));
    auto directionalPresetReadinessValid = false;
    auto objectivePresetsValid = optimizationObjectivePreset != nullptr
        && optimizationObjectivePreset->count() == 8
        && optimizationPresetSwrLimit != nullptr
        && optimizationPresetSwrLimit->value() == 2.0
        && optimizationObjectiveCriteria != nullptr
        && optimizationObjectiveCriteria->isHidden();
    if (optimizationObjectivePreset != nullptr) {
        optimizationObjectivePreset->setCurrentText(
            QStringLiteral("Minimize Worst-Case SWR"));
        application.processEvents();
        objectivePresetsValid = objectivePresetsValid
            && optimizationSwrGoal != nullptr
            && optimizationSwrGoal->currentText() == QStringLiteral("Minimize")
            && optimizationSwrAggregation != nullptr
            && optimizationSwrAggregation->currentText() == QStringLiteral("Worst Point")
            && optimizationPresetSwrLimit->isHidden()
            && optimizationObjectiveSummary->text().contains(
                QStringLiteral("Minimize the highest SWR"));
        optimizationObjectivePreset->setCurrentText(
            QStringLiteral("Keep SWR Below Limit"));
        application.processEvents();
        objectivePresetsValid = objectivePresetsValid
            && optimizationObjectiveSummary->text().contains(
                QStringLiteral("Accept any candidate"));
        optimizationObjectivePreset->setCurrentText(QStringLiteral("Maximize Peak Gain in Cut"));
        application.processEvents();
        objectivePresetsValid = objectivePresetsValid
            && optimizationPresetSwrLimit->isHidden()
            && optimizationDirectionSetupPanel != nullptr
            && !optimizationDirectionSetupPanel->isHidden()
            && optimizationObjectiveSummary->text().contains(
                QStringLiteral("Maximize Peak Gain in Cut"));
        directionalPresetReadinessValid = optimizationDirectionSetupSummary != nullptr
            && optimizationDirectionSetupSummary->text().contains(
                QStringLiteral("Direction setup required"))
            && optimizationLatestPatternPeakStatus != nullptr
            && optimizationLatestPatternPeakStatus->text().contains(
                QStringLiteral("Use Find Sampled Peak or Choose"))
            && optimizationRun != nullptr && !optimizationRun->isEnabled()
            && optimizationRun->toolTip().contains(
                QStringLiteral("Direction setup required"))
            && optimizationObjectiveWarning != nullptr
            && !optimizationObjectiveWarning->isHidden()
            && optimizationObjectiveWarning->text().contains(
                QStringLiteral("Direction setup required"));
        optimizationObjectivePreset->setCurrentText(QStringLiteral("Keep SWR Below Limit"));
        application.processEvents();
    }
    auto goalAwareBandEvaluationValid = false;
    if (optimizationSwrGoal != nullptr && optimizationSwrAggregation != nullptr) {
        optimizationSwrGoal->setCurrentIndex(1);
        application.processEvents();
        const auto maximizeWorst = optimizationSwrAggregation->currentText()
                == QStringLiteral("Worst Point")
            && optimizationSwrAggregation->currentData().toInt()
                == static_cast<int>(necwb::analysis::OptimizationAggregation::Minimum);
        optimizationSwrGoal->setCurrentIndex(2);
        application.processEvents();
        const auto targetWorst = optimizationSwrAggregation->currentText()
                == QStringLiteral("Worst Error")
            && optimizationSwrAggregation->currentData().toInt()
                == static_cast<int>(necwb::analysis::OptimizationAggregation::Maximum)
            && optimizationSwrAggregation->toolTip().contains(
                QStringLiteral("largest absolute error"));
        if (optimizationResetObjectiveDefaults != nullptr)
            optimizationResetObjectiveDefaults->click();
        application.processEvents();
        goalAwareBandEvaluationValid = maximizeWorst && targetWorst
            && !optimizationSwrGoal->toolTip().isEmpty()
            && !optimizationSwrAggregation->toolTip().isEmpty()
            && optimizationSwrGoal->currentText() == QStringLiteral("Minimize")
            && optimizationSwrAggregation->currentText() == QStringLiteral("Worst Point")
            && optimizationSwrAggregation->currentData().toInt()
                == static_cast<int>(necwb::analysis::OptimizationAggregation::Maximum)
            && optimizationObjectiveExplanation != nullptr
            && optimizationObjectiveExplanation->text().contains(
                QStringLiteral("Minimize the highest SWR"));
    }
    if (optimizationFrontToBackWeight != nullptr)
        optimizationFrontToBackWeight->setValue(1.0);
    application.processEvents();
    const auto patternRunPrerequisiteVisible = optimizationUseLatestPatternPeak != nullptr
        && !optimizationUseLatestPatternPeak->isEnabled()
        && optimizationLatestPatternPeakStatus != nullptr
        && optimizationLatestPatternPeakStatus->text().contains(
            QStringLiteral("Run the active model"));
    if (optimizationFrontToBackWeight != nullptr)
        optimizationFrontToBackWeight->setValue(0.0);
    auto requestedMaximumGainFrequency = 0.0;
    optimization.setFindMaximumGainCallback(
        [&requestedMaximumGainFrequency](double frequencyMHz) {
            requestedMaximumGainFrequency = frequencyMHz;
            return false;
        });
    optimization.setModelValid(true);
    if (optimizationFindMaximumGain != nullptr)
        optimizationFindMaximumGain->click();
    optimization.setModelValid(false);
    const auto maximumGainActionValid = optimizationFindMaximumGain != nullptr
        && requestedMaximumGainFrequency > 0.0
        && optimizationFindMaximumGain->text() == QStringLiteral("Find Sampled Peak (5° grid)…")
        && optimizationFindMaximumGain->toolTip().contains(
            QStringLiteral("does not start optimization or modify the NEC model"));
    necwb::analysis::AnalysisResult latestPattern;
    latestPattern.radiation = {
        {.frequencyMHz = 7.15, .thetaDegrees = 55.0, .phiDegrees = 0.0,
            .totalGainDb = 6.2},
        {.frequencyMHz = 7.15, .thetaDegrees = 90.0, .phiDegrees = 0.0,
            .totalGainDb = -999.99},
    };
    optimization.setLatestAnalysisResult(latestPattern);
    application.processEvents();
    const auto latestPatternPeakAutoSeeded = optimizationDirectionSetupSummary != nullptr
        && optimizationDirectionSetupSummary->text().contains(
            QStringLiteral("elevation 35.000°"));
    const auto automaticDirectionVisible = optimizationDirectionSetupSummary != nullptr
        && optimizationDirectionSetupSummary->text().contains(
            QStringLiteral("strongest gain · elevation 35.000°"));
    auto directionalPresetAutoSeeded = false;
    auto directionalPresetReadyText = false;
    auto directionalPresetPeakAngle = false;
    if (optimizationObjectivePreset != nullptr) {
        optimizationObjectivePreset->setCurrentText(QStringLiteral("Maximize Peak Gain in Cut"));
        application.processEvents();
        directionalPresetReadyText = optimizationDirectionSetupSummary != nullptr
            && optimizationDirectionSetupSummary->text().contains(
                QStringLiteral("Direction ready"));
        directionalPresetPeakAngle = optimizationDirectionSetupSummary != nullptr
            && optimizationDirectionSetupSummary->text().contains(
                QStringLiteral("elevation 35.000°"));
        directionalPresetAutoSeeded = directionalPresetReadyText
            && directionalPresetPeakAngle;
        optimizationObjectivePreset->setCurrentText(QStringLiteral("Custom"));
        if (optimizationResetObjectiveDefaults != nullptr)
            optimizationResetObjectiveDefaults->click();
        application.processEvents();
    }
    if (optimizationFrontToBackWeight != nullptr)
        optimizationFrontToBackWeight->setValue(1.0);
    auto directionDialogStructured = false;
    QTimer::singleShot(0, &optimization, [&directionDialogStructured] {
        auto* dialog = topLevelDialog(QStringLiteral("optimizationDirectionStrategyDialog"));
        if (dialog == nullptr) return;
        auto* pattern = dialog->findChild<QComboBox*>(
            QStringLiteral("directionSetupPattern"));
        auto* sliceAngle = dialog->findChild<QDoubleSpinBox*>(
            QStringLiteral("directionSetupSliceAngle"));
        auto* measurement = dialog->findChild<QComboBox*>(
            QStringLiteral("directionSetupMeasurement"));
        auto* gainAngle = dialog->findChild<QDoubleSpinBox*>(
            QStringLiteral("directionSetupGainAngle"));
        directionDialogStructured = pattern != nullptr && pattern->count() == 2
            && sliceAngle != nullptr && sliceAngle->value() == 35.0
            && measurement != nullptr && measurement->count() == 2
            && gainAngle != nullptr;
        dialog->reject();
    });
    if (optimizationChooseDirection != nullptr) optimizationChooseDirection->click();
    auto manualDirectionPreserved = false;
    QTimer::singleShot(0, &optimization, [&manualDirectionPreserved] {
        auto* dialog = topLevelDialog(QStringLiteral("optimizationDirectionStrategyDialog"));
        if (dialog == nullptr) return;
        auto* pattern = dialog->findChild<QComboBox*>(
            QStringLiteral("directionSetupPattern"));
        auto* sliceAngle = dialog->findChild<QDoubleSpinBox*>(
            QStringLiteral("directionSetupSliceAngle"));
        auto* measurement = dialog->findChild<QComboBox*>(
            QStringLiteral("directionSetupMeasurement"));
        if (pattern != nullptr) pattern->setCurrentIndex(0);
        if (sliceAngle != nullptr) sliceAngle->setValue(20.0);
        if (measurement != nullptr) measurement->setCurrentIndex(0);
        manualDirectionPreserved = pattern != nullptr && sliceAngle != nullptr
            && measurement != nullptr;
        dialog->accept();
    });
    if (optimizationChooseDirection != nullptr) optimizationChooseDirection->click();
    optimization.setLatestAnalysisResult(latestPattern);
    manualDirectionPreserved = manualDirectionPreserved
        && optimizationDirectionSetupSummary != nullptr
        && optimizationDirectionSetupSummary->text().contains(
            QStringLiteral("Azimuth pattern · strongest gain · elevation 20.000°"));
    QTimer::singleShot(0, &optimization, [] {
        auto* dialog = topLevelDialog(QStringLiteral("optimizationDirectionStrategyDialog"));
        if (dialog == nullptr) return;
        auto* sliceAngle = dialog->findChild<QDoubleSpinBox*>(
            QStringLiteral("directionSetupSliceAngle"));
        if (sliceAngle != nullptr) sliceAngle->setValue(0.0);
        dialog->accept();
    });
    if (optimizationChooseDirection != nullptr) optimizationChooseDirection->click();
    application.processEvents();
    const auto nullCutWarningVisible = optimizationLatestPatternPeakStatus != nullptr
        && optimizationLatestPatternPeakStatus->text().contains(
            QStringLiteral("contains only pattern nulls"));
    if (optimizationUseLatestPatternPeak != nullptr)
        optimizationUseLatestPatternPeak->click();
    const auto latestPatternPeakApplied = optimizationUseLatestPatternPeak != nullptr
        && optimizationUseLatestPatternPeak->isEnabled()
        && optimizationLatestPatternPeakStatus != nullptr
        && optimizationLatestPatternPeakStatus->text().contains(QStringLiteral("@ El 35°"))
        && optimizationObjectiveSummary != nullptr
        && optimizationObjectiveSummary->text().contains(
            QStringLiteral("Track peak · Azimuth cut at El 35° (NEC θ 55°)"))
        && optimizationDirectionSetupSummary != nullptr
        && optimizationDirectionSetupSummary->text().contains(
            QStringLiteral("elevation 35.000°"));
    // A new pattern must replace the cached pattern-peak result.
    auto replacedPattern = latestPattern;
    replacedPattern.radiation.front().thetaDegrees = 40.0;
    optimization.setLatestAnalysisResult(replacedPattern);
    application.processEvents();
    const auto replacedPatternPeakShown = optimizationLatestPatternPeakStatus != nullptr
        && optimizationLatestPatternPeakStatus->text().contains(
            QStringLiteral("@ El 50°"));
    const auto perCriterionDirectionalObjectiveValid = optimizationDirectionalFrequencyNote != nullptr
        && optimizationDirectionalFrequencyNote->text().contains(
            QStringLiteral("Each criterion independently"))
        && patternRunPrerequisiteVisible && latestPatternPeakAutoSeeded
        && maximumGainActionValid
        && automaticDirectionVisible
        && manualDirectionPreserved
        && nullCutWarningVisible
        && latestPatternPeakApplied && replacedPatternPeakShown && directionDialogStructured;
    if (optimizationFrontToBackWeight != nullptr)
        optimizationFrontToBackWeight->setValue(0.0);
    const auto perCriterionFrequencyPlanValid = optimizationFrequencyMode != nullptr
        && optimizationFrequencyMode->isEnabled()
        && optimizationContinuousFrequencies != nullptr
        && !optimizationContinuousFrequencies->isHidden();
    if (optimizationSearchMethods != nullptr) optimizationSearchMethods->setCurrentIndex(1);
    application.processEvents();
    if (optimizationVariables != nullptr && optimizationVariables->rowCount() > 1)
        optimizationVariables->item(1, 0)->setCheckState(Qt::Checked);
    if (optimizationAdaptiveMaximum != nullptr) optimizationAdaptiveMaximum->setValue(35);
    if (optimizationAdaptiveScoreTolerance != nullptr)
        optimizationAdaptiveScoreTolerance->setValue(3.0);
    if (optimizationResetSearchDefaults != nullptr) optimizationResetSearchDefaults->click();
    const auto adaptiveGridAligned = optimizationVariables != nullptr
        && optimizationVariables->isVisible()
        && optimizationAdaptiveMaximum != nullptr && optimizationAdaptiveMaximum->isVisible()
        && optimizationAdaptiveScoreTolerance != nullptr
        && optimizationAdaptiveScoreTolerance->isVisible()
        && optimizationSearchBudgetLabel != nullptr
        && optimizationSearchBudgetLabel->alignment()
            == (Qt::AlignRight | Qt::AlignVCenter);
    const auto adaptiveControlsValid = optimizationSearchMethods != nullptr
        && optimizationSearchMethods->count() == 4
        && optimizationSearchMethods->itemText(0) == QStringLiteral("Parameter Sweep")
        && optimizationSearchMethods->itemText(1) == QStringLiteral("Adaptive Optimize")
        && optimizationSearchMethods->itemText(2) == QStringLiteral("Nelder-Mead")
        && optimizationSearchMethods->itemText(3) == QStringLiteral("Differential Evolution")
        && optimizationScoreToleranceLabel != nullptr
        && optimizationScoreToleranceLabel->isVisible()
        && optimizationAdaptiveMaximum != nullptr && optimizationAdaptiveMaximum->value() == 21
        && optimizationAdaptiveScoreTolerance != nullptr
        && optimizationAdaptiveScoreTolerance->value() == 0.001
        && optimizationWorkload != nullptr
        && optimizationWorkload->text().contains(QStringLiteral("Up to 21 candidates"))
        && optimizationStudySummary != nullptr
        && optimizationStudySummary->text().contains(QStringLiteral("2 parameter(s)"))
        && adaptiveGridAligned;
    if (optimizationSearchMethods != nullptr) optimizationSearchMethods->setCurrentIndex(2);
    application.processEvents();
    const auto nelderMeadControlsValid = optimizationSearchMethods != nullptr
        && !optimizationSearchMethods->itemData(2, Qt::ToolTipRole).toString().isEmpty()
        && optimizationVariables != nullptr && optimizationVariables->isVisible()
        && optimizationAdaptiveMaximum != nullptr && optimizationAdaptiveMaximum->isVisible()
        && optimizationAdaptiveScoreTolerance != nullptr
        && optimizationAdaptiveScoreTolerance->isVisible()
        && optimizationWorkload != nullptr
        && optimizationWorkload->text().contains(QStringLiteral("Up to 21 candidates"));
    if (optimizationSearchMethods != nullptr) optimizationSearchMethods->setCurrentIndex(3);
    application.processEvents();
    const auto differentialEvolutionControlsValid = optimizationSearchMethods != nullptr
        && !optimizationSearchMethods->itemData(3, Qt::ToolTipRole).toString().isEmpty()
        && optimizationVariables != nullptr && optimizationVariables->isVisible()
        && optimizationDifferentialEvolutionSettings != nullptr
        && optimizationDifferentialEvolutionSettings->isVisible()
        && optimizationAdaptiveMaximum != nullptr && !optimizationAdaptiveMaximum->isVisible()
        && optimizationAdaptiveScoreTolerance != nullptr
        && !optimizationAdaptiveScoreTolerance->isVisible()
        && optimizationDifferentialEvolutionPopulation != nullptr
        && optimizationDifferentialEvolutionPopulation->value() == 12
        && optimizationDifferentialEvolutionGenerations != nullptr
        && optimizationDifferentialEvolutionGenerations->value() == 20
        && optimizationDifferentialEvolutionMutation != nullptr
        && optimizationDifferentialEvolutionMutation->value() == 0.8
        && optimizationDifferentialEvolutionCrossover != nullptr
        && optimizationDifferentialEvolutionCrossover->value() == 0.9
        && optimizationDifferentialEvolutionScoreTolerance != nullptr
        && optimizationDifferentialEvolutionScoreTolerance->value() == 0.001
        && optimizationDifferentialEvolutionSeed != nullptr
        && optimizationDifferentialEvolutionSeed->value() == 5489
        && optimizationWorkload != nullptr
        && optimizationWorkload->text().contains(QStringLiteral("Up to 252 candidates"));
    if (optimizationSearchMethods != nullptr) optimizationSearchMethods->setCurrentIndex(0);
    if (optimizationCandidateCount != nullptr) optimizationCandidateCount->setValue(12);
    if (optimizationResetSearchDefaults != nullptr) optimizationResetSearchDefaults->click();
    application.processEvents();
    const auto sweepControlsValid = optimizationScoreToleranceLabel != nullptr
        && !optimizationScoreToleranceLabel->isVisible()
        && optimizationCandidateCount != nullptr
        && optimizationCandidateCount->value() == 7;
    necwb::ui::OptimizationWorkspace sweepSelectionWorkspace;
    sweepSelectionWorkspace.setContext(optimizationSource,
        QStringLiteral("symbol-units.nec"), QStringLiteral("nec2"), {}, 120, true);
    application.processEvents();
    auto* sweepSelectionMethod = sweepSelectionWorkspace.findChild<QComboBox*>(
        QStringLiteral("optimizationSearchMethod"));
    auto* sweepSelectionVariables = sweepSelectionWorkspace.findChild<QTableWidget*>(
        QStringLiteral("optimizationVariablesTable"));
    auto* sweepSelectionRun = sweepSelectionWorkspace.findChild<QPushButton*>(
        QStringLiteral("optimizationRun"));
    auto* sweepSelectionSummary = sweepSelectionWorkspace.findChild<QLabel*>(
        QStringLiteral("optimizationStudySummary"));
    auto sweepSelectionValid = sweepSelectionMethod != nullptr
        && sweepSelectionVariables != nullptr && sweepSelectionRun != nullptr
        && sweepSelectionSummary != nullptr
        && sweepSelectionVariables->rowCount() == 3
        && !sweepSelectionVariables->isHidden()
        && sweepSelectionMethod->currentText() == QStringLiteral("Parameter Sweep")
        && sweepSelectionSummary->text().contains(
            QStringLiteral("Goal: Minimize Worst-Case SWR"));
    if (sweepSelectionValid) {
        sweepSelectionMethod->setCurrentIndex(1);
        sweepSelectionVariables->item(1, 0)->setCheckState(Qt::Checked);
        sweepSelectionMethod->setCurrentIndex(0);
        application.processEvents();
        sweepSelectionValid = sweepSelectionVariables->item(0, 0)->checkState() == Qt::Checked
            && sweepSelectionVariables->item(1, 0)->checkState() == Qt::Checked
            && !sweepSelectionRun->isEnabled()
            && sweepSelectionRun->toolTip().contains(QStringLiteral("Check exactly one"));
        sweepSelectionVariables->item(2, 0)->setCheckState(Qt::Checked);
        application.processEvents();
        sweepSelectionValid = sweepSelectionValid
            && sweepSelectionVariables->item(0, 0)->checkState() == Qt::Unchecked
            && sweepSelectionVariables->item(1, 0)->checkState() == Qt::Unchecked
            && sweepSelectionVariables->item(2, 0)->checkState() == Qt::Checked
            && !sweepSelectionRun->toolTip().contains(QStringLiteral("Check exactly one"))
            && sweepSelectionSummary->text().contains(QStringLiteral("HALF"));
    }
    // Compact sidebar: short table headers, Method before the table in tab order, and a
    // visible gap between the search budget label and its spin box.
    auto compactSearchSectionValid = false;
    if (sweepSelectionValid) {
        sweepSelectionWorkspace.resize(900, 600);
        sweepSelectionWorkspace.show();
        application.processEvents();
        auto* budgetLabel = sweepSelectionWorkspace.findChild<QLabel*>(
            QStringLiteral("optimizationSearchBudgetLabel"));
        auto* candidateCount = sweepSelectionWorkspace.findChild<QSpinBox*>(
            QStringLiteral("optimizationCandidateCount"));
        auto* focus = sweepSelectionMethod->nextInFocusChain();
        while (focus != sweepSelectionVariables && focus != candidateCount
            && focus != sweepSelectionMethod)
            focus = focus->nextInFocusChain();
        compactSearchSectionValid = focus == sweepSelectionVariables
            && sweepSelectionVariables->horizontalHeaderItem(3)->text() == QStringLiteral("Min")
            && sweepSelectionVariables->horizontalHeaderItem(5)->text() == QStringLiteral("Tol.")
            && budgetLabel != nullptr && candidateCount != nullptr
            && candidateCount->geometry().left() - budgetLabel->geometry().right() > 4;
        sweepSelectionWorkspace.hide();
    }
    // Applying a preset silences the objective controls while restoring them; afterwards an
    // edit must still mark the objective Custom.
    auto presetControlsLiveAfterRestore = false;
    if (auto* preset = sweepSelectionWorkspace.findChild<QComboBox*>(
            QStringLiteral("optimizationObjectivePreset"))) {
        auto* swrWeight = sweepSelectionWorkspace.findChild<QDoubleSpinBox*>(
            QStringLiteral("optimizationSwrWeight"));
        preset->setCurrentText(QStringLiteral("Balance SWR and Gain"));
        application.processEvents();
        const auto presetApplied = preset->currentText() == QStringLiteral("Balance SWR and Gain");
        if (swrWeight != nullptr) swrWeight->setValue(swrWeight->value() + 1.0);
        application.processEvents();
        presetControlsLiveAfterRestore = presetApplied && swrWeight != nullptr
            && preset->currentText() == QStringLiteral("Custom");
    }
    auto wheelProtected = false;
    if (optimizationCandidateCount != nullptr) {
        optimizationCandidateCount->clearFocus();
        const auto priorValue = optimizationCandidateCount->value();
        QWheelEvent wheelEvent(QPointF(4, 4), QPointF(4, 4), {}, QPoint(0, 120),
            Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
        QApplication::sendEvent(optimizationCandidateCount, &wheelEvent);
        wheelProtected = optimizationCandidateCount->value() == priorValue;
    }
    const auto optimizationDecimalControls = optimization.findChildren<QDoubleSpinBox*>();
    const auto optimizerUsesThreeDecimals = std::ranges::all_of(
        optimizationDecimalControls, [](const auto* control) { return control->decimals() == 3; });
    const auto compactSetupValid = optimizationSetupContent != nullptr
        && optimizationVariableSection != nullptr
        && optimizationFrequencySection != nullptr
        && optimizationObjectiveSection != nullptr
        && optimization.findChild<QTabWidget*>(
            QStringLiteral("optimizationConfigurationTabs")) == nullptr
        && optimization.findChild<QTabWidget*>(
            QStringLiteral("optimizationResultViews")) == nullptr
        && optimizationComparePanel != nullptr
        && optimizationCandidateDetailsWindow != nullptr
        && optimizationCandidateDetailsWindow->isAncestorOf(optimizationComparePanel)
        && optimizationBaselineStatus != nullptr
        && optimizationBaselineStatus->text().contains(
            QStringLiteral("Optimization baseline"))
        && optimizationRun != nullptr
        && optimizationRun->text() == QStringLiteral("Rebuild Baseline && Optimize");
    necwb::ui::OptimizationWorkspace baselineStartWorkspace;
    auto baselineRequested = false;
    baselineStartWorkspace.setBaselineRunCallback(
        [&baselineRequested](const necwb::analysis::FrequencyPlan& plan,
            const necwb::analysis::OptimizationObjectiveSpec& objective) {
            baselineRequested = necwb::analysis::frequencyPlanPoints(plan).size() == 1
                && objective.swrWeight > 0.0;
            return true;
        });
    baselineStartWorkspace.setContext(optimizationSource,
        QStringLiteral("baseline-start.nec"), QStringLiteral("nec2"),
        QCoreApplication::applicationFilePath(), 120, true);
    auto* baselineStartButton = baselineStartWorkspace.findChild<QPushButton*>(
        QStringLiteral("optimizationRun"));
    const auto baselineStartTooltipValid = baselineStartButton != nullptr
        && baselineStartButton->toolTip().contains(
            QStringLiteral("Normal Results are not populated"));
    if (baselineStartButton != nullptr) baselineStartButton->click();
    const auto baselineOrchestrationValid = baselineRequested
        && baselineStartTooltipValid
        && baselineStartButton != nullptr
        && baselineStartButton->text() == QStringLiteral("Building Baseline…");
    baselineStartWorkspace.finishOptimizationBaseline(false,
        QStringLiteral("expected smoke-test stop"));
    if (const auto nec2c = QStandardPaths::findExecutable(QStringLiteral("nec2c")); nec2c.isEmpty()) {
        qWarning() << "nec2c not found; skipping the optimization metadata tolerance check";
    } else {
        // Session and candidate metadata record the tolerance the study ran with, not the
        // Differential Evolution one beside it.
        necwb::ui::OptimizationWorkspace toleranceWorkspace;
        toleranceWorkspace.setContext(optimizationSource, QStringLiteral("tolerance.nec"),
            QStringLiteral("nec2"), nec2c, 60, true);
        necwb::analysis::AnalysisResult toleranceBaseline;
        toleranceBaseline.feedpoints = {{.frequencyMHz = 7.15, .wireTag = 1, .segment = 11,
            .voltage = {1.0, 0.0}, .current = {0.02, 0.0}, .impedance = {50.0, 0.0}}};
        necwb::ui::AnalysisRunRecord toleranceRecord;
        toleranceRecord.id = QStringLiteral("tolerance-baseline");
        toleranceRecord.backend = QStringLiteral("nec2");
        toleranceRecord.referenceImpedanceOhms = 50.0;
        toleranceRecord.impedanceFrequenciesMHz = {7.15};
        toleranceRecord.modelFingerprint = QString::fromStdString(
            necwb::analysis::optimizationModelFingerprint(necwb::nec::NecSymbolResolver{}
                .resolve(optimizationSource.toStdString()).generatedDeck));
        toleranceWorkspace.setOptimizationBaseline(toleranceRecord, toleranceBaseline);
        auto* method = toleranceWorkspace.findChild<QComboBox*>(
            QStringLiteral("optimizationSearchMethod"));
        auto* adaptiveTolerance = toleranceWorkspace.findChild<QDoubleSpinBox*>(
            QStringLiteral("optimizationAdaptiveScoreTolerance"));
        auto* evolutionTolerance = toleranceWorkspace.findChild<QDoubleSpinBox*>(
            QStringLiteral("optimizationDifferentialEvolutionScoreTolerance"));
        auto* run = toleranceWorkspace.findChild<QPushButton*>(QStringLiteral("optimizationRun"));
        if (method == nullptr || adaptiveTolerance == nullptr || evolutionTolerance == nullptr
            || run == nullptr)
            return NECWB_SMOKE_FAILURE("optimization tolerance controls");
        method->setCurrentIndex(method->findData(1));
        adaptiveTolerance->setValue(0.25);
        evolutionTolerance->setValue(0.75);
        necwb::ui::AnalysisRunStore toleranceStore;
        const auto before = toleranceStore.load().size();
        run->click();
        const auto metadataOf = [&](const QString& runType, const QString& file) {
            for (const auto& record : toleranceStore.load()) {
                if (record.runType != runType || record.sourceFile != QStringLiteral("tolerance.nec"))
                    continue;
                QFile json(QDir(record.directory).filePath(file));
                if (json.open(QIODevice::ReadOnly)) return QJsonDocument::fromJson(json.readAll()).object();
            }
            return QJsonObject{};
        };
        QElapsedTimer waited;
        waited.start();
        while (metadataOf(QStringLiteral("optimization-candidate"),
                   QStringLiteral("optimization.json")).isEmpty() && waited.elapsed() < 20000)
            application.processEvents(QEventLoop::AllEvents, 50);
        toleranceWorkspace.cancelAndWait();
        const auto session = metadataOf(QStringLiteral("optimization-session"),
            QStringLiteral("optimization-session.json"));
        const auto candidate = metadataOf(QStringLiteral("optimization-candidate"),
            QStringLiteral("optimization.json"));
        const auto toleranceRecorded = toleranceStore.load().size() > before
            && session.value(QStringLiteral("searchMethod")).toString() == QStringLiteral("adaptive")
            && session.value(QStringLiteral("scoreTolerance")).toDouble() == 0.25
            && candidate.value(QStringLiteral("searchMethod")).toString() == QStringLiteral("adaptive")
            && candidate.value(QStringLiteral("scoreTolerance")).toDouble() == 0.25
            && candidate.value(QStringLiteral("swrWeight")) == session.value(QStringLiteral("swrWeight"))
            && candidate.value(QStringLiteral("frequenciesMHz")) == session.value(QStringLiteral("frequenciesMHz"));
        for (const auto& record : toleranceStore.load())
            if (record.sourceFile == QStringLiteral("tolerance.nec") && record.parentId.isEmpty())
                toleranceStore.removeGroup(record.id, record.directory);
        if (!toleranceRecorded) {
            qWarning() << "optimization tolerance" << session << candidate;
            return NECWB_SMOKE_FAILURE("optimization metadata tolerance");
        }
        // A study runs on the model as it was when it started; applying a candidate after the
        // model changed asks first, listing what differs, while the applied values themselves
        // are not a change.
        necwb::ui::OptimizationWorkspace changedWorkspace;
        changedWorkspace.setContext(optimizationSource, QStringLiteral("changed.nec"),
            QStringLiteral("nec2"), nec2c, 60, true);
        changedWorkspace.setOptimizationBaseline(toleranceRecord, toleranceBaseline);
        auto applied = 0;
        changedWorkspace.setApplyParameterCallback(
            [&applied](const std::vector<std::pair<QString, double>>&) { return ++applied, true; });
        auto* points = changedWorkspace.findChild<QSpinBox*>(
            QStringLiteral("optimizationCandidateCount"));
        auto* changedRun = changedWorkspace.findChild<QPushButton*>(QStringLiteral("optimizationRun"));
        auto* applyBest = changedWorkspace.findChild<QPushButton*>(
            QStringLiteral("optimizationApplyBest"));
        if (points == nullptr || changedRun == nullptr || applyBest == nullptr)
            return NECWB_SMOKE_FAILURE("optimization apply-after-change controls");
        points->setValue(points->minimum());
        changedRun->click();
        const auto runningAtEdit = changedWorkspace.isRunning();
        auto edited = optimizationSource;
        edited.replace(QStringLiteral("0.001"), QStringLiteral("0.002"));
        changedWorkspace.setContext(edited, QStringLiteral("changed.nec"),
            QStringLiteral("nec2"), nec2c, 60, true);
        QElapsedTimer changedWait;
        changedWait.start();
        while (changedWorkspace.isRunning() && changedWait.elapsed() < 30000)
            application.processEvents(QEventLoop::AllEvents, 50);
        QString promptText;
        const auto answer = [&promptText](QMessageBox::StandardButton button) {
            QTimer::singleShot(0, [&promptText, button] {
                if (auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) {
                    promptText = box->text() + QLatin1Char('\n') + box->informativeText();
                    box->button(button)->click();
                }
            });
        };
        answer(QMessageBox::No);
        applyBest->click();
        const auto declined = applied == 0
            && promptText.startsWith(QStringLiteral("The model changed since this optimization started"))
            && promptText.contains(QStringLiteral("GW (line 4), field 9: 0.001 → 0.002"));
        answer(QMessageBox::Yes);
        applyBest->click();
        const auto appliedAnyway = applied == 1;
        // Back to the model the study ran on, with a different optimized value: no question.
        promptText.clear();
        auto revalued = optimizationSource;
        revalued.replace(QStringLiteral("LONG_FT=95"), QStringLiteral("LONG_FT=97"));
        changedWorkspace.setContext(revalued, QStringLiteral("changed.nec"),
            QStringLiteral("nec2"), nec2c, 60, true);
        applyBest->click();
        application.processEvents();
        const auto unchangedApplies = applied == 2 && promptText.isEmpty();
        for (const auto& record : toleranceStore.load())
            if (record.sourceFile == QStringLiteral("changed.nec") && record.parentId.isEmpty())
                toleranceStore.removeGroup(record.id, record.directory);
        if (!runningAtEdit || !declined || !appliedAnyway || !unchangedApplies) {
            qWarning() << "apply after change" << runningAtEdit << declined << appliedAnyway
                       << unchangedApplies << applied << promptText;
            return NECWB_SMOKE_FAILURE("optimization asks before applying to a changed model");
        }
    }
    necwb::ui::OptimizationWorkspace directionalBaselineWorkspace;
    directionalBaselineWorkspace.setContext(optimizationSource,
        QStringLiteral("directional-baseline.nec"), QStringLiteral("nec2"), {}, 120, true);
    directionalBaselineWorkspace.setLatestAnalysisResult(latestPattern);
    auto* directionalBaselinePreset = directionalBaselineWorkspace.findChild<QComboBox*>(
        QStringLiteral("optimizationObjectivePreset"));
    if (directionalBaselinePreset != nullptr) {
        directionalBaselinePreset->setCurrentText(
            QStringLiteral("Maximize Peak Gain in Cut"));
    }
    const auto directionalResolution = necwb::nec::NecSymbolResolver{}.resolve(
        optimizationSource.toStdString());
    necwb::analysis::AnalysisResult mismatchedDirectionalBaseline;
    mismatchedDirectionalBaseline.radiation = {
        {.frequencyMHz = 7.15, .thetaDegrees = 0.0, .phiDegrees = 0.0,
            .totalGainDb = 1.0, .patternIndex = 0},
        {.frequencyMHz = 7.15, .thetaDegrees = 5.0, .phiDegrees = 0.0,
            .totalGainDb = 1.0, .patternIndex = 0},
    };
    necwb::ui::AnalysisRunRecord mismatchedDirectionalRecord;
    mismatchedDirectionalRecord.id = QStringLiteral("mismatched-directional-grid");
    mismatchedDirectionalRecord.backend = QStringLiteral("nec2");
    mismatchedDirectionalRecord.modelFingerprint = QString::fromStdString(
        necwb::analysis::optimizationModelFingerprint(
            directionalResolution.generatedDeck));
    mismatchedDirectionalRecord.radiationCoverage =
        necwb::analysis::optimizationResultCoverage(
            mismatchedDirectionalBaseline).radiation;
    directionalBaselineWorkspace.setOptimizationBaseline(
        mismatchedDirectionalRecord, mismatchedDirectionalBaseline);
    application.processEvents();
    auto mismatchedDirectionalGridReported = false;
    for (auto* window : QApplication::topLevelWidgets()) {
        if (window->objectName() != QStringLiteral("optimizationCandidateDetailsWindow"))
            continue;
        const auto* status = window->findChild<QLabel*>(
            QStringLiteral("optimizationBaselineStatus"));
        if (status != nullptr && status->text().contains(
                QStringLiteral("directional cut grid differs"))) {
            mismatchedDirectionalGridReported = true;
            break;
        }
    }
    necwb::ui::OptimizationWorkspace staleDirectionWorkspace;
    staleDirectionWorkspace.setContext(optimizationSource,
        QStringLiteral("stale-direction.nec"), QStringLiteral("nec2"), {}, 120, true);
    staleDirectionWorkspace.setFindMaximumGainCallback([](double) { return false; });
    staleDirectionWorkspace.setLatestAnalysisResult(latestPattern);
    staleDirectionWorkspace.setContext(QStringLiteral("CM edited\n") + optimizationSource,
        QStringLiteral("stale-direction.nec"), QStringLiteral("nec2"), {}, 120, true);
    auto* staleDirectionStatus = staleDirectionWorkspace.findChild<QLabel*>(
        QStringLiteral("optimizationLatestPatternPeakStatus"));
    auto* staleDirectionButton = staleDirectionWorkspace.findChild<QPushButton*>(
        QStringLiteral("optimizationFindMaximumGain"));
    const auto staleDirectionReported = staleDirectionStatus != nullptr
        && staleDirectionStatus->text().contains(QStringLiteral("direction is stale"))
        && staleDirectionButton != nullptr
        && staleDirectionButton->text() == QStringLiteral("Update Sampled Peak…");
    necwb::ui::OptimizationComparePanel directionalComparison;
    necwb::analysis::AnalysisResult directionalCandidateResult;
    necwb::analysis::AnalysisResult directionalBaselineResult;
    necwb::analysis::OptimizationObjectiveResult directionalCandidateEvaluation;
    directionalCandidateEvaluation.frequencyMetrics = {{
        .frequencyMHz = 14.0,
        .forwardGainDb = 7.0,
        .frontToBackDb = 18.0,
        .frontToRearDb = 15.0,
    }};
    auto directionalBaselineEvaluation = directionalCandidateEvaluation;
    directionalBaselineEvaluation.frequencyMetrics.front().forwardGainDb = 6.5;
    directionalComparison.setBaseline(directionalBaselineResult,
        QStringLiteral("Starting model"));
    directionalComparison.setBaselineStatus(QStringLiteral("Compatible"), true);
    directionalComparison.setCandidate(directionalCandidateResult, {}, {}, directionalCandidateEvaluation,
        directionalBaselineEvaluation);
    auto* directionalComparisonTabs = directionalComparison.findChild<QTabWidget*>(
        QStringLiteral("optimizationCompareTabs"));
    auto* directionalComparisonControl = directionalComparison.findChild<QCheckBox*>(
        QStringLiteral("optimizationCompareWithStartingModel"));
    auto* directionalComparisonPlot = directionalComparison.findChild<QWidget*>(
        QStringLiteral("directionalMetricsPlot"));
    const auto directionalCandidateOnlyVisible = directionalComparisonTabs != nullptr
        && directionalComparisonTabs->isTabVisible(2)
        && directionalComparisonTabs->tabText(2)
            == QStringLiteral("Directional vs Frequency")
        && directionalComparisonPlot != nullptr
        && directionalComparisonPlot->property("seriesCount").toInt() == 3;
    if (directionalComparisonControl != nullptr) directionalComparisonControl->click();
    application.processEvents();
    const auto directionalStartingModelOverlay = directionalCandidateOnlyVisible
        && directionalComparisonControl->isChecked()
        && directionalComparisonPlot->property("seriesCount").toInt() == 6;
    if (!hiddenCandidateDetailsRestored)
        return NECWB_SMOKE_FAILURE("hidden candidate review restore");
    if (!minimizedCandidateDetailsRestored)
        return NECWB_SMOKE_FAILURE("minimized candidate review restore");
    if (!candidateReviewGeometryPersisted)
        return NECWB_SMOKE_FAILURE("candidate review geometry or size persistence");
    if (optimizationCandidateReviewDefaultSize != expectedCandidateReviewSize)
        return NECWB_SMOKE_FAILURE("candidate review responsive default size");
    auto* optimizationFrontToRearRegion = optimization.findChild<QComboBox*>(
        QStringLiteral("optimizationFrontToRearRegion"));
    auto frontToRearRegionSelectable = false;
    if (optimizationFrontToRearRegion != nullptr && optimizationObjectiveCriteria != nullptr) {
        const auto defaultLabel = optimizationObjectiveCriteria->item(5, 0)->text();
        const auto previousRegion = optimizationFrontToRearRegion->currentIndex();
        optimizationFrontToRearRegion->setCurrentIndex(optimizationFrontToRearRegion->findData(
            static_cast<int>(necwb::analysis::FrontToRearRegion::RearHemisphere3D)));
        application.processEvents();
        frontToRearRegionSelectable = optimizationFrontToRearRegion->count() == 2
            && defaultLabel == QStringLiteral("F/R (dB)")
            && optimizationObjectiveCriteria->item(5, 0)->text()
                == QStringLiteral("F/R (3D rear hemisphere) (dB)")
            && optimizationObjectiveCriteria->item(5, 0)->toolTip().contains(
                QStringLiteral("any elevation"));
        optimizationFrontToRearRegion->setCurrentIndex(previousRegion);
        application.processEvents();
    }
    if (optimizationConfiguration == nullptr
        || optimizationWorkspaceSplitter == nullptr
        || optimizationWorkspaceSplitter->orientation() != Qt::Horizontal
        || optimizationWorkspaceSplitter->count() != 2
        || optimizationWorkspaceSplitter->childrenCollapsible()
        || optimizationResultsPanel == nullptr
        || optimizationConfigurationScrollArea == nullptr
        || optimizationConfigurationScrollArea->verticalScrollBarPolicy()
            != Qt::ScrollBarAsNeeded
        || optimizationConfigurationScrollArea->horizontalScrollBarPolicy()
            != Qt::ScrollBarAlwaysOff
        || optimizationResultsTable == nullptr
        || optimizationResultsTable->contextMenuPolicy() != Qt::CustomContextMenu
        || !optimizationResultsTable->toolTip().contains(QStringLiteral("Right-click"))
        || optimizationCandidateHint == nullptr
        || !optimizationCandidateHint->text().contains(
            QStringLiteral("right-click"), Qt::CaseInsensitive)
        || optimizationCandidatePlots == nullptr
        || optimizationCandidateDetailsWindow == nullptr
        || optimizationCandidateDetailsWindow->parentWidget() != nullptr
        || optimizationCandidateDetailsWindow->testAttribute(Qt::WA_QuitOnClose)
        || optimizationCandidateDetailsWindow->isVisible()
        || optimizationCandidateDetailsWindow->windowTitle() != QStringLiteral("Candidate Results")
        || optimizationMargins.left() > 4 || optimizationMargins.top() > 4
        || optimizationMargins.right() > 4 || optimizationMargins.bottom() > 4
        || candidateReviewMargins.left() > 4 || candidateReviewMargins.top() > 4
        || candidateReviewMargins.right() > 4 || candidateReviewMargins.bottom() > 4
        || !staleDirectionReported
        || !directionalStartingModelOverlay
        || optimizationCandidateDetails == nullptr
        || optimizationCandidateDetails->columnCount() != 9
        || optimizationCandidateDetails->verticalHeader()->defaultSectionSize() > 24
        || optimizationResultsTable->verticalHeader()->defaultSectionSize() > 22
        || optimizationDirectionSetupSummary == nullptr
        || optimizationChooseDirection == nullptr
        || optimizationFindMaximumGain == nullptr
        || !optimizationCandidateDetailsWindow->isAncestorOf(
            optimizationCandidateDetails)
        || optimizationCandidateDetailViews == nullptr
        || optimizationCandidateDetailViews->count() != 2
        || optimizationCandidateDetailViews->tabText(0)
            != QStringLiteral("Results")
        || optimizationCandidateDetailViews->tabText(1)
            != QStringLiteral("Frequency Table")
        || optimizationCandidateDetailsWindow->findChild<QWidget*>(
            QStringLiteral("optimizationCandidateDetailPlots")) != nullptr
        || optimizationCandidateDirectionalPlots == nullptr
        || !optimizationCandidateDetailsWindow->isAncestorOf(
            optimizationCandidateDirectionalPlots)
        || optimizationApplyCandidate == nullptr || optimizationApplyCandidate->isEnabled()
        || optimizationApplyCandidateAndRun == nullptr
        || optimizationApplyCandidateAndRun->isEnabled()
        || optimizationApplyCandidateAndRun->toolTip().isEmpty()
        || optimizationCompareTabs == nullptr || optimizationCompareTabs->count() != 4
        || optimizationCompareWithStartingModel == nullptr
        || !candidateComparisonDefaultsOff
        || optimizationCompareTabs->tabText(0) != QStringLiteral("SWR && Impedance")
        || optimizationCompareTabs->tabText(1) != QStringLiteral("2D Pattern")
        || optimizationCompareTabs->tabText(2)
            != QStringLiteral("Directional vs Frequency")
        || optimizationCompareTabs->isTabVisible(2)
        || optimizationCompareTabs->tabText(3) != QStringLiteral("Objective Details")
        || optimizationResultsSplitter == nullptr
        || optimizationResultsSplitter->orientation() != Qt::Vertical
        || optimizationResultsSplitter->count() != 2
        || optimizationResultsSplitter->childrenCollapsible()
        || !optimizationResultsSplitter->isAncestorOf(optimizationResultsTable)
        || !optimizationResultsSplitter->isAncestorOf(optimizationCandidatePlots)
        || optimizationVariables == nullptr
        || optimizationSearchBudgetLabel == nullptr
        || !differentialEvolutionControlsValid
        || optimizationParameterSettings == nullptr
        || optimizationObjectiveSettings == nullptr
        || !objectivePresetsValid
        || !directionalPresetReadinessValid
        || !directionalPresetAutoSeeded
        || !frontToRearRegionSelectable
        || optimizationObjectiveCriteria == nullptr
        || optimizationSwrWeight == nullptr || optimizationSwrWeight->value() != 1.0
        || optimizationResistanceWeight == nullptr || optimizationResistanceWeight->value() != 0.0
        || optimizationResistanceTarget == nullptr || optimizationResistanceTarget->value() != 50.0
        || optimizationReactanceWeight == nullptr || optimizationReactanceWeight->value() != 0.0
        || optimizationReactanceTarget == nullptr || optimizationReactanceTarget->value() != 0.0
        || optimizationStudySummary == nullptr
        || !optimizationStudySummary->text().contains(QStringLiteral("LONG_FT"))
        || !optimizationStudySummary->text().contains(QStringLiteral("Frequencies:"))
        || optimizationFrequencyMode == nullptr
        || optimizationFrequencySummary == nullptr
        || optimizationFrequencySummary->text().isEmpty()
        || optimizationEditFrequencies == nullptr
        || optimizationFrequencyDialog == nullptr
        || optimizationObjectiveSummary == nullptr
        || optimizationObjectiveSummary->text().isEmpty()
        || optimizationEditObjective == nullptr
        || optimizationObjectiveDialog == nullptr
        || optimizationSwrGoal == nullptr || optimizationSwrGoal->count() != 5
        || optimizationSwrGoal->currentText() != QStringLiteral("Minimize")
        || optimizationGainGoal == nullptr
        || optimizationGainGoal->currentText() != QStringLiteral("Maximize")
        || optimizationSwrAggregation == nullptr
        || optimizationSwrAggregation->currentText() != QStringLiteral("Worst Point")
        || optimizationGainAggregation == nullptr
        || optimizationGainAggregation->currentText() != QStringLiteral("Worst Point")
        || optimizationSwrValue == nullptr || optimizationSwrValue->value() != 2.0
        || optimizationResetObjectiveDefaults == nullptr
        || optimizationObjectiveExplanation == nullptr
        || !goalAwareBandEvaluationValid
        || optimizationFrontToRearWeight == nullptr
        || optimizationFrequencyTable == nullptr
        || optimizationAddAmateurBand == nullptr
        || optimizationClearFrequencies == nullptr
        || optimizationExplicitFrequencies == nullptr
        || optimizationContinuousStart == nullptr
        || optimizationContinuousStop == nullptr
        || optimizationContinuousStep == nullptr
        || optimizationApplyBest == nullptr || optimizationApplyBest->isEnabled()
        || optimizationResetSearchDefaults == nullptr
        || optimizationCandidateCount == nullptr
        || !optimizationCandidateCount->toolTip().contains(
            QStringLiteral("including both endpoints"))
        || !optimizationCandidateCount->toolTip().contains(
            QStringLiteral("every selected frequency"))
        || !adaptiveControlsValid
        || !nelderMeadControlsValid
        || !sweepControlsValid
        || !sweepSelectionValid
        || !compactSearchSectionValid
        || !presetControlsLiveAfterRestore
        || !legacySessionLoaded
        || !wheelProtected
        || !compactSetupValid
        || !baselineOrchestrationValid
        || !mismatchedDirectionalGridReported
        || !frequencyControlsStructured
        || !hasDeleteShortcut
        || !hasBackspaceShortcut
        || !continuousSweepValid
        || !perCriterionFrequencyPlanValid
        || optimizationFrequencyTable->viewMode() != QListView::IconMode
        || !optimizationFrequencyTable->isWrapping()
        || optimizationFrequencyTable->count() != 7
        || !optimizerUsesThreeDecimals
        || !optimizerResultsPreserved
        || !sameModelFrequenciesPreserved
        || !historicalFrequencySelectionLoaded
        || !historicalCandidateResultCached
        || !historicalSetupHidden
        || !historicalObjectiveBreakdownLoaded
        || !historicalBaselineLoaded
        || !historicalBaselineDeltaLoaded
        || !numericCandidateSortingEnabled
        || !informationalCandidateColumnsStayUnsorted
        || !historicalInputInitiallyHidden || !authoredInputShown || !generatedInputShown
        || !activeFrequenciesRestored
        || !candidateApplyPreservesDetails
        || !frequencyCancelRestored
        || !objectiveCancelRestored
        || !perCriterionDirectionalObjectiveValid
        || optimizationObjectiveCriteria->rowCount() != 6
        || optimizationObjectiveCriteria->columnCount() != 5
        || optimizationObjectiveCriteria->horizontalHeaderItem(4)->text()
            != QStringLiteral("Band Evaluation")
        || optimizationResultsTable->columnCount() != 11
        || optimizationVariables->columnCount() != 6
        || optimizationMakeVariable == nullptr
        || !summaryFitsText(optimization.findChild<QLabel*>(
            QStringLiteral("optimizationFrequencySummary")))
        || !parameterizationHelpInvoked
        || optimizationMakeVariable->text() != QStringLiteral("Make Variable…")
        || !optimizationMakeVariable->toolTip().contains(
            QStringLiteral("choose Make Variable…"))
        || optimizationVariables->rowCount() != 3
        || optimizationVariables->item(0, 0)->checkState() != Qt::Checked
        || optimizationVariables->item(1, 0)->checkState() != Qt::Checked
        || optimizationVariables->item(0, 1)->text() != QStringLiteral("LONG_FT")
        || optimizationVariables->item(0, 1)->toolTip().isEmpty()
        || optimizationVariables->item(0, 2)->text() != QStringLiteral("95.000")
        || optimizationVariables->item(0, 3)->text() != QStringLiteral("76.000")
        || optimizationVariables->item(0, 4)->text() != QStringLiteral("114.000")
        || optimizationVariables->item(2, 1)->text() != QStringLiteral("HALF")) {
        return NECWB_SMOKE_FAILURE("optimization workspace");
    }
    const auto passed = !summaryImage.isNull();
    if (!passed) qWarning() << "result splitter" << (optimizationResultsSplitter == nullptr
            ? -1 : optimizationResultsSplitter->count());
    if (!passed) return NECWB_SMOKE_FAILURE("final integrated smoke state");
    return 0;
}

}

auto optimizationSteps() -> std::vector<SmokeStep>
{
    return {
        {"candidate plots", &candidatePlots},
        {"optimization workspace", &optimizationWorkspace},
    };
}
