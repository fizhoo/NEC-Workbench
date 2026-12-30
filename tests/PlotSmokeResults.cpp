// Plot smoke tests, group results (necwb_plot_tests --group results): frequency pickers, Quick
// Sweep, Live, sweep plots, currents, radiation, the results column, the Smith chart and a
// measured .s1p file on it, the solve selector, status messages.
#include "PlotSmokeSupport.h"

#include "analysis/MatchNetwork.h"
#include "model/FeedChainEdit.h"
#include "nec/FeedChainComment.h"
#include "ui/analysis/FeedPartStyle.h"
#include "ui/setup/FeedChainEditor.h"

#include <regex>
#include <sstream>
#include <string_view>

namespace {

// The Feed page's network list: the row of the part with this label (C1, B2), or -1.
auto networkRow(const QListWidget* list, const QString& label) -> int
{
    for (auto row = 0; list != nullptr && row < list->count(); ++row) {
        if (list->item(row)->text().startsWith(label + QLatin1Char(' '))) return row;
    }
    return -1;
}

// Selects the part with this label on the Feed page's list, as a click does.
auto selectPart(QListWidget* list, const QString& label) -> bool
{
    const auto row = networkRow(list, label);
    if (row < 0) return false;
    list->setCurrentRow(row);
    QApplication::processEvents();
    return true;
}

auto checkFrequencyStepping() -> int
{
    necwb::ui::KeyNumberStrip strip;
    strip.setFrequencies({7.15, 7.16, 7.17, 7.18, 7.19}, 7.17);
    strip.show();
    auto* picker = strip.findChild<QComboBox*>(QStringLiteral("resultsFrequency"));
    if (picker == nullptr) return NECWB_SMOKE_FAILURE("results frequency picker");
    const auto at = [picker] { return picker->currentData().toDouble(); };
    const auto wheel = [picker](int delta) {
        const QPointF centre(picker->width() / 2.0, picker->height() / 2.0);
        QWheelEvent event(centre, picker->mapToGlobal(centre), {}, QPoint(0, delta),
            Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
        QApplication::sendEvent(picker, &event);
    };
    QTest::keyClick(picker, Qt::Key_Up);
    const auto upHigher = std::abs(at() - 7.18) < 1.0e-9;
    QTest::keyClick(picker, Qt::Key_Down);
    QTest::keyClick(picker, Qt::Key_Down);
    const auto downLower = std::abs(at() - 7.16) < 1.0e-9;
    QTest::keyClick(picker, Qt::Key_Right);
    const auto rightHigher = std::abs(at() - 7.17) < 1.0e-9;
    wheel(120);
    const auto wheelUpHigher = std::abs(at() - 7.18) < 1.0e-9;
    wheel(-120);
    wheel(-60);
    wheel(-60);
    const auto wheelDownLower = std::abs(at() - 7.16) < 1.0e-9;
    QTest::keyClick(picker, Qt::Key_Left);
    QTest::keyClick(picker, Qt::Key_Left);
    QTest::keyClick(picker, Qt::Key_Left);
    const auto firstStays = std::abs(at() - 7.15) < 1.0e-9;
    picker->setCurrentIndex(picker->count() - 1);
    QTest::keyClick(picker, Qt::Key_Up);
    wheel(120);
    const auto lastStays = std::abs(at() - 7.19) < 1.0e-9
        && picker->itemData(0).toDouble() < picker->itemData(1).toDouble();
    if (!upHigher || !downLower || !rightHigher || !wheelUpHigher || !wheelDownLower
        || !firstStays || !lastStays) {
        qWarning() << "picker" << upHigher << downLower << rightHigher << wheelUpHigher
                   << wheelDownLower << firstStays << lastStays;
        return NECWB_SMOKE_FAILURE("frequency picker stepping");
    }

    necwb::ui::SetupEditor form;
    auto* page = form.frequencyPage();
    auto* sweep = page->findChild<QCheckBox*>(QStringLiteral("frequencySweep"));
    auto* spacing = page->findChild<QComboBox*>(QStringLiteral("frequencySpacing"));
    auto* start = page->findChild<QDoubleSpinBox*>(QStringLiteral("frequencyStart"));
    auto* end = page->findChild<QDoubleSpinBox*>(QStringLiteral("frequencyEnd"));
    auto* step = page->findChild<QDoubleSpinBox*>(QStringLiteral("frequencyStep"));
    if (sweep == nullptr || spacing == nullptr || start == nullptr || end == nullptr
        || step == nullptr)
        return NECWB_SMOKE_FAILURE("frequency form controls");
    const auto near = [](const QDoubleSpinBox* box, double value) {
        return std::abs(box->value() - value) < 1.0e-9;
    };
    sweep->setChecked(true);
    spacing->setCurrentIndex(spacing->findData(0));
    start->setValue(7.0);
    end->setValue(7.3);
    step->setValue(0.01);
    QTest::keyClick(start, Qt::Key_Up);
    const auto startBySweepStep = near(start, 7.01);
    QTest::keyClick(end, Qt::Key_Down);
    const auto endBySweepStep = near(end, 7.29);
    QTest::keyClick(step, Qt::Key_Up);
    const auto stepUpOneTwoFive = near(step, 0.02);
    QTest::keyClick(step, Qt::Key_Up);
    const auto stepUpToFive = near(step, 0.05);
    const auto stepsFrom = [&](double from, Qt::Key key, double expected) {
        step->setValue(from);
        QTest::keyClick(step, key);
        return near(step, expected);
    };
    const auto stepDownBetween = stepsFrom(0.03, Qt::Key_Down, 0.02)
        && stepsFrom(0.03, Qt::Key_Up, 0.05) && stepsFrom(0.07, Qt::Key_Down, 0.05)
        && stepsFrom(0.07, Qt::Key_Up, 0.1);
    const auto stepFromExactValues = stepsFrom(0.01, Qt::Key_Down, 0.005)
        && stepsFrom(0.01, Qt::Key_Up, 0.02) && stepsFrom(0.02, Qt::Key_Down, 0.01)
        && stepsFrom(0.02, Qt::Key_Up, 0.05) && stepsFrom(0.05, Qt::Key_Down, 0.02)
        && stepsFrom(0.05, Qt::Key_Up, 0.1) && stepsFrom(0.1, Qt::Key_Down, 0.05)
        && stepsFrom(0.1, Qt::Key_Up, 0.2) && stepsFrom(0.005, Qt::Key_Down, 0.002)
        && stepsFrom(0.002, Qt::Key_Down, 0.001) && stepsFrom(0.5, Qt::Key_Down, 0.2)
        && stepsFrom(5.0, Qt::Key_Down, 2.0) && stepsFrom(2.0, Qt::Key_Up, 5.0);
    step->setValue(0.001);
    QTest::keyClick(step, Qt::Key_Down);
    const auto stepStopsAtSmallest = near(step, 0.001);
    sweep->setChecked(false);
    start->setValue(14.175);
    QTest::keyClick(start, Qt::Key_Up);
    const auto singleByOnePercent = near(start, 14.275);
    start->setValue(7.1);
    QTest::keyClick(start, Qt::Key_Down);
    const auto singleDownByOnePercent = near(start, 7.05);
    // Typed but not committed: the arrow steps from the typed value.
    auto* startText = start->findChild<QLineEdit*>();
    start->setFocus();
    startText->selectAll();
    QTest::keyClicks(start, QStringLiteral("14.175"));
    const auto typedNotCommitted = near(start, 7.05);
    QTest::keyClick(start, Qt::Key_Up);
    const auto stepsFromTyped = typedNotCommitted && near(start, 14.275);
    sweep->setChecked(true);
    spacing->setCurrentIndex(spacing->findData(1));
    step->setValue(1.1);
    QTest::keyClick(step, Qt::Key_Up);
    const auto multiplierUp = near(step, 1.11);
    step->setValue(1.01);
    QTest::keyClick(step, Qt::Key_Down);
    const auto multiplierStaysAboveOne = near(step, 1.01);
    start->setValue(144.0);
    QTest::keyClick(start, Qt::Key_Up);
    const auto multiplicativeStartByOnePercent = near(start, 145.0);
    if (!startBySweepStep || !endBySweepStep || !stepUpOneTwoFive || !stepUpToFive
        || !stepDownBetween || !stepFromExactValues || !stepsFromTyped
        || !stepStopsAtSmallest || !singleByOnePercent
        || !singleDownByOnePercent || !multiplierUp || !multiplierStaysAboveOne
        || !multiplicativeStartByOnePercent) {
        qWarning() << "form" << startBySweepStep << endBySweepStep << stepUpOneTwoFive
                   << stepUpToFive << stepDownBetween << stepFromExactValues
                   << typedNotCommitted << stepsFromTyped << stepStopsAtSmallest
                   << singleByOnePercent << singleDownByOnePercent << multiplierUp
                   << multiplierStaysAboveOne << multiplicativeStartByOnePercent;
        return NECWB_SMOKE_FAILURE("frequency form stepping");
    }
    return 0;
}

// Quick Sweep strips the deck's FR/XQ requests, so it refuses a deck that changes the model
// between solves and says why; a shipped example, which solves one configuration, may sweep.
auto checkQuickSweepNeedsOneConfiguration() -> int
{
    QTemporaryDir folder;
    const auto solver = folder.filePath(QStringLiteral("nec2c") + ExecutableSuffix);
    QFile script(solver);
    if (!folder.isValid() || !script.open(QIODevice::WriteOnly))
        return NECWB_SMOKE_FAILURE("quick sweep solver stand-in");
    script.write("#!/bin/sh\n");
    script.close();
    script.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    QSettings settings;
    const auto engineKey = QStringLiteral("analysis/backendId");
    const auto pathKey = QStringLiteral("analysis/executables/nec2");
    const auto savedEngine = settings.value(engineKey);
    const auto savedPath = settings.value(pathKey);
    settings.setValue(engineKey, QStringLiteral("nec2"));
    settings.setValue(pathKey, solver);
    settings.sync();
    const auto restore = qScopeGuard([&] {
        for (const auto& [key, value] : {std::pair{engineKey, savedEngine}, {pathKey, savedPath}}) {
            if (value.isValid()) settings.setValue(key, value);
            else settings.remove(key);
        }
    });

    necwb::ui::MainWindow window;
    QPlainTextEdit* deck = nullptr;
    for (auto* widget : QApplication::topLevelWidgets())
        if (deck == nullptr) deck = widget->findChild<QPlainTextEdit*>(QStringLiteral("necSourceEditor"));
    auto* sweep = window.findChild<QAction*>(QStringLiteral("quickFrequencySweepAction"));
    QAction* check = nullptr;
    QAction* averageGain = nullptr;
    for (auto* action : window.findChildren<QAction*>()) {
        if (action->text() == QStringLiteral("&Check Model")) check = action;
        if (action->text() == QStringLiteral("Run &Average Gain Test…")) averageGain = action;
    }
    if (deck == nullptr || sweep == nullptr || check == nullptr || averageGain == nullptr)
        return NECWB_SMOKE_FAILURE("quick sweep controls");
    const auto load = [&](const QString& text) {
        deck->setPlainText(text);
        check->trigger();
        QApplication::processEvents();
    };
    const auto reason = QStringLiteral("Quick Sweep needs a deck that solves one configuration; "
                                       "this deck changes the model after its first solve.");
    load(QStringLiteral("GW 1 11 0 0 0 0 0 5 .001\nGE 0\nEX 0 1 6 0 1 0\nFR 0 1 0 0 14 0\nXQ\n"
                        "LD 4 1 6 6 50 0\nFR 0 1 0 0 14 0\nXQ\nEN\n"));
    const auto refused = !sweep->isEnabled() && sweep->toolTip() == reason
        && sweep->statusTip() == reason;
    // Issue #27: the FR between the two loads makes the solver drop the first; moving the FR
    // would solve both, so Quick Sweep and the AGT refuse and say why.
    load(QStringLiteral("GW 1 11 0 0 0 0 0 5 .001\nGE 0\nEX 0 1 6 0 1 0\nLD 4 1 3 3 50 0\n"
                        "FR 0 1 0 0 14 0\nLD 4 1 9 9 25 0\nXQ\nEN\n"));
    const auto problem = QStringLiteral(
        "this deck's FR card separates two LD groups, and the solver uses only the second.");
    const auto splitGroupRefused = !sweep->isEnabled()
        && sweep->toolTip() == QStringLiteral("Quick Sweep cannot replace the deck's FR card: ")
            + problem
        && !averageGain->isEnabled()
        && averageGain->toolTip().contains(
            QStringLiteral("The Average Gain Test cannot replace the deck's FR card: ") + problem);
    if (!splitGroupRefused) {
        qWarning() << "split load group" << sweep->toolTip() << averageGain->toolTip();
        return NECWB_SMOKE_FAILURE("quick sweep and the AGT refuse an FR between two load groups");
    }
    QFile example(QStringLiteral(NECWB_SOURCE_DIR "/examples/20m-whip-with-l-network.nec"));
    if (!example.open(QIODevice::ReadOnly | QIODevice::Text))
        return NECWB_SMOKE_FAILURE("quick sweep example");
    load(QString::fromUtf8(example.readAll()));
    const auto allowed = sweep->isEnabled() && !sweep->toolTip().contains(reason)
        && !sweep->statusTip().contains(reason);
    if (!refused || !allowed) {
        qWarning() << "quick sweep" << refused << allowed << sweep->isEnabled() << sweep->toolTip();
        return NECWB_SMOKE_FAILURE("quick sweep needs a deck that solves one configuration");
    }
    return 0;
}

// A one-frequency solve leaves each plot a single point, which gets a visible marker in the
// thumbnail and the full plot alike, over the frequency cursor through it.
auto checkLonePointMarker() -> int
{
    necwb::analysis::AnalysisResult result;
    result.feedpoints = {{14.1, 1, 6, {1.0, 0.0}, {0.01, 0.0}, {50.0, 5.0}, 0.005}};
    for (const auto compact : {true, false}) {
        necwb::ui::SweepPlotsView view;
        view.resize(600, 400);
        view.setCompact(compact);
        view.setResults(necwb::ui::ResultData::make(result), QStringLiteral("one-point"));
        view.setSelectedFrequency(14.1);
        view.show();
        QApplication::processEvents();
        QImage image(view.size(), QImage::Format_ARGB32_Premultiplied);
        QPainter painter(&image);
        view.render(&painter);
        painter.end();
        auto* swr = view.findChild<QWidget*>(QStringLiteral("swrSweepPlot"));
        auto* impedance = view.findChild<QWidget*>(QStringLiteral("impedanceSweepPlot"));
        // The SWR plot has one series; the impedance plot draws R and X.
        if (swr == nullptr || swr->property("loneMarkerCount").toInt() != 1
            || (impedance != nullptr && impedance->isVisible()
                && impedance->property("loneMarkerCount").toInt() != 2)) {
            qWarning() << "lone point" << compact << (swr ? swr->property("loneMarkerCount") : QVariant{})
                       << (impedance ? impedance->property("loneMarkerCount") : QVariant{});
            return NECWB_SMOKE_FAILURE("a single-point plot draws a marker");
        }
    }
    // Multi-point series keep their lines and draw no lone markers.
    result.feedpoints.push_back({14.2, 1, 6, {1.0, 0.0}, {0.01, 0.0}, {55.0, 9.0}, 0.005});
    necwb::ui::SweepPlotsView view;
    view.resize(600, 400);
    view.setResults(necwb::ui::ResultData::make(result), QStringLiteral("two-point"));
    view.show();
    QApplication::processEvents();
    QImage image(view.size(), QImage::Format_ARGB32_Premultiplied);
    QPainter painter(&image);
    view.render(&painter);
    painter.end();
    auto* swr = view.findChild<QWidget*>(QStringLiteral("swrSweepPlot"));
    if (swr == nullptr || swr->property("loneMarkerCount").toInt() != 0)
        return NECWB_SMOKE_FAILURE("a multi-point plot draws no lone markers");
    return 0;
}

auto displayFormatting(QApplication& /*application*/) -> int
{
    if (necwb::ui::formatDecimal(1.2) != QStringLiteral("1.200")
        || necwb::ui::formatDecimal(0.0004) != QStringLiteral("4.000e-04")
        || necwb::ui::formatAxisTick(13.8, 0.1) != QStringLiteral("13.8")
        || necwb::ui::formatAxisTick(14.3, 0.1) != QStringLiteral("14.3")
        || necwb::ui::formatAxisTick(4.6, 0.14) != QStringLiteral("4.6")
        || necwb::ui::formatAxisTick(5.3, 0.14) != QStringLiteral("5.3")) {
        return NECWB_SMOKE_FAILURE("display formatting");
    }
    return 0;
}

auto sweepPlots(QApplication& application) -> int
{
    auto result = sampleResult();
    QSettings plotSettings;
    const auto previousSwrScale = plotSettings.value(QStringLiteral("results/swrScaleModeV2"));
    plotSettings.setValue(QStringLiteral("results/swrScaleModeV2"), 0);
    plotSettings.sync();
    necwb::ui::SweepPlotsView view;
    view.resize(900, 700);
    view.setResults(necwb::ui::ResultData::make(result), QStringLiteral("test-run"));
    auto referenceResult = result;
    for (auto& feedpoint : referenceResult.feedpoints)
        feedpoint.impedance += std::complex<double>{3.0, -2.0};
    view.setReferenceResults(necwb::ui::ResultData::make(referenceResult),
        QStringLiteral("20261019-123456-789-very-long-reference-run-identity"));
    view.setSelectedFrequency(14.2);
    view.show();
    application.processEvents();

    QImage image(view.size(), QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    view.render(&painter);
    painter.end();
    auto* impedanceSweepPlot = view.findChild<QWidget*>(QStringLiteral("impedanceSweepPlot"));
    auto* swrSweepPlot = view.findChild<QWidget*>(QStringLiteral("swrSweepPlot"));
    auto* swrScaleControl = view.findChild<QComboBox*>(QStringLiteral("swrScaleControl"));
    auto* sweepShowReference = view.findChild<QCheckBox*>(
        QStringLiteral("sweepShowReference"));
    const auto sweepReferenceDefaultsHidden = sweepShowReference != nullptr
        && !sweepShowReference->isChecked();
    if (sweepShowReference != nullptr) sweepShowReference->setChecked(true);
    application.processEvents();
    const auto frequencyTickLabels = impedanceSweepPlot == nullptr
        ? QStringList{} : impedanceSweepPlot->property("xAxisTickLabels").toStringList();
    const auto frequencyTicksDistinct = frequencyTickLabels.size() > 1
        && std::adjacent_find(frequencyTickLabels.begin(), frequencyTickLabels.end())
            == frequencyTickLabels.end();
    const auto engineeringAxes = impedanceSweepPlot != nullptr && swrSweepPlot != nullptr
        && impedanceSweepPlot->property("dualAxes").toBool()
        && impedanceSweepPlot->property("leftAxisScale").toInt() == 1
        && impedanceSweepPlot->property("rightAxisScale").toInt() == 0
        && impedanceSweepPlot->property("leftAxisMinimum").toDouble() > 0.0
        && impedanceSweepPlot->property("rightAxisMinimum").toDouble() <= 0.0
        && impedanceSweepPlot->property("rightAxisMaximum").toDouble() >= 0.0
        && impedanceSweepPlot->property("leftAxisTickCount").toInt() >= 2
        && impedanceSweepPlot->property("rightAxisTickCount").toInt() >= 2
        && impedanceSweepPlot->property("referenceSeriesCount").toInt() == 2
        && impedanceSweepPlot->property("referenceSeriesAreGhosted").toBool()
        && impedanceSweepPlot->property("plotLeftMargin").toDouble() >= 90.0
        && impedanceSweepPlot->property("plotRightMargin").toDouble() >= 90.0
        && !swrSweepPlot->property("dualAxes").toBool()
        && swrSweepPlot->property("leftAxisScale").toInt() == 1
        && swrSweepPlot->property("leftAxisMinimum").toDouble() == 1.0
        && swrSweepPlot->property("referenceSeriesCount").toInt() == 1
        && swrSweepPlot->property("referenceSeriesAreGhosted").toBool()
        && frequencyTicksDistinct
        && swrSweepPlot->property("leftAxisTickCount").toInt() >= 3
        && impedanceSweepPlot->property("legendFits").toBool()
        && swrSweepPlot->property("legendFits").toBool()
        && std::ranges::none_of(
            impedanceSweepPlot->property("legendLabels").toStringList(),
            [](const QString& label) { return label.contains(QStringLiteral("20261019")); })
        && std::ranges::none_of(
            swrSweepPlot->property("legendLabels").toStringList(),
            [](const QString& label) { return label.contains(QStringLiteral("20261019")); });
    if (sweepShowReference != nullptr) sweepShowReference->setChecked(false);
    application.processEvents();
    const auto sweepReferenceCanHide = impedanceSweepPlot != nullptr
        && impedanceSweepPlot->property("referenceSeriesCount").toInt() == 0
        && swrSweepPlot != nullptr
        && swrSweepPlot->property("referenceSeriesCount").toInt() == 0;
    if (sweepShowReference != nullptr) sweepShowReference->setChecked(true);
    referenceResult.referenceImpedanceOhms = 75.0;
    view.setReferenceResults(necwb::ui::ResultData::make(referenceResult), QStringLiteral("different-z0"));
    application.processEvents();
    // The overlay's SWR is recomputed at the current Z0 rather than hidden.
    if (impedanceSweepPlot->property("referenceSeriesCount").toInt() != 2
        || swrSweepPlot->property("referenceSeriesCount").toInt() != 1
        || !swrSweepPlot->property("title").toString().contains(QStringLiteral("Z0 50 Ω"))) {
        return NECWB_SMOKE_FAILURE("reference plots with differing Z0");
    }
    view.setReferenceImpedance(200.0);
    application.processEvents();
    if (!swrSweepPlot->property("title").toString().contains(QStringLiteral("Z0 200 Ω")))
        return NECWB_SMOKE_FAILURE("SWR plot follows a Z0 change");
    view.setReferenceImpedance(50.0);
    if (sweepShowReference == nullptr || !sweepReferenceDefaultsHidden || !sweepReferenceCanHide
        || swrScaleControl == nullptr || swrScaleControl->count() != 4
        || swrScaleControl->currentText() != QStringLiteral("Logarithmic")) {
        return NECWB_SMOKE_FAILURE("SWR scale control initialization");
    }
    swrScaleControl->setCurrentIndex(2);
    QPainter alternateScalePainter(&image);
    view.render(&alternateScalePainter);
    alternateScalePainter.end();
    const auto alternateScalesWork = swrSweepPlot->property("scaleMode").toInt() == 2
        && swrSweepPlot->property("leftAxisScale").toInt() == 0
        && swrSweepPlot->property("leftAxisMinimum").toDouble() == 1.0
        && swrSweepPlot->property("leftAxisMaximum").toDouble() == 3.0;
    if (previousSwrScale.isValid()) {
        plotSettings.setValue(QStringLiteral("results/swrScaleModeV2"), previousSwrScale);
    } else {
        plotSettings.remove(QStringLiteral("results/swrScaleModeV2"));
    }
    plotSettings.sync();
    if (!alternateScalesWork) return NECWB_SMOKE_FAILURE("alternate SWR scales");
    swrScaleControl->setCurrentIndex(0);
    view.resize(900, 520);
    application.processEvents();
    QPainter stackedPainter(&image);
    view.render(&stackedPainter);
    stackedPainter.end();
    const auto stackedPlotsShareSpace
        = std::abs(impedanceSweepPlot->height() - swrSweepPlot->height()) <= 2
        && swrSweepPlot->height() >= 200
        && impedanceSweepPlot->property("plotLeftMargin").toDouble()
            == swrSweepPlot->property("plotLeftMargin").toDouble()
        && impedanceSweepPlot->property("plotRightMargin").toDouble()
            == swrSweepPlot->property("plotRightMargin").toDouble()
        && swrSweepPlot->property("leftAxisVisibleTickLabels").toInt() >= 2
        && swrSweepPlot->property("leftAxisVisibleTickLabels").toInt()
            <= swrSweepPlot->property("leftAxisTickCount").toInt();
    if (!stackedPlotsShareSpace) return NECWB_SMOKE_FAILURE("stacked sweep plot layout");
    const auto passed = !image.isNull()
        && engineeringAxes;
    if (!passed) return NECWB_SMOKE_FAILURE("final integrated smoke state");
    return 0;
}

auto currentsAntennaView(QApplication& application) -> int
{
    NECWB_SMOKE_STEP();
    {
        // Two parallel elements entered in opposite directions with the same physical current:
        // the Antenna tab and the relative-phase column must show them in phase.
        necwb::model::AntennaModel parallelPair;
        parallelPair.addWire({1, {0.0, -1.0, 0.0}, {0.0, 1.0, 0.0}, 2, 0.001, 1});
        parallelPair.addWire({2, {0.5, 1.0, 0.0}, {0.5, -1.0, 0.0}, 2, 0.001, 2});
        necwb::analysis::AnalysisResult pairResult;
        const auto pairCurrent = [](int tag, int segment, double magnitude, double phase) {
            return necwb::analysis::SegmentCurrentResult{.frequencyMHz = 14.0, .segment = segment,
                .wireTag = tag, .current = std::polar(magnitude, phase * std::numbers::pi / 180.0),
                .magnitude = magnitude, .phaseDegrees = phase};
        };
        pairResult.currents = {pairCurrent(1, 1, 1.0, 30.0), pairCurrent(1, 2, 1.0, 30.0),
            pairCurrent(2, 1, 0.5, -150.0), pairCurrent(2, 2, 0.5, -150.0)};
        necwb::analysis::FeedpointResult pairFeed;
        pairFeed.frequencyMHz = 14.0;
        pairFeed.wireTag = 1;
        pairFeed.segment = 1;
        pairFeed.current = std::polar(1.0, 30.0 * std::numbers::pi / 180.0);
        pairResult.feedpoints = {pairFeed};
        necwb::ui::CurrentDistributionView pairView;
        pairView.resize(800, 600);
        pairView.setModel(parallelPair);
        pairView.setResults(necwb::ui::ResultData::make(pairResult), QStringLiteral("pair-run"));
        pairView.setSelectedFrequency(14.0);
        pairView.show();
        application.processEvents();
        auto* views = pairView.findChild<QTabWidget*>(QStringLiteral("currentsViews"));
        auto* canvas = pairView.findChild<QWidget*>(QStringLiteral("currentsAntennaCanvas"));
        auto* mode = pairView.findChild<QComboBox*>(QStringLiteral("currentsDisplayMode"));
        auto* cycle = pairView.findChild<QSlider*>(QStringLiteral("currentsCycle"));
        auto* play = pairView.findChild<QPushButton*>(QStringLiteral("currentsPlay"));
        auto* table = pairView.findChild<QTableWidget*>();
        auto antennaValid = views != nullptr && views->tabText(0) == QStringLiteral("Antenna")
            && canvas != nullptr && canvas->property("segmentCount").toInt() == 4
            && mode != nullptr && cycle != nullptr && play != nullptr && play->isHidden()
            && table != nullptr && table->rowCount() == 4
            && table->horizontalHeaderItem(5)->text() == QStringLiteral("Phase vs. feed (°)");
        for (auto row = 0; antennaValid && row < table->rowCount(); ++row)
            antennaValid = std::abs(table->item(row, 5)->text().toDouble()) < 1.0e-6;
        if (antennaValid) {
            mode->setCurrentIndex(2);
            application.processEvents();
            antennaValid = !play->isHidden() && cycle->value() == 0;
            play->click();
            QElapsedTimer animationTime;
            animationTime.start();
            while (cycle->value() == 0 && animationTime.elapsed() < 2000)
                application.processEvents(QEventLoop::AllEvents, 50);
            antennaValid = antennaValid && cycle->value() > 0 && play->text() == QStringLiteral("Pause");
            play->click();
            const QPointF middle(canvas->width() / 2.0, canvas->height() / 2.0);
            QWheelEvent zoomIn(middle, canvas->mapToGlobal(middle), {}, {0, 240}, Qt::NoButton,
                Qt::NoModifier, Qt::NoScrollPhase, false);
            QApplication::sendEvent(canvas, &zoomIn);
            antennaValid = antennaValid && canvas->property("zoom").toDouble() > 1.0;
            QMouseEvent fit(QEvent::MouseButtonDblClick, middle, canvas->mapToGlobal(middle),
                Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
            QApplication::sendEvent(canvas, &fit);
            antennaValid = antennaValid && canvas->property("zoom").toDouble() == 1.0;
            // Sweep the cursor across the view until it lands on a wire.
            auto hoverText = QString{};
            for (auto x = 0; x < canvas->width() && hoverText.isEmpty(); x += 2) {
                const QPointF point(x, canvas->height() / 2.0);
                QMouseEvent move(QEvent::MouseMove, point, canvas->mapToGlobal(point),
                    Qt::NoButton, Qt::NoButton, Qt::NoModifier);
                QApplication::sendEvent(canvas, &move);
                canvas->repaint();
                hoverText = canvas->property("hoverReadout").toString();
            }
            antennaValid = antennaValid && hoverText.contains(QStringLiteral("vs. feed"))
                && hoverText.contains(QStringLiteral("Phase 0.0°"));
        }
        if (!antennaValid) return NECWB_SMOKE_FAILURE("currents antenna view");
    }
    return 0;
}

auto patternCentredOnAntenna(QApplication& application) -> int
{
    // The 3D pattern is centred on the antenna and sized by it: a three-element beam moved
    // up and sideways draws exactly as it does at the origin, in free space and over ground
    // and in both scales, and the antenna shows in it.
    NECWB_SMOKE_STEP();
    {
        const auto beam = [](necwb::model::Point3D offset) {
            necwb::model::AntennaModel model;
            const std::array<std::pair<double, double>, 3> elements{{{-1.5, 5.4}, {0.0, 5.1}, {1.2, 4.8}}};
            for (auto index = 0; index < 3; ++index) {
                const auto [x, half] = elements[static_cast<std::size_t>(index)];
                model.addWire({index + 1, {x + offset.x, -half + offset.y, offset.z},
                    {x + offset.x, half + offset.y, offset.z}, 11, 0.001, static_cast<std::size_t>(index + 1)});
            }
            return model;
        };
        const necwb::model::Point3D shift{3.0, -2.0, 10.0};
        const auto atOrigin = beam({});
        const auto moved = beam(shift);
        const auto placed = necwb::ui::patternPlacement(atOrigin);
        const auto placedMoved = necwb::ui::patternPlacement(moved);
        const auto close = [](const necwb::model::Point3D& a, const necwb::model::Point3D& b) {
            return std::abs(a.x - b.x) < 1e-9 && std::abs(a.y - b.y) < 1e-9 && std::abs(a.z - b.z) < 1e-9;
        };
        // Centred on the bounding box, the same size wherever it is, and only shifted and
        // uniformly scaled; with no antenna, at the origin.
        const auto placementFollows = close(placed.centre, {-0.15, 0.0, 0.0})
            && std::abs(placed.halfSize - 5.4) < 1e-9
            && close(placedMoved.centre, {-0.15 + shift.x, shift.y, shift.z})
            && std::abs(placedMoved.halfSize - placed.halfSize) < 1e-9
            && close(placedMoved.toDisplay({1.2 + shift.x, 4.8 + shift.y, shift.z}, 0.32),
                placed.toDisplay({1.2, 4.8, 0.0}, 0.32))
            && close(placed.toDisplay({-0.15, 5.4, 0.0}, 0.32), {0.0, 0.32, 0.0})
            && close(placedMoved.toDisplay({-0.15 + shift.x, shift.y, 0.0}, 0.32),
                {0.0, 0.0, -shift.z * 0.32 / 5.4});
        const auto empty = necwb::ui::patternPlacement(necwb::model::AntennaModel{});
        const auto patternOnly = close(empty.centre, {}) && empty.halfSize == 1.0;

        // A forward lobe, over the whole sphere or only above the horizon.
        const auto pattern = [](bool overGround) {
            necwb::analysis::AnalysisResult result;
            for (auto theta = 0; theta <= (overGround ? 90 : 180); theta += 10)
                for (auto phi = 0; phi < 360; phi += 10) {
                    const auto t = theta * std::numbers::pi / 180.0, f = phi * std::numbers::pi / 180.0;
                    const auto gain = 7.0 + 10.0 * std::log10(std::max(1e-3,
                        (1.0 + std::sin(t) * std::cos(f)) / 2.0 * (overGround ? std::sin(2.0 * t) + 0.05 : 1.0)));
                    result.radiation.push_back({14.2, double(theta), double(phi), gain - 3.0, gain - 3.0, gain});
                }
            return necwb::ui::ResultData::make(result);
        };
        const auto render = [&](const necwb::model::AntennaModel& model, bool overGround,
                                necwb::analysis::RadiationScale scale) {
            necwb::ui::Radiation3DView view;
            view.resize(800, 600);
            view.setModel(model);
            view.setResults(pattern(overGround), QStringLiteral("beam"));
            view.setDisplaySettings({.frequencyMHz = 14.2, .scale = scale});
            view.show();
            application.processEvents();
            auto* surface = view.findChild<QWidget*>(QStringLiteral("radiation3DSurface"));
            return surface != nullptr ? surface->grab().toImage() : QImage{};
        };
        // Pixels that differ by more than a rounding step.
        const auto differing = [](const QImage& a, const QImage& b) {
            if (a.size() != b.size() || a.isNull()) return std::numeric_limits<int>::max();
            auto count = 0;
            for (auto y = 0; y < a.height(); ++y)
                for (auto x = 0; x < a.width(); ++x) {
                    const auto p = a.pixelColor(x, y), q = b.pixelColor(x, y);
                    if (std::abs(p.red() - q.red()) + std::abs(p.green() - q.green())
                            + std::abs(p.blue() - q.blue()) > 24) ++count;
                }
            return count;
        };
        QStringList seen;
        auto followsAntenna = true;
        for (const auto overGround : {false, true})
            for (const auto scale : {necwb::analysis::RadiationScale::Normalized,
                     necwb::analysis::RadiationScale::Absolute}) {
                const auto here = render(atOrigin, overGround, scale);
                const auto there = render(moved, overGround, scale);
                const auto bare = render({}, overGround, scale);
                const auto same = differing(here, there);
                const auto antennaShows = differing(here, bare);
                seen << QStringLiteral("%1/%2: moved %3 px, antenna %4 px").arg(overGround ? "ground" : "free")
                            .arg(static_cast<int>(scale)).arg(same).arg(antennaShows);
                followsAntenna = followsAntenna && same <= 20 && antennaShows > 200;
            }
        if (!placementFollows || !patternOnly || !followsAntenna) {
            qWarning() << "pattern on antenna" << placementFollows << patternOnly << seen;
            return NECWB_SMOKE_FAILURE("3D pattern centred on and sized by the antenna");
        }
    }
    return 0;
}

// One overlay rule for the status and the plots: a reference pattern at the same frequency
// over the same directions overlays, whatever its RP index; one over other directions does not.
auto overlayPatternMatching(QApplication& application) -> int
{
    using necwb::analysis::HistoricalOverlayStatus;
    necwb::analysis::AnalysisResult current;
    current.feedpoints = {{14.2, 1, 6, {1.0, 0.0}, {0.01, 0.0}, {50.0, 0.0}, 0.005}};
    for (auto phi = 0; phi < 360; phi += 30) {
        for (auto theta = 0; theta <= 180; theta += 15) {
            const auto gain = 2.0 - std::abs(theta - 90) / 30.0;
            current.radiation.push_back({14.2, static_cast<double>(theta),
                static_cast<double>(phi), gain, -999.99, gain});
        }
    }
    const auto azimuthCut = [](int patternIndex) {
        std::vector<necwb::analysis::RadiationSample> samples;
        for (auto phi = 0; phi < 360; phi += 10) {
            auto sample = necwb::analysis::RadiationSample{
                14.2, 62.0, static_cast<double>(phi), -3.0, -999.99, -3.0};
            sample.patternIndex = patternIndex;
            samples.push_back(sample);
        }
        return samples;
    };
    // The same grid as RP 2, after an azimuth cut as RP 1; and only the azimuth cut.
    auto renumbered = current;
    for (auto& sample : renumbered.radiation) {
        sample.patternIndex = 1;
        sample.totalGainDb -= 1.0;
    }
    std::ranges::copy(azimuthCut(0), std::back_inserter(renumbered.radiation));
    auto otherGrid = current;
    otherGrid.radiation = azimuthCut(0);

    const auto overlays = [&](const necwb::analysis::AnalysisResult& reference) {
        necwb::ui::RadiationPatternView radiation2D;
        necwb::ui::Radiation3DView radiation3D;
        for (auto* view : std::vector<QWidget*>{&radiation2D, &radiation3D}) view->resize(700, 600);
        radiation2D.setResults(necwb::ui::ResultData::make(current), QStringLiteral("current"));
        radiation3D.setResults(necwb::ui::ResultData::make(current), QStringLiteral("current"));
        radiation2D.setReferenceResults(necwb::ui::ResultData::make(reference),
            QStringLiteral("reference"));
        radiation3D.setReferenceResults(necwb::ui::ResultData::make(reference),
            QStringLiteral("reference"));
        radiation2D.setReferenceVisible(true);
        radiation3D.setReferenceVisible(true);
        radiation2D.show();
        radiation3D.show();
        application.processEvents();
        auto* polar = radiation2D.findChild<QWidget*>(QStringLiteral("radiationPolarPlot"));
        auto* surface = radiation3D.findChild<QWidget*>(QStringLiteral("radiation3DSurface"));
        return std::pair{polar != nullptr && polar->property("referenceVisible").toBool(),
            surface != nullptr && surface->property("referenceVisible").toBool()};
    };
    const auto renumberedStatus = necwb::analysis::evaluateHistoricalOverlayCompatibility(
        current, renumbered).radiation;
    const auto otherGridStatus = necwb::analysis::evaluateHistoricalOverlayCompatibility(
        current, otherGrid).radiation;
    const auto [renumbered2D, renumbered3D] = overlays(renumbered);
    const auto [otherGrid2D, otherGrid3D] = overlays(otherGrid);
    if (renumberedStatus != HistoricalOverlayStatus::Compatible || !renumbered2D || !renumbered3D
        || otherGridStatus != HistoricalOverlayStatus::NoMatchingData || otherGrid2D
        || otherGrid3D) {
        qWarning() << "overlay rule" << static_cast<int>(renumberedStatus) << renumbered2D
                   << renumbered3D << static_cast<int>(otherGridStatus) << otherGrid2D
                   << otherGrid3D;
        return NECWB_SMOKE_FAILURE("the overlay status and the 2D and 3D plots share one rule");
    }
    return 0;
}

auto currentsAndRadiation(QApplication& application) -> int
{
    auto result = sampleResult();
    necwb::ui::CurrentDistributionView currents;
    necwb::ui::RadiationPatternView radiation2D;
    necwb::ui::Radiation3DView radiation3D;
    necwb::ui::RadiationPerformanceView radiationPerformance;
    for (auto* resultView : std::vector<QWidget*>{
             &currents, &radiation2D, &radiation3D, &radiationPerformance}) {
        resultView->resize(800, 600);
    }
    necwb::model::AntennaModel currentAntenna;
    currentAntenna.addWire({1, {0.0, 0.0, 0.0}, {5.0, 0.0, 0.0}, 2, 0.001, 1});
    currentAntenna.addWire({2, {0.0, 0.0, 0.0}, {-3.0, 0.0, 0.0}, 2, 0.001, 2});
    const std::vector<necwb::analysis::SegmentCurrentResult> unorderedCurrents{
        {.segment = 1, .wireTag = 1, .magnitude = 5.0},
        {.segment = 2, .wireTag = 1, .magnitude = 1.0},
        {.segment = 1, .wireTag = 2, .magnitude = 4.0},
        {.segment = 2, .wireTag = 2, .magnitude = 2.0}};
    const auto currentPaths = necwb::ui::connectedCurrentPaths(unorderedCurrents, currentAntenna);
    if (currentPaths.size() != 1
        || currentPaths.front().front().wireTag != 2
        || currentPaths.front().front().segment != 2
        || currentPaths.front()[1].segment != 1
        || currentPaths.front()[2].wireTag != 1
        || currentPaths.front()[2].segment != 1
        || currentPaths.front().back().segment != 2) {
        return NECWB_SMOKE_FAILURE("current distribution paths");
    }
    // Two joined wires that share tag 0 stay two wires, chained into one path.
    necwb::model::AntennaModel sharedTagAntenna;
    sharedTagAntenna.addWire({0, {0.0, 0.0, 0.0}, {2.0, 0.0, 0.0}, 2, 0.001, 1});
    sharedTagAntenna.addWire({0, {2.0, 0.0, 0.0}, {4.0, 0.0, 0.0}, 2, 0.001, 2});
    const std::vector<necwb::analysis::SegmentCurrentResult> sharedTagCurrents{
        {.segment = 3, .wireTag = 0, .magnitude = 3.0, .necSegment = 3},
        {.segment = 1, .wireTag = 0, .magnitude = 1.0, .necSegment = 1},
        {.segment = 4, .wireTag = 0, .magnitude = 4.0, .necSegment = 4},
        {.segment = 2, .wireTag = 0, .magnitude = 2.0, .necSegment = 2}};
    const auto sharedTagPaths = necwb::ui::connectedCurrentPaths(sharedTagCurrents, sharedTagAntenna);
    auto sharedTagOrder = std::vector<int>{};
    for (const auto& path : sharedTagPaths)
        for (const auto& sample : path) sharedTagOrder.push_back(sample.necSegment);
    if (sharedTagPaths.size() != 1 || (sharedTagOrder != std::vector{1, 2, 3, 4}
            && sharedTagOrder != std::vector{4, 3, 2, 1}))
        return NECWB_SMOKE_FAILURE("current paths for wires that share a tag");
    currents.setModel(currentAntenna);
    currents.setResults(necwb::ui::ResultData::make(result), QStringLiteral("test-run"));
    currents.setSelectedFrequency(14.1);
    radiation2D.setResults(necwb::ui::ResultData::make(result), QStringLiteral("test-run"));
    auto radiationReference = result;
    for (auto& sample : radiationReference.radiation) sample.totalGainDb -= 1.0;
    radiation2D.setReferenceResults(necwb::ui::ResultData::make(radiationReference), QStringLiteral("Original dipole"));
    radiation3D.setReferenceResults(necwb::ui::ResultData::make(radiationReference), QStringLiteral("Original dipole"));
    radiationPerformance.setReferenceResults(
        necwb::ui::ResultData::make(radiationReference), QStringLiteral("Original dipole"));
    radiation2D.resize(800, 800);
    radiation2D.show();
    application.processEvents();
    auto* radiationPolarPlot = radiation2D.findChild<QWidget*>(
        QStringLiteral("radiationPolarPlot"));
    auto* radiationHoverReadout = radiation2D.findChild<QLabel*>(
        QStringLiteral("radiation2DHoverReadout"));
    if (radiationPolarPlot != nullptr) {
        const QPoint hoverPoint(radiationPolarPlot->width() / 2,
            radiationPolarPlot->height() / 4);
        QMouseEvent hoverEvent(QEvent::MouseMove, QPointF(hoverPoint),
            QPointF(radiationPolarPlot->mapToGlobal(hoverPoint)), Qt::NoButton,
            Qt::NoButton, Qt::NoModifier);
        QApplication::sendEvent(radiationPolarPlot, &hoverEvent);
        application.processEvents();
    }
    std::vector<QPointF> fullCircle;
    for (auto angle = 0; angle < 360; angle += 10) fullCircle.emplace_back(angle, 1.0);
    std::vector<QPointF> partialCircle;
    for (auto angle = 0; angle <= 90; angle += 10) partialCircle.emplace_back(angle, 1.0);
    if (radiationPolarPlot == nullptr
        || radiationHoverReadout == nullptr
        || !radiationHoverReadout->text().contains(QStringLiteral("Nearest NEC sample"))
        || !radiationHoverReadout->text().contains(QStringLiteral("dBi"))
        || !radiationHoverReadout->text().contains(QStringLiteral("Relative"))
        || radiationPolarPlot->property("hoverReadout").toString().isEmpty()
        || !radiationPolarPlot->property("closedPattern").toBool()
        || radiationPolarPlot->property("labelColorRole").toInt()
            != static_cast<int>(QPalette::Text)
        || !radiationPolarPlot->property("ringLabelBackground").toBool()
        || radiationPolarPlot->property("hoverSampleMode").toString()
            != QStringLiteral("nearest-nec-sample")
        || radiationPolarPlot->property("referenceVisible").toBool()
        || !necwb::ui::radiationAnglesCoverCircle(fullCircle)
        || necwb::ui::radiationAnglesCoverCircle(partialCircle)) {
        return NECWB_SMOKE_FAILURE("radiation cut analysis");
    }
    auto incompatibleRadiationReference = radiationReference;
    std::erase_if(incompatibleRadiationReference.radiation, [](const auto& sample) {
        return necwb::nearlyEqual(sample.frequencyMHz, 14.1)
            && sample.patternIndex == 0 && necwb::nearlyEqual(sample.phiDegrees, 0.0)
            && necwb::nearlyEqual(sample.thetaDegrees, 15.0);
    });
    radiation2D.setReferenceVisible(true);
    radiation2D.setReferenceResults(
        necwb::ui::ResultData::make(incompatibleRadiationReference), QStringLiteral("Different grid"));
    application.processEvents();
    auto* initialRadiationSummary = radiation2D.findChild<QLabel*>(
        QStringLiteral("radiation2DSummary"));
    if (radiationPolarPlot->property("referenceVisible").toBool()
        || initialRadiationSummary == nullptr
        || !initialRadiationSummary->text().contains(QStringLiteral("unavailable"))) {
        return NECWB_SMOKE_FAILURE("incompatible radiation reference grid");
    }
    radiation2D.setReferenceResults(necwb::ui::ResultData::make(radiationReference), QStringLiteral("Original dipole"));
    radiation2D.setReferenceVisible(false);
    necwb::model::AntennaModel antenna;
    antenna.addWire({1, {0.0, 0.0, -0.5}, {0.0, 0.0, 0.5}, 11, 0.001, 1});
    radiation3D.setModel(antenna);
    necwb::model::AntennaModel elevatedAntenna;
    elevatedAntenna.addWire({1, {-5.0, 0.0, 6.1}, {5.0, 0.0, 6.1}, 11, 0.001, 1});
    const auto resultOriginPreserved = std::abs(
        necwb::ui::resultModelExtentFromOrigin(elevatedAntenna) - 6.1) < 1.0e-12;
    necwb::model::AntennaModel curvedAntenna;
    auto curvedWire = necwb::model::Wire{2, {-1.0, 0.0, 0.0}, {1.0, 0.0, 0.0},
        2, 0.001, 2};
    curvedWire.path = {{-1.0, 0.0, 0.0}, {0.0, 0.0, 4.0}, {1.0, 0.0, 0.0}};
    curvedAntenna.addWire(std::move(curvedWire));
    const auto semanticResultExtent = std::abs(
        necwb::ui::resultModelExtentFromOrigin(curvedAntenna) - 4.0) < 1.0e-12;
    radiation3D.setResults(necwb::ui::ResultData::make(result), QStringLiteral("test-run"));
    radiationPerformance.setResults(necwb::ui::ResultData::make(result), QStringLiteral("test-run"));
    radiationPerformance.setSelectedFrequency(14.2);
    radiation2D.setSettingsChangedCallback([&](const auto& settings) {
        radiation3D.setDisplaySettings(settings);
        radiationPerformance.setComponent(settings.component);
    });
    radiation3D.setSettingsChangedCallback([&](const auto& settings) {
        radiation2D.setDisplaySettings(settings);
        radiationPerformance.setComponent(settings.component);
    });
    radiationPerformance.setComponentChangedCallback([&](auto component) {
        radiation2D.setComponent(component);
        radiation3D.setComponent(component);
    });
    auto* radiation2DComponent = radiation2D.findChild<QComboBox*>(QStringLiteral("radiation2DComponent"));
    auto* radiation2DShowReference = radiation2D.findChild<QCheckBox*>(
        QStringLiteral("radiation2DShowReference"));
    auto* radiation2DFrequency = radiation2D.findChild<QComboBox*>(QStringLiteral("radiation2DFrequency"));
    auto* radiation3DComponent = radiation3D.findChild<QComboBox*>(QStringLiteral("radiation3DComponent"));
    auto* radiation3DShowReference = radiation3D.findChild<QCheckBox*>(
        QStringLiteral("radiation3DShowReference"));
    auto* radiationPerformanceComponent = radiationPerformance.findChild<QComboBox*>(
        QStringLiteral("radiationPerformanceComponent"));
    auto* radiation3DFrequency = radiation3D.findChild<QComboBox*>(QStringLiteral("radiation3DFrequency"));
    auto* radiation2DFloor = radiation2D.findChild<QComboBox*>(QStringLiteral("radiation2DFloor"));
    auto* radiation3DFloor = radiation3D.findChild<QComboBox*>(QStringLiteral("radiation3DFloor"));
    auto* radiation2DSummary = radiation2D.findChild<QLabel*>(QStringLiteral("radiation2DSummary"));
    auto* radiation2DCutPlane = radiation2D.findChild<QComboBox*>(QStringLiteral("radiation2DCutPlane"));
    auto* radiation2DDataset = radiation2D.findChild<QComboBox*>(QStringLiteral("radiation2DDataset"));
    auto* radiation3DDataset = radiation3D.findChild<QComboBox*>(QStringLiteral("radiation3DDataset"));
    auto* radiation2DOrientation = radiation2D.findChild<QPushButton*>(QStringLiteral("radiation2DOrientation"));
    const auto radiation2DShortcuts = radiation2D.findChildren<QShortcut*>();
    auto* radiation2DMaxGainCut = radiation2D.findChild<QPushButton*>(QStringLiteral("radiation2DMaxGainCut"));
    auto* radiation3DSummary = radiation3D.findChild<QLabel*>(QStringLiteral("radiation3DSummary"));
    auto* radiation3DHoverReadout = radiation3D.findChild<QLabel*>(
        QStringLiteral("radiation3DHoverReadout"));
    auto* radiation3DSurface = radiation3D.findChild<QWidget*>(
        QStringLiteral("radiation3DSurface"));
    auto* radiation2DExportImage = radiation2D.findChild<QPushButton*>(QStringLiteral("radiation2DExportImage"));
    auto* radiation2DExportData = radiation2D.findChild<QPushButton*>(QStringLiteral("radiation2DExportData"));
    auto* radiation3DExportImage = radiation3D.findChild<QPushButton*>(QStringLiteral("radiation3DExportImage"));
    auto* radiation3DExportData = radiation3D.findChild<QPushButton*>(QStringLiteral("radiation3DExportData"));
    auto* radiationPerformanceSummary = radiationPerformance.findChild<QLabel*>(
        QStringLiteral("radiationPerformanceSummary"));
    auto* radiationPerformanceShowReference = radiationPerformance.findChild<QCheckBox*>(
        QStringLiteral("radiationPerformanceShowReference"));
    auto* radiationPerformancePlot = radiationPerformance.findChild<QWidget*>(
        QStringLiteral("directionalMetricsPlot"));
    auto* radiationPerformanceElevation = radiationPerformance.findChild<QDoubleSpinBox*>(
        QStringLiteral("radiationPerformanceElevation"));
    auto* radiationPerformanceAzimuth = radiationPerformance.findChild<QDoubleSpinBox*>(
        QStringLiteral("radiationPerformanceAzimuth"));
    auto* radiationPerformanceUsePatternPeak = radiationPerformance.findChild<QPushButton*>(
        QStringLiteral("radiationPerformanceUsePatternPeak"));
    if (radiation2DComponent == nullptr || radiation2DFrequency == nullptr
        || radiation3DComponent == nullptr || radiation3DFrequency == nullptr
        || radiationPerformanceComponent == nullptr
        || radiation2DFloor == nullptr || radiation3DFloor == nullptr
        || radiation2DSummary == nullptr || radiation3DSummary == nullptr
        || radiation3DHoverReadout == nullptr || radiation3DSurface == nullptr
        || radiation2DCutPlane == nullptr || radiation2DOrientation == nullptr
        || radiation2DDataset == nullptr || radiation3DDataset == nullptr
        || radiation2DMaxGainCut == nullptr
        || radiation2DShowReference == nullptr || radiation3DShowReference == nullptr
        || radiationPerformanceShowReference == nullptr
        || radiationPerformanceSummary == nullptr || radiationPerformancePlot == nullptr
        || radiationPerformanceElevation == nullptr
        || radiationPerformanceAzimuth == nullptr
        || radiationPerformanceUsePatternPeak == nullptr
        || radiation2DExportImage == nullptr || radiation2DExportData == nullptr
        || radiation3DExportImage == nullptr || radiation3DExportData == nullptr)
        return NECWB_SMOKE_FAILURE("radiation result controls");
    necwb::analysis::AnalysisResult directionalSeedResult;
    directionalSeedResult.radiation = {
        {14.175, 90.0, 0.0, -999.99, -999.99, -999.99},
        {14.175, 85.0, 0.0, -17.94, -999.99, -17.94},
        {14.175, 15.0, 90.0, 5.86, -999.99, 5.86},
    };
    necwb::ui::RadiationPerformanceView directionalSeedView;
    directionalSeedView.setResults(necwb::ui::ResultData::make(directionalSeedResult), QStringLiteral("direction-test"));
    directionalSeedView.setSelectedFrequency(14.175);
    auto* seededElevation = directionalSeedView.findChild<QDoubleSpinBox*>(
        QStringLiteral("radiationPerformanceElevation"));
    auto* seededAzimuth = directionalSeedView.findChild<QDoubleSpinBox*>(
        QStringLiteral("radiationPerformanceAzimuth"));
    auto* seededSummary = directionalSeedView.findChild<QLabel*>(
        QStringLiteral("radiationPerformanceSummary"));
    auto* seededPeakButton = directionalSeedView.findChild<QPushButton*>(
        QStringLiteral("radiationPerformanceUsePatternPeak"));
    if (seededElevation == nullptr || seededAzimuth == nullptr
        || seededSummary == nullptr || seededPeakButton == nullptr) {
        return NECWB_SMOKE_FAILURE("directional performance seed controls");
    }
    const auto peakDirectionSeeded = seededElevation->value() == 75.0
        && seededAzimuth->value() == 90.0
        && seededSummary->text().contains(QStringLiteral("NEC θ 15"));
    seededElevation->setValue(0.0);
    seededAzimuth->setValue(0.0);
    const auto patternNullExplained = seededSummary->text().contains(
        QStringLiteral("pattern null"));
    seededElevation->setValue(42.0);
    seededAzimuth->setValue(47.0);
    const auto missingDirectionExplained = seededSummary->text().contains(
        QStringLiteral("no matching RP sample"));
    seededPeakButton->click();
    const auto patternPeakRestored = seededElevation->value() == 75.0
        && seededAzimuth->value() == 90.0;
    const auto radiationReferencesDefaultHidden = !radiation2DShowReference->isChecked()
        && !radiation3DShowReference->isChecked()
        && !radiationPerformanceShowReference->isChecked();
    radiation2DShowReference->setChecked(true);
    radiation3DShowReference->setChecked(true);
    radiationPerformanceShowReference->setChecked(true);
    application.processEvents();
    const auto radiation2DReferenceVisible = radiationPolarPlot->property(
        "referenceVisible").toBool();
    const auto radiation3DReferenceVisible = radiation3DSurface->property(
        "referenceVisible").toBool();
    const auto radiationPerformanceReferenceCount = radiationPerformancePlot->property(
        "referenceSeriesCount").toInt();
    const auto radiationReferencesVisible = radiation2DReferenceVisible
        && radiation3DReferenceVisible && radiationPerformanceReferenceCount > 0;
    radiation2DShowReference->setChecked(false);
    radiation3DShowReference->setChecked(false);
    radiationPerformanceShowReference->setChecked(false);
    application.processEvents();
    const auto radiationReferencesCanHide = !radiationPolarPlot->property(
            "referenceVisible").toBool()
        && !radiation3DSurface->property("referenceVisible").toBool()
        && radiationPerformancePlot->property("referenceSeriesCount").toInt() == 0;
    radiation2DShowReference->setChecked(true);
    radiation3DShowReference->setChecked(true);
    radiationPerformanceShowReference->setChecked(true);
    if (!radiationReferencesDefaultHidden || !radiationReferencesVisible
        || !radiationReferencesCanHide)
        return NECWB_SMOKE_FAILURE("radiation reference visibility controls");
    // Space belongs to the pattern only while it has focus: in the main window the key is
    // also used by the geometry view, buttons and text fields.
    const auto spaceChangesCutInsideView = std::ranges::any_of(
        radiation2DShortcuts, [](const QShortcut* shortcut) {
            return shortcut->key() == QKeySequence(Qt::Key_Space)
                && shortcut->context() == Qt::WidgetWithChildrenShortcut;
        });
    radiation3D.resize(900, 700);
    radiation3D.show();
    application.processEvents();
    const auto legendColorCount = [](const QImage& image) {
        auto count = 0;
        for (auto y = 0; y < image.height(); ++y) {
            for (auto x = 0; x < image.width(); ++x) {
                if (QColor::fromRgba(image.pixel(x, y)).hsvSaturation() > 80) ++count;
            }
        }
        return count;
    };
    const auto legendRegion = QRect(10, 42, 285, 108);
    const auto legendColorsBeforeHover = legendColorCount(
        radiation3DSurface->grab(legendRegion).toImage());
    const QPoint radiation3DHoverPoint(radiation3DSurface->width() / 2,
        radiation3DSurface->height() / 3);
    QMouseEvent radiation3DHoverEvent(QEvent::MouseMove, QPointF(radiation3DHoverPoint),
        QPointF(radiation3DSurface->mapToGlobal(radiation3DHoverPoint)), Qt::NoButton,
        Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(radiation3DSurface, &radiation3DHoverEvent);
    application.processEvents();
    const auto legendColorsDuringHover = legendColorCount(
        radiation3DSurface->grab(legendRegion).toImage());
    const auto pitchBeforeDrag = radiation3DSurface->property("viewPitch").toDouble();
    const auto dragStart = QPointF(radiation3DSurface->width() * 0.75,
        radiation3DSurface->height() * 0.75);
    QMouseEvent radiation3DPress(QEvent::MouseButtonPress, dragStart,
        QPointF(radiation3DSurface->mapToGlobal(dragStart.toPoint())), Qt::LeftButton,
        Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(radiation3DSurface, &radiation3DPress);
    const auto dragEnd = dragStart - QPointF(0.0, 30.0);
    QMouseEvent radiation3DDrag(QEvent::MouseMove, dragEnd,
        QPointF(radiation3DSurface->mapToGlobal(dragEnd.toPoint())), Qt::NoButton,
        Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(radiation3DSurface, &radiation3DDrag);
    QMouseEvent radiation3DRelease(QEvent::MouseButtonRelease, dragEnd,
        QPointF(radiation3DSurface->mapToGlobal(dragEnd.toPoint())), Qt::LeftButton,
        Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(radiation3DSurface, &radiation3DRelease);
    application.processEvents();
    const auto verticalOrbitTracksPointer =
        radiation3DSurface->property("viewPitch").toDouble() > pitchBeforeDrag;
    const auto radiation3DProbeVisible = radiation3DHoverReadout->text().contains(
            QStringLiteral("Nearest NEC sample"))
        && radiation3DHoverReadout->text().contains(QStringLiteral("θ"))
        && radiation3DHoverReadout->text().contains(QStringLiteral("φ"))
        && radiation3DHoverReadout->text().contains(QStringLiteral("dBi"))
        && radiation3DSurface->property("hoverReadout").toString()
            == radiation3DHoverReadout->text();
    const auto radiation3DColorScaleVisible = radiation3DSurface->property(
            "gainColorScale").toBool()
        && radiation3DSurface->property("colorScaleMinimum").isValid()
        && radiation3DSurface->property("colorScaleMaximum").isValid()
        && radiation3DSurface->property("currentColorScale").toBool()
        && radiation3DSurface->property("currentColorScaleMinimum").toDouble() == 0.0
        && radiation3DSurface->property("currentColorScaleMaximum").toDouble() > 0.0
        && radiation3DSurface->property("currentColorScaleTop").toDouble() >= 100.0
        && legendColorsBeforeHover > 100
        && legendColorsDuringHover == legendColorsBeforeHover
        && verticalOrbitTracksPointer;
    // The surface: shaded with its grid, solid or see-through, or the wireframe, which has
    // nothing to see through.
    auto* radiation3DStyle = radiation3D.findChild<QComboBox*>(QStringLiteral("radiation3DStyle"));
    auto* radiation3DSeeThrough = radiation3D.findChild<QCheckBox*>(
        QStringLiteral("radiation3DSeeThrough"));
    auto radiation3DLook = radiation3DStyle != nullptr && radiation3DSeeThrough != nullptr
        && radiation3DStyle->count() == 3;
    if (radiation3DLook) {
        radiation3DStyle->setCurrentIndex(0);
        radiation3DSeeThrough->setChecked(false);
        const auto shadedSolid = radiation3DSurface->property("surfaceStyle").toInt() == 0
            && !radiation3DSurface->property("seeThrough").toBool();
        radiation3DStyle->setCurrentIndex(2);
        const auto wireframe = radiation3DSurface->property("surfaceStyle").toInt() == 2
            && !radiation3DSeeThrough->isEnabled();
        radiation3DStyle->setCurrentIndex(0);
        radiation3DSeeThrough->setChecked(true);
        radiation3DLook = shadedSolid && wireframe && radiation3DSeeThrough->isEnabled()
            && radiation3DSurface->property("seeThrough").toBool();
    }
    // A θ×φ grid fills with patches; a single cut has nothing to fill.
    NECWB_SMOKE_STEP();
    {
        std::vector<necwb::ui::SurfaceSample> grid, cut;
        for (auto theta = 0; theta <= 180; theta += 45)
            for (auto phi = 0; phi < 360; phi += 45) {
                const auto t = theta * std::numbers::pi / 180.0, f = phi * std::numbers::pi / 180.0;
                const necwb::ui::SurfaceSample sample{double(theta), double(phi),
                    {std::sin(t) * std::cos(f), std::sin(t) * std::sin(f), std::cos(t)}, 0.8};
                grid.push_back(sample);
                if (phi == 0) cut.push_back(sample);
            }
        QImage canvas(200, 200, QImage::Format_ARGB32);
        canvas.fill(Qt::white);
        QPainter painter(&canvas);
        const necwb::ui::SurfaceView view{0.3, 0.4, 80.0, QPointF(100, 100)};
        const auto cutDrawn = necwb::ui::drawRadiationSurface(painter, cut, view, true, false, 1000);
        const auto gridDrawn = necwb::ui::drawRadiationSurface(painter, grid, view, true, false, 1000);
        painter.end();
        // Wires sort in with a solid surface: one inside it is hidden, one in front of it
        // shows over it.
        QImage sorted(400, 400, QImage::Format_ARGB32);
        sorted.fill(Qt::white);
        QPainter sortedPainter(&sorted);
        const necwb::ui::SurfaceView wide{0.3, 0.4, 80.0, QPointF(200, 200)};
        // Toward the viewer, and right across the screen.
        const necwb::model::Point3D near{-1.8 * std::cos(0.4) * std::sin(0.3),
            -1.8 * std::cos(0.4) * std::cos(0.3), -1.8 * std::sin(0.4)};
        const necwb::model::Point3D right{0.15 * std::cos(0.3), -0.15 * std::sin(0.3), 0};
        const QPen blue(QColor(0, 0, 255), 4);
        const std::vector<necwb::ui::SurfaceLine> wires{{{0, 0, 0}, {0.6, 0, 0}, blue},
            {{near.x - right.x, near.y - right.y, near.z}, {near.x + right.x, near.y + right.y, near.z}, blue}};
        necwb::ui::drawRadiationSurface(sortedPainter, grid, wide, false, false, 4000, wires);
        sortedPainter.end();
        const auto front = wide.project(near).toPoint();
        const auto inside = wide.project({0.4, 0, 0}).toPoint();
        const auto wireSorted = sorted.pixelColor(front) == QColor(0, 0, 255)
            && sorted.pixelColor(inside) != QColor(0, 0, 255);
        if (!wireSorted) qWarning() << "wire sorting" << sorted.pixelColor(front) << sorted.pixelColor(inside);
        radiation3DLook = radiation3DLook && !cutDrawn && gridDrawn && wireSorted
            && canvas.pixelColor(100, 100) != QColor(Qt::white);
    }
    // Fitting: a lobe off to one side is centred and fills the area; the view fits until
    // a zoom, and Reset View fits again. The controls wrap to a narrow centre.
    NECWB_SMOKE_STEP();
    {
        const std::vector<necwb::model::Point3D> lobe{{0, 0, 0}, {1.0, 0.2, 0.1}, {0.6, -0.2, -0.1}};
        const QRectF area(20, 100, 400, 300);
        const auto fitted = necwb::ui::fitSurfaceView(lobe, -0.7, 0.45, area);
        auto inside = true;
        QRectF bounds;
        for (const auto& point : lobe) {
            const auto screen = fitted.project(point);
            inside = inside && area.adjusted(-0.01, -0.01, 0.01, 0.01).contains(screen);
            bounds = bounds.united(QRectF(screen, QSizeF(0.001, 0.001)));
        }
        const auto fills = std::abs(bounds.width() - area.width()) < 0.5
            || std::abs(bounds.height() - area.height()) < 0.5;
        auto* resetView = [&radiation3D]() -> QPushButton* {
            for (auto* button : radiation3D.findChildren<QPushButton*>())
                if (button->text() == QStringLiteral("Reset View")) return button;
            return nullptr;
        }();
        const necwb::ui::Radiation3DView fresh;
        const auto fitsAtStart = fresh.findChild<QWidget*>(QStringLiteral("radiation3DSurface"))
            ->property("autoFit").toBool();
        QWheelEvent wheel(QPointF(50, 50), radiation3DSurface->mapToGlobal(QPointF(50, 50)), {},
            {0, 120}, Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
        QApplication::sendEvent(radiation3DSurface, &wheel);
        const auto zoomStopsFit = !radiation3DSurface->property("autoFit").toBool();
        if (resetView != nullptr) resetView->click();
        const auto resetFits = radiation3DSurface->property("autoFit").toBool();
        const auto narrow = radiation3D.minimumSizeHint().width() <= 560;
        QWidget host;
        auto* flow = new necwb::ui::FlowLayout(&host);
        auto* first = new QWidget(&host);
        auto* second = new QWidget(&host);
        first->setFixedSize(100, 20);
        second->setFixedSize(100, 20);
        flow->addWidget(first);
        flow->addStretch();
        flow->addWidget(second);
        host.show();
        const auto wraps = flow->heightForWidth(250) == 20 && flow->heightForWidth(150) == 46;
        flow->setGeometry(QRect(0, 0, 150, 46));
        const auto rightAligned = second->geometry() == QRect(50, 26, 100, 20);
        const auto fitted3D = inside && fills && fitsAtStart && zoomStopsFit && resetFits
            && narrow && wraps && rightAligned;
        if (!fitted3D)
            qWarning() << "3D fit" << inside << fills << fitsAtStart << zoomStopsFit << resetFits
                       << radiation3D.minimumSizeHint() << flow->heightForWidth(150) << second->geometry();
        radiation3DLook = radiation3DLook && fitted3D;
    }
    radiation2DComponent->setCurrentIndex(1);
    radiation2D.setSelectedFrequency(14.2);
    radiation3D.setSelectedFrequency(14.2);
    radiation3DFloor->setCurrentIndex(4);
    application.processEvents();
    const auto radiationSweepSelectable = radiation2DFrequency->count() == 2
        && radiation2DFrequency->currentData().toDouble() == 14.2
        && radiation3DFrequency->currentData().toDouble() == 14.2
        && !radiation2DFrequency->isHidden() && !radiation3DFrequency->isHidden()
        && radiation2DFrequency->itemText(1).contains(QStringLiteral("2 pattern"));
    radiation2D.setSelectedFrequency(99.0);
    const auto nonPatternFrequencyIgnored = radiation2DFrequency->count() == 2
        && radiation2DFrequency->currentData().toDouble() == 14.2;
    radiation2DFrequency->setCurrentIndex(0);
    application.processEvents();
    const auto radiationFrequencySynchronized =
        radiation3DFrequency->currentData().toDouble() == 14.1;
    radiation2DFrequency->setCurrentIndex(1);
    application.processEvents();
    const auto mixedPatternCutsSeparated = radiation2DCutPlane->count() == 6
        && radiation2DCutPlane->itemData(0).toDouble() == 0.0
        && radiation2DCutPlane->itemData(1).toDouble() == 30.0
        && radiation2DDataset->count() == 2
        && radiation3DDataset->count() == 2
        && radiation3DDataset->currentData().toInt() == 0;
    radiation2D.activateWindow();
    const auto radiation2DActive = QTest::qWaitForWindowActive(&radiation2D);
    const auto cutBeforeArrows = radiation2DCutPlane->currentIndex();
    radiation2DFrequency->setFocus();
    QTest::keyClick(radiation2DFrequency, Qt::Key_Left);
    application.processEvents();
    const auto focusedPickerTakesArrows = radiation2DActive
        && radiation2DFrequency->currentData().toDouble() == 14.1
        && radiation2DCutPlane->currentIndex() == cutBeforeArrows;
    QTest::keyClick(radiation2DFrequency, Qt::Key_Right);
    application.processEvents();
    radiation2DCutPlane->setFocus();
    QTest::keyClick(radiation2DCutPlane, Qt::Key_Right);
    application.processEvents();
    const auto viewArrowsStepCut = radiation2DFrequency->currentData().toDouble() == 14.2
        && radiation2DCutPlane->currentIndex()
            == (cutBeforeArrows + 1) % radiation2DCutPlane->count();
    radiation2DCutPlane->setCurrentIndex(cutBeforeArrows);
    application.processEvents();
    if (!focusedPickerTakesArrows || !viewArrowsStepCut) {
        qWarning() << "pattern arrows" << radiation2DActive << focusedPickerTakesArrows
                   << viewArrowsStepCut;
        return NECWB_SMOKE_FAILURE("pattern view frequency arrows");
    }
    radiation2DDataset->setCurrentIndex(radiation2DDataset->findData(1));
    application.processEvents();
    const auto horizontalDatasetSelectsCompatibleCut = radiation2DOrientation->isEnabled()
        && radiation2DOrientation->text() == QStringLiteral("Show Elevation Cut")
        && radiation2DCutPlane->count() == 1
        && radiation2DCutPlane->currentData().toDouble() == 62.0
        && radiation2DSummary->text().contains(QStringLiteral("peak"));
    radiation2DOrientation->click();
    application.processEvents();
    const auto separateDatasetsSwitchCuts = radiation2DDataset->currentData().toInt() == 0
        && radiation2DOrientation->text() == QStringLiteral("Show Azimuth Cut")
        && radiation2DCutPlane->count() == 6;
    radiation2DDataset->setCurrentIndex(radiation2DDataset->findData(1));
    application.processEvents();
    radiation2DMaxGainCut->click();
    application.processEvents();
    const auto horizontalMaxGainCutStaysCompatible = radiation2DOrientation->text()
        == QStringLiteral("Show Elevation Cut") && radiation2DCutPlane->currentData().toDouble() == 62.0;
    radiation2DDataset->setCurrentIndex(radiation2DDataset->findData(0));
    application.processEvents();
    const auto radiationControlsSynchronized = radiation3DComponent->currentData()
            == radiation2DComponent->currentData()
        && radiationPerformanceComponent->currentData() == radiation2DComponent->currentData()
        && radiation2DFloor->currentData() == radiation3DFloor->currentData();
    const auto radiationMetricsVisible = radiation2DSummary->text().contains(QStringLiteral("HPBW"))
        && radiation3DSummary->text().contains(QStringLiteral("peak"))
        && radiation3DProbeVisible && radiation3DColorScaleVisible && radiation3DLook
        && radiationPerformanceSummary->text().contains(QStringLiteral("Gain 2/2"))
        && radiationPerformanceSummary->text().contains(QStringLiteral("F/B 2/2"))
        && radiationPerformancePlot->property("pointCount").toInt() == 2
        && radiationPerformancePlot->property("seriesCount").toInt() == 6
        && radiationPerformancePlot->property("referenceSeriesCount").toInt() == 3
        && radiationPerformancePlot->property("seriesStyles").toStringList()
            == QStringList{QString::number(static_cast<int>(Qt::DashLine)),
                QString::number(static_cast<int>(Qt::DashLine)),
                QString::number(static_cast<int>(Qt::DashLine)),
                QString::number(static_cast<int>(Qt::SolidLine)),
                QString::number(static_cast<int>(Qt::SolidLine)),
                QString::number(static_cast<int>(Qt::DashLine))}
        && radiationPerformancePlot->property("selectedFrequencyMHz").toDouble() == 14.2;
    const auto radiationExportReady = radiation2DExportImage->isEnabled()
        && radiation2DExportData->isEnabled() && radiation3DExportImage->isEnabled()
        && radiation3DExportData->isEnabled();
    // Go to Peak keeps the kind of cut: elevation at the peak's azimuth (phi 60),
    // azimuth at the peak's elevation (theta 75).
    radiation2DOrientation->click();
    radiation2DMaxGainCut->click();
    application.processEvents();
    const auto elevationMaxGainCutSelected = radiation2DOrientation->text()
            == QStringLiteral("Show Azimuth Cut")
        && radiation2DCutPlane->currentData().toDouble() == 60.0
        && radiation2DSummary->text().contains(QStringLiteral("20.000 dBi"));
    radiation2DOrientation->click();
    radiation2DMaxGainCut->click();
    application.processEvents();
    const auto maxGainCutSelected = elevationMaxGainCutSelected
        && radiation2DOrientation->text() == QStringLiteral("Show Elevation Cut")
        && radiation2DCutPlane->currentData().toDouble() == 75.0
        && radiation2DSummary->text().contains(QStringLiteral("Azimuth cut at El 15°"))
        && radiation2DSummary->text().contains(QStringLiteral("20.000 dBi"));
    necwb::analysis::AnalysisResult signedThetaResult;
    for (auto theta = -90; theta <= 90; theta += 10) {
        for (const auto phi : {0.0, 180.0}) {
            const auto gain = theta == -70 ? 8.2 : -20.0;
            signedThetaResult.radiation.push_back({14.3, static_cast<double>(theta), phi,
                gain, -999.99, gain});
        }
    }
    necwb::ui::RadiationPatternView signedThetaView;
    signedThetaView.setResults(necwb::ui::ResultData::make(signedThetaResult), QStringLiteral("signed-theta-test"));
    auto* signedThetaSummary = signedThetaView.findChild<QLabel*>(
        QStringLiteral("radiation2DSummary"));
    const auto signedThetaTiesNormalized = signedThetaSummary != nullptr
        && signedThetaSummary->text().contains(QStringLiteral("Elevation cut at Az 0°"))
        && signedThetaSummary->text().contains(QStringLiteral("Peak in this cut 8.200 dBi @ El 20°, Az 180°"))
        && signedThetaSummary->text().contains(QStringLiteral("tied at El 20°, Az 0°"))
        && !signedThetaSummary->text().contains(QStringLiteral("430"));
    auto* signedThetaPlot = signedThetaView.findChild<QWidget*>(
        QStringLiteral("radiationPolarPlot"));
    const auto signedThetaCutStaysOpen = signedThetaPlot != nullptr
        && !signedThetaPlot->property("closedPattern").toBool();
    // A cut that misses the main lobe names its own maximum and points at the pattern peak.
    necwb::analysis::AnalysisResult offCutPeakResult;
    for (auto theta = -90; theta <= 90; theta += 10) {
        const auto gain = theta == 80 ? 5.0 : -10.0;
        offCutPeakResult.radiation.push_back({146.0, static_cast<double>(theta), 0.0,
            gain, -999.99, gain});
    }
    for (auto phi = 0; phi < 360; phi += 30) {
        const auto gain = phi == 90 ? 8.0 : 0.0;
        offCutPeakResult.radiation.push_back({146.0, 80.0, static_cast<double>(phi),
            gain, -999.99, gain, {}, {}, {}, 1});
    }
    necwb::ui::RadiationPatternView offCutPeakView;
    offCutPeakView.setResults(necwb::ui::ResultData::make(offCutPeakResult), QStringLiteral("off-cut-test"));
    auto* offCutSummary = offCutPeakView.findChild<QLabel*>(QStringLiteral("radiation2DSummary"));
    auto* offCutPlot = offCutPeakView.findChild<QWidget*>(QStringLiteral("radiationPolarPlot"));
    const auto offCutPeakNamed = offCutSummary != nullptr && offCutPlot != nullptr
        && offCutSummary->text().contains(QStringLiteral("Elevation cut at Az 0°"))
        && offCutSummary->text().contains(QStringLiteral(
            "Peak in this cut 5.000 dBi @ El 10°, Az 0° (sampled, RP step 10°)"))
        && offCutSummary->text().contains(QStringLiteral(
            "Sampled peak (all RP data) 8.000 dBi @ El 10°, Az 90° (sampled, RP step 30°), outside this cut"))
        && offCutSummary->toolTip().contains(QStringLiteral("F/B:"))
        && offCutPlot->property("cutName").toString() == QStringLiteral("Elevation cut at Az 0°");
    necwb::ui::RadiationPerformanceView offCutPerformance;
    offCutPerformance.setResults(necwb::ui::ResultData::make(offCutPeakResult), QStringLiteral("off-cut-test"));
    offCutPerformance.setSelectedFrequency(146.0);
    offCutPerformance.setForwardDirection(80.0, 90.0);
    auto* offCutReadout = offCutPerformance.findChild<QLabel*>(
        QStringLiteral("radiationPerformanceReadout"));
    auto* offCutElevation = offCutPerformance.findChild<QDoubleSpinBox*>(
        QStringLiteral("radiationPerformanceElevation"));
    const auto forwardDirectionReadout = offCutReadout != nullptr && offCutElevation != nullptr
        && offCutElevation->value() == 10.0
        && offCutReadout->text().contains(QStringLiteral("Gain toward El 10°, Az 90°: 8.000 dBi"))
        && offCutReadout->toolTip().contains(QStringLiteral("F/R:"));
    necwb::analysis::AnalysisResult crossingCutsResult;
    const auto lobe = [](double theta, double phi) {
        const auto azimuthOffset = std::abs(std::remainder(phi, 360.0));
        return 10.0 - 0.3 * std::abs(theta - 80.0) - 0.05 * azimuthOffset;
    };
    for (auto theta = 0; theta <= 90; theta += 5) {
        for (auto phi = 0; phi < 360; phi += 5) {
            const auto gain = lobe(theta, phi);
            crossingCutsResult.radiation.push_back({146.0, static_cast<double>(theta),
                static_cast<double>(phi), gain, -999.99, gain});
        }
    }
    for (auto phi = 0; phi < 360; ++phi) {
        const auto gain = lobe(80.0, phi);
        crossingCutsResult.radiation.push_back({146.0, 80.0, static_cast<double>(phi),
            gain, -999.99, gain, {}, {}, {}, 1});
    }
    for (auto theta = 0; theta <= 90; ++theta) {
        for (const auto phi : {0.0, 180.0}) {
            const auto gain = lobe(theta, phi);
            crossingCutsResult.radiation.push_back({146.0, static_cast<double>(theta), phi,
                gain, -999.99, gain, {}, {}, {}, 2});
        }
    }
    necwb::ui::RadiationPatternView crossingCutsView;
    crossingCutsView.setResults(necwb::ui::ResultData::make(crossingCutsResult), QStringLiteral("crossing-test"));
    auto* crossingDataset = crossingCutsView.findChild<QComboBox*>(
        QStringLiteral("radiation2DDataset"));
    auto* crossingPlane = crossingCutsView.findChild<QComboBox*>(
        QStringLiteral("radiation2DCutPlane"));
    auto* crossingToggle = crossingCutsView.findChild<QPushButton*>(
        QStringLiteral("radiation2DOrientation"));
    auto* crossingSummary = crossingCutsView.findChild<QLabel*>(
        QStringLiteral("radiation2DSummary"));
    auto crossingCutsPair = false;
    if (crossingDataset != nullptr && crossingPlane != nullptr && crossingToggle != nullptr
        && crossingSummary != nullptr) {
        crossingDataset->setCurrentIndex(crossingDataset->findData(2));
        application.processEvents();
        // An elevation-cut dataset no longer offers two-point "azimuth cuts" of its own.
        const auto elevationOnly = crossingToggle->text() == QStringLiteral("Show Azimuth Cut")
            && crossingToggle->isEnabled()
            && crossingToggle->toolTip().contains(QStringLiteral("RP 2"));
        crossingToggle->click();
        application.processEvents();
        const auto toFineAzimuth = crossingDataset->currentData().toInt() == 1
            && crossingPlane->currentData().toDouble() == 80.0
            && crossingSummary->text().startsWith(QStringLiteral("Switched to RP 2"));
        // The note is one-time: the next change clears it.
        crossingCutsView.findChild<QComboBox*>(QStringLiteral("radiation2DScale"))
            ->setCurrentIndex(1);
        application.processEvents();
        const auto switchNoteClears = !crossingSummary->text().contains(
            QStringLiteral("Switched to"));
        crossingToggle->click();
        application.processEvents();
        crossingCutsPair = elevationOnly && toFineAzimuth && switchNoteClears
            && crossingDataset->currentData().toInt() == 2
            && crossingPlane->currentData().toDouble() == 0.0;
    }
    necwb::ui::RadiationPatternView emptyRadiation2D;
    emptyRadiation2D.setResults({}, QStringLiteral("empty-radiation-test"));
    auto* emptyRadiationFrequency = emptyRadiation2D.findChild<QComboBox*>(
        QStringLiteral("radiation2DFrequency"));
    auto* emptyRadiationSummary = emptyRadiation2D.findChild<QLabel*>(
        QStringLiteral("radiation2DSummary"));
    auto* emptyRadiationExport = emptyRadiation2D.findChild<QPushButton*>(
        QStringLiteral("radiation2DExportData"));
    const auto missingRadiationReported = emptyRadiationFrequency != nullptr
        && emptyRadiationFrequency->count() == 0 && emptyRadiationSummary != nullptr
        && emptyRadiationSummary->text().contains(QStringLiteral("No"))
        && emptyRadiationExport != nullptr && !emptyRadiationExport->isEnabled();
    currents.show(); radiation2D.show(); radiation3D.show(); application.processEvents();
    QImage fieldImage(800, 600, QImage::Format_ARGB32_Premultiplied);
    fieldImage.fill(Qt::transparent); QPainter fieldPainter(&fieldImage);
    currents.render(&fieldPainter); radiation2D.render(&fieldPainter); radiation3D.render(&fieldPainter);
    fieldPainter.end();
    necwb::analysis::AnalysisResult currentOnly;
    currentOnly.currents = result.currents;
    radiation3D.setResults(necwb::ui::ResultData::make(currentOnly), QStringLiteral("Model: test.nec · Run: current-only"));
    radiation3D.setSelectedFrequency(14.1);
    application.processEvents();
    const auto missingRadiationDisablesDataExport = !radiation3DExportData->isEnabled()
        && radiation3DExportImage->isEnabled();
    QImage currentImage(800, 600, QImage::Format_ARGB32_Premultiplied);
    currentImage.fill(Qt::transparent); QPainter currentPainter(&currentImage);
    radiation3D.render(&currentPainter); currentPainter.end();
    const auto passed = !fieldImage.isNull()
        && !currentImage.isNull()
        && peakDirectionSeeded
        && patternNullExplained
        && missingDirectionExplained
        && patternPeakRestored
        && radiationControlsSynchronized
        && radiationSweepSelectable
        && nonPatternFrequencyIgnored
        && radiationFrequencySynchronized
        && mixedPatternCutsSeparated
        && horizontalDatasetSelectsCompatibleCut
        && spaceChangesCutInsideView
        && separateDatasetsSwitchCuts
        && horizontalMaxGainCutStaysCompatible
        && radiationMetricsVisible
        && radiationExportReady
        && maxGainCutSelected
        && signedThetaTiesNormalized
        && signedThetaCutStaysOpen
        && offCutPeakNamed
        && forwardDirectionReadout
        && crossingCutsPair
        && missingRadiationReported
        && missingRadiationDisablesDataExport
        && resultOriginPreserved
        && semanticResultExtent;
    if (!passed) return NECWB_SMOKE_FAILURE("final integrated smoke state");
    return 0;
}

auto resultsColumn(QApplication& application) -> int
{
    auto result = sampleResult();
    // The results column: one selected frequency drives the key numbers, the thumbnails
    // and the full view, and survives a new run that has it.
    NECWB_SMOKE_STEP();
    {
        QSettings{}.remove(QStringLiteral("resultsColumn"));
        QWidget host;
        necwb::ui::ResultsController results(&host);
        auto fullViewShown = false;
        std::optional<double> statusFrequency;
        results.setShowFullViewCallback([&fullViewShown](bool shown) { fullViewShown = shown; });
        results.setFrequenciesChangedCallback(
            [&statusFrequency](const auto&, std::optional<double> selected) {
                statusFrequency = selected;
            });
        auto* column = results.column();
        auto* fullView = results.fullView();
        auto* hostLayout = new QHBoxLayout(&host);
        hostLayout->addWidget(fullView, 1);
        hostLayout->addWidget(column);
        host.resize(1100, 900);
        host.show();
        application.processEvents();
        const auto text = [column](const char* name) {
            const auto* found = column->findChild<QLabel*>(QString::fromLatin1(name));
            return found == nullptr ? QString{} : found->text();
        };
        auto* frequency = column->findChild<QComboBox*>(QStringLiteral("resultsFrequency"));
        auto* empty = column->findChild<QLabel*>(QStringLiteral("resultsColumnEmpty"));
        auto* azimuth = column->findChild<QWidget*>(QStringLiteral("azimuthThumbnail"));
        auto* currents = column->findChild<QWidget*>(QStringLiteral("currentsThumbnail"));
        if (frequency == nullptr || empty == nullptr || azimuth == nullptr || currents == nullptr)
            return NECWB_SMOKE_FAILURE("results column controls");
        // With no results nothing stretches: the strip keeps its own height, the overlay row
        // is hidden, and the empty line sits right under the strip.
        const auto* strip = column->findChild<QWidget*>(QStringLiteral("resultsStrip"));
        const auto* overlayToggle =
            column->findChild<QWidget*>(QStringLiteral("showHistoricalOverlay"));
        const auto emptyState = empty->isVisible() && !azimuth->isVisible() && strip != nullptr
            && overlayToggle != nullptr && !overlayToggle->isVisible()
            && strip->height() <= strip->sizeHint().height()
            && empty->y() - (strip->y() + strip->height()) < 12
            && empty->height() <= empty->sizeHint().height();
        if (!emptyState) {
            std::fprintf(stderr, "empty results column: strip %d (hint %d), empty at %d h %d\n",
                strip == nullptr ? -1 : strip->height(),
                strip == nullptr ? -1 : strip->sizeHint().height(), empty->y(), empty->height());
        }
        results.setResults(necwb::ui::ResultData::make(result), QStringLiteral("column-run"), {});
        application.processEvents();
        // A first run selects minimum SWR: 50 Ω at 14.1 MHz.
        const auto minimumSwrSelected = frequency->count() == 3
            && frequency->currentData().toDouble() == 14.1 && statusFrequency == 14.1
            && !empty->isVisible() && azimuth->isVisible() && overlayToggle->isVisible()
            && azimuth->height() > 100
            && text("resultsSwr").startsWith(QStringLiteral("1"))
            && text("resultsSwr").contains(QStringLiteral("(Z0 50 Ω)"))
            && text("resultsGain").contains(QStringLiteral("dBi @"))
            && text("resultsExtrema").contains(QStringLiteral("Min SWR"))
            && text("resultsExtrema").contains(QStringLiteral("Band peak"));
        // 14.0 MHz has impedance only: the pattern and current thumbnails shrink to a note.
        frequency->setCurrentIndex(frequency->findData(14.0));
        application.processEvents();
        const auto missingDataNoted = statusFrequency == 14.0
            && text("resultsGain") == QString::fromUtf8("—")
            && azimuth->height() < 60 && currents->height() < 60;
        frequency->setCurrentIndex(frequency->findData(14.2));
        results.setResults(necwb::ui::ResultData::make(result), QStringLiteral("rerun"), {});
        application.processEvents();
        const auto frequencyKept = frequency->currentData().toDouble() == 14.2;
        results.setReferenceImpedance(200.0);
        application.processEvents();
        const auto z0Followed = frequency->currentData().toDouble() == 14.2
            && text("resultsSwr").contains(QStringLiteral("(Z0 200 Ω)"));
        results.setStale(true);
        application.processEvents();
        const auto* stale = column->findChild<QLabel*>(QStringLiteral("resultsStale"));
        const auto staleMarked = stale != nullptr && stale->isVisible()
            && !column->findChild<QWidget*>(QStringLiteral("resultsStripValues"))->isEnabled();
        results.setStale(false);
        // Clicking a thumbnail opens its view in the center; Esc goes back.
        QMouseEvent press(QEvent::MouseButtonPress, QPointF(20, 20), azimuth->mapToGlobal(QPointF(20, 20)),
            Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
        QMouseEvent release(QEvent::MouseButtonRelease, QPointF(20, 20),
            azimuth->mapToGlobal(QPointF(20, 20)), Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
        QApplication::sendEvent(azimuth, &press);
        QApplication::sendEvent(azimuth, &release);
        application.processEvents();
        const auto* title = fullView->findChild<QLabel*>(QStringLiteral("resultFullViewTitle"));
        const auto fullViewOpened = fullViewShown && title != nullptr
            && title->text() == QStringLiteral("Azimuth pattern")
            && fullView->findChild<QComboBox*>(QStringLiteral("radiation2DFrequency"))->isHidden();
        for (auto* escapeShortcut : fullView->findChildren<QShortcut*>()) {
            if (escapeShortcut->key() == QKeySequence(Qt::Key_Escape))
                emit escapeShortcut->activated();
        }
        const auto escapeReturned = !fullViewShown;
        // A row clicked in the full impedance table selects its frequency everywhere.
        results.showView(necwb::ui::ResultView::ImpedanceTable);
        application.processEvents();
        // The impedance table has nine columns; the currents table eight.
        const auto tables = fullView->findChildren<QTableWidget*>();
        const auto impedanceTable = std::ranges::find_if(tables,
            [](const QTableWidget* table) { return table->columnCount() == 9; });
        if (impedanceTable != tables.end()) {
            QMetaObject::invokeMethod(*impedanceTable, "cellClicked", Qt::DirectConnection,
                Q_ARG(int, 0), Q_ARG(int, 0));
        }
        application.processEvents();
        const auto tableSetsFrequency = frequency->currentData().toDouble() == 14.0
            && statusFrequency == 14.0;
        // The currents thumbnail never animates.
        const auto noAnimation = std::ranges::none_of(column->findChildren<QTimer*>(),
            [](const QTimer* timer) { return timer->isActive(); });
        results.clear();
        results.setResults(necwb::ui::ResultData::make(result), QStringLiteral("next-model"), {});
        const auto clearForgetsFrequency = frequency->currentData().toDouble() == 14.1;
        // A live point shows in the column only: data(), the full view and its exports keep
        // the full run, and only the live frequency is up to date.
        application.processEvents();
        const auto fullData = results.data();
        results.setStale(true);
        necwb::analysis::AnalysisResult point;
        point.feedpoints = {{14.1, 1, 6, {1.0, 0.0}, {0.01, 0.0}, {100.0, 0.0}, 0.005}};
        auto exported = false;
        results.setStatusCallback([&exported](const QString& message) {
            exported = message.startsWith(QStringLiteral("Exported the last full run"));
        });
        results.setLivePoint(point, 14.1);
        results.showView(necwb::ui::ResultView::Azimuth);
        application.processEvents();
        QTimer::singleShot(0, [] {
            if (auto* dialog = QApplication::activeModalWidget()) dialog->close();
        });
        if (auto* exportImage = fullView->findChild<QPushButton*>(
                QStringLiteral("radiation2DExportImage")))
            exportImage->click();
        const auto liveDisplayOnly = results.data() == fullData
            && text("resultsSwr").startsWith(QStringLiteral("2")) && !stale->isVisible()
            && !results.isStaleAt(14.1) && results.isStaleAt(14.0) && exported
            && title->text().contains(QStringLiteral("last full run"));
        results.clearLivePoints();
        const auto liveCleared = text("resultsSwr").startsWith(QStringLiteral("1"))
            && stale->isVisible();
        const std::array checks{std::pair{"empty state", emptyState},
            std::pair{"minimum SWR selected", minimumSwrSelected},
            std::pair{"missing data noted", missingDataNoted},
            std::pair{"frequency kept", frequencyKept}, std::pair{"Z0 followed", z0Followed},
            std::pair{"stale marked", staleMarked}, std::pair{"full view opened", fullViewOpened},
            std::pair{"escape returned", escapeReturned},
            std::pair{"table sets frequency", tableSetsFrequency},
            std::pair{"no animation", noAnimation},
            std::pair{"clear forgets frequency", clearForgetsFrequency},
            std::pair{"live display only", liveDisplayOnly},
            std::pair{"live cleared", liveCleared}};
        for (const auto& [name, passed] : checks) {
            if (passed) continue;
            std::fprintf(stderr, "results column %s failed: frequency %s, SWR \"%s\", gain \"%s\"\n",
                name, qUtf8Printable(frequency->currentText()), qUtf8Printable(text("resultsSwr")),
                qUtf8Printable(text("resultsGain")));
            return NECWB_SMOKE_FAILURE("results column");
        }
        QSettings{}.remove(QStringLiteral("resultsColumn"));
    }
    return 0;
}

// The Smith chart: one trace per source normalized to Z0, the selected frequency marked and
// picked by a click, the overlay dashed, live points hollow, a lone point and a point beyond
// the rim each visible, and the view opened from More Views.
auto smithChart(QApplication& application) -> int
{
    QSettings{}.remove(QStringLiteral("results/smithSwrCircle"));
    const auto paint = [](QWidget& widget) {
        QImage image(widget.size(), QImage::Format_ARGB32_Premultiplied);
        QPainter painter(&image);
        widget.render(&painter);
    };
    const auto result = sampleResult();
    necwb::ui::SmithChartView view;
    view.resize(700, 600);
    view.setResults(necwb::ui::ResultData::make(result), QStringLiteral("smith"));
    view.setSelectedFrequency(14.1);
    std::optional<double> activated;
    view.setFrequencyActivatedCallback([&activated](double frequency) { activated = frequency; });
    view.show();
    application.processEvents();
    paint(view);
    auto* chart = view.findChild<QWidget*>(QStringLiteral("smithChart"));
    auto* source = view.findChild<QComboBox*>(QStringLiteral("smithSource"));
    auto* swrCircle = view.findChild<QComboBox*>(QStringLiteral("smithSwrCircle"));
    if (chart == nullptr || source == nullptr || swrCircle == nullptr
        || view.findChild<QAction*>(QStringLiteral("smithExportImage")) == nullptr
        || view.findChild<QAction*>(QStringLiteral("smithExportData")) == nullptr)
        return NECWB_SMOKE_FAILURE("Smith chart controls");
    const auto property = [chart](const char* name) { return chart->property(name); };
    // The chart fills the view under one row of controls.
    const auto filled = chart->height() > view.height() - 60 && chart->width() > view.width() - 20;
    const auto oneTrace = property("traceCount").toInt() == 1
        && property("pointCount").toInt() == 3 && property("loneMarkerCount").toInt() == 0
        && property("selectedMarkerCount").toInt() == 1 && source->isHidden()
        && property("title").toString() == QString::fromUtf8("Smith · Z0 50 Ω")
        && property("swrCircle").toDouble() == 2.0;
    // At 14.1 MHz the model is matched: the centre, SWR 1.
    const auto positions = property("pointPositions").toList();
    const auto centreMarked = positions.size() == 3
        && QLineF(property("selectedMarkerPosition").toPointF(),
               chart->property("chartCentre").toPointF()).length() < 1.0
        && property("readout").toString().contains(QStringLiteral("SWR 1.00"));
    // A click near a trace point selects its frequency; At: moves the marker.
    QTest::mouseClick(chart, Qt::LeftButton, {}, (positions.value(2).toPointF() + QPointF(3, 2)).toPoint());
    const auto clickSelects = activated == 14.2;
    view.setSelectedFrequency(14.2);
    paint(view);
    const auto markerMoved = QLineF(property("selectedMarkerPosition").toPointF(),
        positions.value(2).toPointF()).length() < 1.0
        && property("readout").toString().contains(QStringLiteral("14.200 MHz"));
    // Hover reads out the point under the pointer.
    QTest::mouseMove(chart, positions.value(0).toPointF().toPoint());
    application.processEvents();
    paint(view);
    const auto hoverReads = property("readout").toString().contains(QStringLiteral("14.000 MHz"))
        && property("readout").toString().contains(QString::fromUtf8("40.0 − j12.0 Ω"))
        && property("readout").toString().contains(QString::fromUtf8("|Γ|"))
        && property("readout").toString().contains(QStringLiteral("RL"));
    QTest::mouseMove(&view, QPoint(2, 2));
    // Z0 follows Setup, in the title too.
    view.setReferenceImpedance(75.0);
    paint(view);
    const auto z0Followed = property("title").toString() == QString::fromUtf8("Smith · Z0 75 Ω");
    view.setReferenceImpedance(50.0);
    // The historical overlay: dashed, behind the trace, only while shown.
    auto reference = result;
    for (auto& point : reference.feedpoints) point.impedance *= 1.2;
    reference.feedpoints.push_back({21.0, 1, 6, {1.0, 0.0}, {0.01, 0.0}, {10.0, 0.0}, 0.005});
    view.setReferenceResults(necwb::ui::ResultData::make(reference), QStringLiteral("run 1"));
    view.setReferenceVisible(true);
    paint(view);
    const auto overlayShown = property("referenceTraceCount").toInt() == 1
        && property("traceCount").toInt() == 1
        && property("readout").toString().contains(QStringLiteral("Compared run 1"));
    view.setReferenceVisible(false);
    paint(view);
    const auto overlayHidden = property("referenceTraceCount").toInt() == 0;
    // A live point: a hollow marker on the full run's trace, its values read out at At:.
    view.setLivePoints({{14.2, 1, 6, {1.0, 0.0}, {0.01, 0.0}, {100.0, 0.0}, 0.005}});
    paint(view);
    const auto liveMarked = property("liveMarkerCount").toInt() == 1
        && property("pointCount").toInt() == 3
        && property("readout").toString().contains(QStringLiteral("live"))
        && property("readout").toString().contains(QStringLiteral("SWR 2.00"));
    // Image… saves the last full run: no live markers and no live readout.
    const auto onScreen = chart->grab().toImage();
    const auto exported = view.exportedImage().toImage();
    view.setLivePoints({});
    const auto exportOmitsLive = !exported.isNull() && exported != onScreen
        && exported == chart->grab().toImage();
    // The SWR circle is a remembered choice.
    swrCircle->setCurrentIndex(swrCircle->findData(3.0));
    const auto circleRemembered = property("swrCircle").toDouble() == 3.0
        && QSettings{}.value(QStringLiteral("results/smithSwrCircle")).toDouble() == 3.0;
    swrCircle->setCurrentIndex(0);
    const auto circleOff = property("swrCircle").toDouble() == 0.0;
    // Two feedpoints: one trace each, and a picker that narrows to one.
    auto twoSources = result;
    for (auto point : result.feedpoints) {
        point.wireTag = 2;
        point.segment = 3;
        point.impedance = {30.0, point.impedance.imag() - 20.0};
        twoSources.feedpoints.push_back(point);
    }
    view.setResults(necwb::ui::ResultData::make(twoSources), QStringLiteral("two"));
    paint(view);
    const auto twoTraces = property("traceCount").toInt() == 2 && !source->isHidden()
        && source->count() == 3 && property("legendLabels").toStringList().size() == 2;
    source->setCurrentIndex(2);
    paint(view);
    const auto picked = property("traceCount").toInt() == 1
        && property("readout").toString().contains(QString::fromUtf8("30.0 − j2.0 Ω"));
    // One frequency: one visible marker. A negative resistance sits on the rim with a note.
    necwb::analysis::AnalysisResult lone;
    lone.feedpoints = {{14.1, 1, 6, {1.0, 0.0}, {0.01, 0.0}, {-25.0, 10.0}, 0.005}};
    view.setResults(necwb::ui::ResultData::make(lone), QStringLiteral("lone"));
    view.setSelectedFrequency(14.1);
    paint(view);
    const auto rimPoint = chart->property("pointPositions").toList().value(0).toPointF();
    const auto lonePoint = property("loneMarkerCount").toInt() == 1 && source->isHidden()
        && property("rimClippedCount").toInt() == 1
        && property("note").toString().contains(QString::fromUtf8("|Γ| > 1"))
        && std::abs(QLineF(rimPoint, chart->property("chartCentre").toPointF()).length()
               - property("chartRadius").toDouble()) < 1.0
        && property("readout").toString().contains(QString::fromUtf8("SWR ∞"));
    // An overlay of one point gets a marker of its own, as the run's lone point does.
    necwb::analysis::AnalysisResult loneReference;
    loneReference.feedpoints = {{14.1, 1, 6, {1.0, 0.0}, {0.01, 0.0}, {60.0, 10.0}, 0.005}};
    view.setReferenceResults(necwb::ui::ResultData::make(loneReference), QStringLiteral("run 2"));
    view.setReferenceVisible(true);
    paint(view);
    const auto loneOverlay = property("referenceTraceCount").toInt() == 1
        && property("loneReferenceMarkerCount").toInt() == 1
        && property("loneMarkerCount").toInt() == 1;
    view.setReferenceVisible(false);
    // The chart opens from More Views and follows the controller's live points.
    auto liveFollowed = false;
    auto opened = false;
    {
        QWidget host;
        necwb::ui::ResultsController results(&host);
        auto shown = false;
        results.setShowFullViewCallback([&shown](bool show) { shown = show; });
        auto* layout = new QHBoxLayout(&host);
        layout->addWidget(results.fullView(), 1);
        layout->addWidget(results.column());
        host.resize(1100, 800);
        host.show();
        results.setResults(necwb::ui::ResultData::make(result), QStringLiteral("smith-run"), {});
        application.processEvents();
        auto* views = results.column()->findChild<QListWidget*>(QStringLiteral("resultsMoreViews"));
        QListWidgetItem* smith = nullptr;
        for (auto row = 0; views != nullptr && row < views->count(); ++row) {
            if (views->item(row)->text() == QStringLiteral("Smith chart")) smith = views->item(row);
        }
        if (smith != nullptr && (smith->flags() & Qt::ItemIsEnabled))
            emit views->itemClicked(smith);
        application.processEvents();
        const auto* title = results.fullView()->findChild<QLabel*>(QStringLiteral("resultFullViewTitle"));
        auto* fullChart = results.fullView()->findChild<QWidget*>(QStringLiteral("smithChart"));
        opened = shown && title != nullptr && title->text() == QStringLiteral("Smith chart")
            && fullChart != nullptr && fullChart->isVisible();
        necwb::analysis::AnalysisResult point;
        point.feedpoints = {{14.1, 1, 6, {1.0, 0.0}, {0.01, 0.0}, {100.0, 0.0}, 0.005}};
        results.setLivePoint(point, 14.1);
        application.processEvents();
        if (fullChart != nullptr) {
            paint(*fullChart);
            liveFollowed = fullChart->property("liveMarkerCount").toInt() == 1
                && fullChart->property("pointCount").toInt() == 3
                && fullChart->property("readout").toString().contains(QStringLiteral("SWR 2.00"));
            results.clearLivePoints();
            paint(*fullChart);
            liveFollowed = liveFollowed && fullChart->property("liveMarkerCount").toInt() == 0;
        }
    }
    QSettings{}.remove(QStringLiteral("results/smithSwrCircle"));
    const std::array checks{std::pair{"fills the view", filled}, std::pair{"one trace", oneTrace},
        std::pair{"centre marked", centreMarked}, std::pair{"click selects", clickSelects},
        std::pair{"marker moved", markerMoved}, std::pair{"hover reads out", hoverReads},
        std::pair{"Z0 followed", z0Followed}, std::pair{"overlay shown", overlayShown},
        std::pair{"overlay hidden", overlayHidden}, std::pair{"live marked", liveMarked},
        std::pair{"export omits live", exportOmitsLive}, std::pair{"lone overlay", loneOverlay},
        std::pair{"circle remembered", circleRemembered}, std::pair{"circle off", circleOff},
        std::pair{"two traces", twoTraces}, std::pair{"source picked", picked},
        std::pair{"lone point", lonePoint}, std::pair{"opened from More Views", opened},
        std::pair{"live followed", liveFollowed}};
    for (const auto& [name, passed] : checks) {
        if (passed) continue;
        std::fprintf(stderr, "Smith chart %s failed: readout \"%s\" note \"%s\"\n", name,
            qUtf8Printable(property("readout").toString()),
            qUtf8Printable(property("note").toString()));
        return NECWB_SMOKE_FAILURE("Smith chart");
    }
    return 0;
}

// The Smith chart's range and zoom: a band limits the model, the measured file and the end
// labels to its frequencies, At: outside it is still read out, a custom range is asked for,
// the range is remembered per model and named in the export status; the wheel zooms, a drag
// pans, a click still selects, and Fit or a double-click toggle between fitted and whole.
auto smithRangeAndZoom(QApplication& application) -> int
{
    const auto measuredKey = QStringLiteral("results/measuredFiles");
    QSettings{}.remove(measuredKey);
    const auto cleanup = qScopeGuard([&measuredKey] { QSettings{}.remove(measuredKey); });
    QTemporaryDir folder;
    const auto write = [&folder](const char* name, const char* text) {
        const auto path = folder.filePath(QString::fromUtf8(name));
        QFile file(path);
        if (file.open(QIODevice::WriteOnly | QIODevice::Text)) file.write(text);
        return path;
    };
    // Seven measured points, four of them in 20 m.
    const auto measuredPath = write("wide.s1p", "# MHz S RI R 50\n13.9 0.3 0\n14.0 0.2 0.1\n"
        "14.1 0.1 0.1\n14.2 0 0.1\n14.3 -0.1 0.1\n14.4 -0.2 0\n14.5 -0.3 -0.1\n");
    const auto modelPath = folder.filePath(QStringLiteral("wide.nec"));
    const auto otherPath = folder.filePath(QStringLiteral("other.nec"));
    const auto paint = [](QWidget& widget) {
        QImage image(widget.size(), QImage::Format_ARGB32_Premultiplied);
        QPainter painter(&image);
        widget.render(&painter);
    };
    // A 3–30 MHz sweep in 0.25 MHz steps that circles the chart, and 18.1 MHz, the only
    // point in 17 m.
    necwb::analysis::AnalysisResult wide;
    for (auto step = 0; step <= 108; ++step) {
        const auto frequency = 3.0 + 0.25 * step;
        wide.feedpoints.push_back({frequency, 1, 6, {1.0, 0.0}, {0.01, 0.0},
            {60.0 + 40.0 * std::sin(frequency), 150.0 * std::cos(frequency * 1.3)}, 0.005});
    }
    wide.feedpoints.push_back({18.1, 1, 6, {1.0, 0.0}, {0.01, 0.0}, {80.0, 20.0}, 0.005});
    std::ranges::sort(wide.feedpoints, {}, &necwb::analysis::FeedpointResult::frequencyMHz);
    const auto total = static_cast<int>(wide.feedpoints.size());

    QWidget host;
    necwb::ui::ResultsController results(&host);
    QString status;
    results.setStatusCallback([&status](const QString& message) { status = message; });
    auto* layout = new QHBoxLayout(&host);
    layout->addWidget(results.fullView(), 1);
    layout->addWidget(results.column());
    host.resize(1100, 800);
    host.show();
    results.openModel(modelPath);
    results.setResults(necwb::ui::ResultData::make(wide), QStringLiteral("wide"), {});
    results.setFrequency(14.0);
    results.showView(necwb::ui::ResultView::SmithChart);
    application.processEvents();
    results.loadMeasured(measuredPath);
    auto* chart = results.fullView()->findChild<QWidget*>(QStringLiteral("smithChart"));
    auto* range = results.fullView()->findChild<QComboBox*>(QStringLiteral("smithRange"));
    auto* fit = results.fullView()->findChild<QToolButton*>(QStringLiteral("smithFit"));
    if (chart == nullptr || range == nullptr || fit == nullptr)
        return NECWB_SMOKE_FAILURE("Smith chart range and zoom controls");
    const auto property = [chart](const char* name) { return chart->property(name); };
    const auto pick = [&](const QString& key) {
        const auto index = range->findData(key);
        range->setCurrentIndex(index);
        emit range->activated(index);
        application.processEvents();
        paint(*chart);
        return index >= 0;
    };
    paint(*chart);
    // The bands the sweep lands in, and no others; the whole sweep shown.
    QStringList offered;
    for (auto index = 0; index < range->count(); ++index) offered.push_back(range->itemText(index));
    const auto bandsOffered = offered == QStringList{QStringLiteral("All"), QStringLiteral("80 m"),
        QStringLiteral("40 m"), QStringLiteral("20 m"), QStringLiteral("17 m"), QStringLiteral("15 m"),
        QStringLiteral("10 m"), QString::fromUtf8("Custom…")};
    const auto wholeShown = property("pointCount").toInt() == total
        && property("measuredPointCount").toInt() == 7 && property("zoomScale").toDouble() == 1.0
        && property("endLabels").toStringList()
            == QStringList{QStringLiteral("3.000"), QStringLiteral("30.000")};
    const auto wholeEnds = property("endLabelPositions").toList();

    // 20 m: two model points, four measured, the end labels on 14.0 and 14.25, fitted.
    const auto band = pick(QStringLiteral("20 m"));
    const auto filtered = band && property("pointCount").toInt() == 2
        && property("measuredPointCount").toInt() == 4
        && property("endLabels").toStringList()
            == QStringList{QStringLiteral("14.000"), QStringLiteral("14.250")}
        && property("endLabelPositions").toList() != wholeEnds;
    const auto fittedOnFilter = property("viewFitted").toBool()
        && property("zoomScale").toDouble() > 1.0;
    // At: outside the band is still read out, marked as such; the markers stay off the chart.
    results.setFrequency(7.0);
    application.processEvents();
    paint(*chart);
    const auto outside = property("readout").toString().contains(QStringLiteral("7.000 MHz · outside range"))
        && property("selectedMarkerCount").toInt() == 0
        && std::isnan(property("measuredMarkerFrequencyMHz").toDouble());
    results.setFrequency(14.0);
    application.processEvents();
    // A band of one point gets the lone-point marker.
    pick(QStringLiteral("17 m"));
    const auto lone = property("pointCount").toInt() == 1 && property("loneMarkerCount").toInt() == 1;

    // The wheel zooms about the pointer; a click on a point still selects its frequency.
    pick(QStringLiteral("All"));
    const auto allScale = property("zoomScale").toDouble();
    const auto wheel = [&](QPointF at, int delta) {
        QWheelEvent event(at, chart->mapToGlobal(at), {}, {0, delta}, Qt::NoButton, Qt::NoModifier,
            Qt::NoScrollPhase, false);
        QApplication::sendEvent(chart, &event);
        paint(*chart);
    };
    pick(QStringLiteral("20 m"));
    const auto bandScale = property("zoomScale").toDouble();
    const auto target = property("pointPositions").toList().value(1).toPointF();
    wheel(target, 240);
    const auto zoomScale = property("zoomScale").toDouble();
    const auto zoomed = zoomScale > bandScale * 1.4 && !property("viewFitted").toBool()
        && QLineF(property("pointPositions").toList().value(1).toPointF(), target).length() < 1.0;
    const auto point = property("pointPositions").toList().value(1).toPointF();
    QTest::mouseClick(chart, Qt::LeftButton, {}, (point + QPointF(3, 2)).toPoint());
    application.processEvents();
    paint(*chart);
    const auto clickSelects = property("selectedFrequencyMHz").toDouble() == 14.25
        && property("zoomScale").toDouble() == zoomScale;
    // A drag from empty chart pans and selects nothing.
    const auto centre = property("viewCenter").toPointF();
    const QPoint empty(40, chart->height() - 40);
    QTest::mousePress(chart, Qt::LeftButton, {}, empty);
    QTest::mouseMove(chart, empty + QPoint(-30, -20));
    QTest::mouseRelease(chart, Qt::LeftButton, {}, empty + QPoint(-30, -20));
    paint(*chart);
    const auto panned = property("viewCenter").toPointF() != centre
        && property("selectedFrequencyMHz").toDouble() == 14.25;
    // Fit fits, and again shows the whole chart; a double-click does the same.
    fit->click();
    paint(*chart);
    const auto fitFits = property("viewFitted").toBool() && property("zoomScale").toDouble() == bandScale;
    fit->click();
    paint(*chart);
    const auto fitWhole = property("zoomScale").toDouble() == 1.0;
    QTest::mouseDClick(chart, Qt::LeftButton, {}, empty);
    paint(*chart);
    const auto doubleFits = property("viewFitted").toBool() && property("zoomScale").toDouble() == bandScale;
    QTest::mouseDClick(chart, Qt::LeftButton, {}, empty);
    paint(*chart);
    const auto doubleWhole = property("zoomScale").toDouble() == 1.0;
    // A change of range fits again.
    wheel(chart->property("chartCentre").toPointF(), 480);
    pick(QStringLiteral("All"));
    const auto resetOnFilter = property("viewFitted").toBool()
        && property("zoomScale").toDouble() == allScale && property("gridLabelCount").toInt() > 0;

    // Custom… asks for a range, starting from the one shown; Cancel keeps the one shown.
    QObject answering;
    std::pair<double, double> offeredRange{-1.0, -1.0};
    const std::function<void(double, double, bool, int)> answer
        = [&](double start, double stop, bool accept, int tries) {
              QTimer::singleShot(30, &answering, [&, start, stop, accept, tries] {
                  auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
                  if (dialog == nullptr || dialog->objectName() != QStringLiteral("smithCustomRange")) {
                      if (tries > 0) answer(start, stop, accept, tries - 1);
                      return;
                  }
                  offeredRange = {
                      dialog->findChild<QDoubleSpinBox*>(QStringLiteral("smithRangeStart"))->value(),
                      dialog->findChild<QDoubleSpinBox*>(QStringLiteral("smithRangeStop"))->value()};
                  dialog->findChild<QDoubleSpinBox*>(QStringLiteral("smithRangeStart"))->setValue(start);
                  dialog->findChild<QDoubleSpinBox*>(QStringLiteral("smithRangeStop"))->setValue(stop);
                  if (accept) dialog->accept();
                  else dialog->reject();
              });
          };
    // From 20 m, zoomed in: the dialog starts at 20 m, and Cancel goes back to 20 m at the
    // same zoom. Picking the band shown again keeps the zoom too.
    pick(QStringLiteral("20 m"));
    wheel(chart->property("chartCentre").toPointF(), 240);
    const auto bandZoom = property("zoomScale").toDouble();
    const auto bandCentre = property("viewCenter").toPointF();
    answer(7.0, 7.3, false, 30);
    pick(QStringLiteral("choose"));
    const auto startsFromShown = offeredRange == std::pair{14.0, 14.35};
    const auto cancelKeepsZoom = range->currentText() == QStringLiteral("20 m")
        && property("pointCount").toInt() == 2 && property("zoomScale").toDouble() == bandZoom
        && property("viewCenter").toPointF() == bandCentre && !property("viewFitted").toBool();
    pick(QStringLiteral("20 m"));
    const auto sameKeepsZoom = property("zoomScale").toDouble() == bandZoom
        && property("viewCenter").toPointF() == bandCentre;
    pick(QStringLiteral("All"));
    answer(7.0, 7.3, false, 30);
    pick(QStringLiteral("choose"));
    const auto cancelKept = range->currentText() == QStringLiteral("All")
        && property("pointCount").toInt() == total;
    answer(7.0, 7.3, true, 30);
    pick(QStringLiteral("choose"));
    const auto custom = range->currentText() == QString::fromUtf8("7.000–7.300 MHz")
        && property("pointCount").toInt() == 2 && property("viewFitted").toBool();

    // The export status names the range, and the CSV holds only its rows.
    const auto csvPath = folder.filePath(QStringLiteral("smith.csv"));
    QTimer::singleShot(50, &answering, [&csvPath] {
        if (auto* dialog = qobject_cast<QFileDialog*>(QApplication::activeModalWidget())) {
            // Typed, as its folder may not be listed yet.
            if (auto* name = dialog->findChild<QLineEdit*>(QStringLiteral("fileNameEdit")))
                name->setText(csvPath);
            QMetaObject::invokeMethod(dialog, &QDialog::accept, Qt::QueuedConnection);
        }
    });
    results.fullView()->findChild<QAction*>(QStringLiteral("smithExportData"))->trigger();
    QFile csv(csvPath);
    const auto rows = csv.open(QIODevice::ReadOnly | QIODevice::Text)
        ? QString::fromUtf8(csv.readAll()).trimmed().split(QLatin1Char('\n')).size() : 0;
    const auto exported = rows == 3
        && status == QString::fromUtf8("Exported 7.000–7.300 MHz only.");

    // Remembered per model for the session: another model starts at All, and this one's
    // range comes back with its results. As in the main window, the results go first.
    results.clear();
    results.openModel(otherPath);
    results.setResults(necwb::ui::ResultData::make(wide), QStringLiteral("other"), {});
    application.processEvents();
    paint(*chart);
    const auto otherAll = range->currentText() == QStringLiteral("All")
        && property("pointCount").toInt() == total && property("zoomScale").toDouble() == 1.0;
    pick(QStringLiteral("20 m"));
    results.clear();
    results.openModel(modelPath);
    results.setResults(necwb::ui::ResultData::make(wide), QStringLiteral("wide"), {});
    application.processEvents();
    paint(*chart);
    const auto remembered = range->currentText() == QString::fromUtf8("7.000–7.300 MHz")
        && property("pointCount").toInt() == 2;
    results.clear();
    results.openModel(otherPath);
    application.processEvents();
    const auto otherRemembered = range->currentText() == QStringLiteral("All");
    results.setResults(necwb::ui::ResultData::make(wide), QStringLiteral("other"), {});
    application.processEvents();
    paint(*chart);
    const auto bandBack = range->currentText() == QStringLiteral("20 m")
        && property("pointCount").toInt() == 2 && property("viewFitted").toBool();

    const std::array checks{std::pair{"bands offered", bandsOffered},
        std::pair{"whole shown", wholeShown}, std::pair{"band filters", filtered},
        std::pair{"fitted on filter", fittedOnFilter}, std::pair{"At: outside range", outside},
        std::pair{"lone point in band", lone}, std::pair{"wheel zooms", zoomed},
        std::pair{"click selects zoomed", clickSelects}, std::pair{"drag pans", panned},
        std::pair{"Fit fits", fitFits}, std::pair{"Fit again whole", fitWhole},
        std::pair{"double-click fits", doubleFits}, std::pair{"double-click whole", doubleWhole},
        std::pair{"filter resets zoom", resetOnFilter},
        std::pair{"custom starts from shown", startsFromShown},
        std::pair{"cancel keeps band and zoom", cancelKeepsZoom},
        std::pair{"same band keeps zoom", sameKeepsZoom}, std::pair{"custom cancelled", cancelKept},
        std::pair{"custom range", custom}, std::pair{"export names range", exported},
        std::pair{"other model all", otherAll}, std::pair{"range remembered", remembered},
        std::pair{"other model's range waits", otherRemembered},
        std::pair{"band back with results", bandBack}};
    for (const auto& [name, passed] : checks) {
        if (passed) continue;
        std::fprintf(stderr, "Smith range and zoom %s failed: points %d scale %g range \"%s\" "
                             "status \"%s\" readout \"%s\"\n",
            name, property("pointCount").toInt(), property("zoomScale").toDouble(),
            qUtf8Printable(range->currentText()), qUtf8Printable(status),
            qUtf8Printable(property("readout").toString()));
        return NECWB_SMOKE_FAILURE("Smith chart range and zoom");
    }
    return 0;
}

// A measured .s1p file: drawn whole on the Smith chart and as SWR within the model's
// frequencies on both SWR plots, following At:, remembered for its model and removable;
// saving another model over that path forgets it.
auto measuredFile(QApplication& application) -> int
{
    const auto key = QStringLiteral("results/measuredFiles");
    QSettings{}.remove(key);
    const auto cleanup = qScopeGuard([&key] { QSettings{}.remove(key); });
    const auto rememberedFor = [&key](const QString& model) {
        return QSettings{}.value(key).toMap().value(model).toString();
    };
    QTemporaryDir folder;
    const auto write = [&folder](const char* name, const char* text) {
        const auto path = folder.filePath(QString::fromUtf8(name));
        QFile file(path);
        if (file.open(QIODevice::WriteOnly | QIODevice::Text)) file.write(text);
        return path;
    };
    // Measured against 75 Ω, so Γ 0 there is SWR 1.5 on the chart's 50 Ω; it reaches past
    // the model's 14.0–14.2 MHz on both sides.
    const auto measuredPath = write("dipole.s1p", "! analyzer export\n# MHz S RI R 75\n"
        "13.9 0.1 0\n14.0 0.05 0\n14.05 0 0.02\n14.11 0 0\n14.15 0.02 0\n14.2 0.05 0.05\n"
        "14.3 0.1 0.1\n");
    const auto impedancePath = write("dipole-z.s1p", "# MHz Z RI R 50\n14.1 50 0\n");
    const auto onePath = write("one.s1p", "# MHz S RI R 50\n14.1 0.2 0\n");
    // Lines ended by CR alone, as some analyzers save them.
    const auto crPath = write("cr.s1p", "# MHz S RI R 50\r14.1 0.2 0\r14.2 0.1 0\r");
    const auto modelPath = folder.filePath(QStringLiteral("dipole.nec"));
    const auto paint = [](QWidget& widget) {
        QImage image(widget.size(), QImage::Format_ARGB32_Premultiplied);
        QPainter painter(&image);
        widget.render(&painter);
    };

    QWidget host;
    necwb::ui::ResultsController results(&host);
    QString status;
    results.setStatusCallback([&status](const QString& message) { status = message; });
    auto* layout = new QHBoxLayout(&host);
    layout->addWidget(results.fullView(), 1);
    layout->addWidget(results.column());
    host.resize(1100, 800);
    host.show();
    results.openModel(modelPath);
    results.setResults(necwb::ui::ResultData::make(sampleResult()), QStringLiteral("measured"), {});
    results.setFrequency(14.1);
    results.showView(necwb::ui::ResultView::SmithChart);
    application.processEvents();
    auto* chart = results.fullView()->findChild<QWidget*>(QStringLiteral("smithChart"));
    auto* remove = results.fullView()->findChild<QAction*>(QStringLiteral("smithRemoveMeasured"));
    auto* thumbnail = results.column()->findChild<QWidget*>(QStringLiteral("swrSweepPlot"));
    if (chart == nullptr || remove == nullptr || thumbnail == nullptr
        || results.fullView()->findChild<QAction*>(QStringLiteral("smithLoadMeasured")) == nullptr)
        return NECWB_SMOKE_FAILURE("measured file controls");
    const auto property = [chart](const char* name) { return chart->property(name); };

    const auto error = results.loadMeasured(measuredPath);
    paint(*chart);
    const auto drawnWhole = error.isEmpty() && property("measuredPointCount").toInt() == 7
        && property("traceCount").toInt() == 1
        && property("legendLabels").toStringList().contains(QStringLiteral("dipole.s1p"))
        && status.contains(QStringLiteral("dipole.s1p")) && remove->isEnabled();
    // At 14.1 MHz the nearest measured point is 14.11 MHz: the readout has both values, and
    // says how far the sample is from At:.
    const auto followsAt = std::abs(property("measuredMarkerFrequencyMHz").toDouble() - 14.11) < 1e-9
        && property("readout").toString().contains(
            QStringLiteral("dipole.s1p · measured 14.110 MHz · Δ −10 kHz"))
        && property("readout").toString().contains(QStringLiteral("SWR 1.50"))
        && property("readout").toString().contains(QStringLiteral("SWR 1.00"));
    results.setFrequency(14.2);
    paint(*chart);
    const auto markerMoved = std::abs(property("measuredMarkerFrequencyMHz").toDouble() - 14.2) < 1e-9;
    // The SWR plots, thumbnail and full view, show the five points within 14.0–14.2 MHz.
    const auto thumbnailSwr = thumbnail->property("measuredPointCount").toInt() == 5;
    results.showView(necwb::ui::ResultView::Swr);
    application.processEvents();
    auto* fullSwr = results.fullView()->findChild<QWidget*>(QStringLiteral("swrSweepPlot"));
    const auto fullSwrShown = fullSwr != nullptr && fullSwr->property("measuredPointCount").toInt() == 5;
    // Remembered for the model: opening it again reloads the file quietly.
    auto reloaded = false;
    {
        QWidget otherHost;
        necwb::ui::ResultsController again(&otherHost);
        again.openModel(modelPath);
        reloaded = rememberedFor(modelPath) == measuredPath && again.measured()
            && again.measured()->path == measuredPath;
    }
    // A Z-parameter file is refused with the reason, and the shown file stays.
    const auto refusal = results.loadMeasured(impedancePath);
    const auto refused = refusal.contains(QStringLiteral("Z-parameters")) && results.measured()
        && results.measured()->path == measuredPath;
    const auto crError = results.loadMeasured(crPath);
    const auto crRead = crError.isEmpty() && results.measured()
        && results.measured()->points.size() == 2;
    // A file of one point gets a marker of its own.
    results.showView(necwb::ui::ResultView::SmithChart);
    application.processEvents();
    results.loadMeasured(onePath);
    paint(*chart);
    const auto lonePoint = property("measuredPointCount").toInt() == 1
        && property("loneMeasuredMarkerCount").toInt() == 1;
    // ✕ removes it from every view and forgets it for the model.
    remove->trigger();
    application.processEvents();
    paint(*chart);
    const auto removed = !results.measured() && property("measuredPointCount").toInt() == 0
        && thumbnail->property("measuredPointCount").toInt() == 0 && !remove->isEnabled()
        && rememberedFor(modelPath).isEmpty();
    // A remembered file that has gone is forgotten, with one status line.
    results.loadMeasured(measuredPath);
    QFile::remove(measuredPath);
    status.clear();
    results.openModel(modelPath);
    const auto goneForgotten = !results.measured() && rememberedFor(modelPath).isEmpty()
        && status.contains(QStringLiteral("Forgot the measured file dipole.s1p"));
    // An unsaved model keeps its file for the session; saving it remembers the file.
    results.openModel({});
    results.loadMeasured(onePath);
    const auto sessionOnly = results.measured() && QSettings{}.value(key).toMap().isEmpty();
    results.modelSavedAs(modelPath);
    const auto savedRemembers = rememberedFor(modelPath) == onePath;
    // Another model without a file saved over that path takes the association away: opening
    // the path again shows no measured trace.
    results.openModel(folder.filePath(QStringLiteral("other.nec")));
    results.modelSavedAs(modelPath);
    auto overwriteForgets = false;
    {
        QWidget otherHost;
        necwb::ui::ResultsController again(&otherHost);
        again.openModel(modelPath);
        overwriteForgets = !results.measured() && !again.measured() && rememberedFor(modelPath).isEmpty();
    }

    const std::array checks{std::pair{"drawn whole", drawnWhole}, std::pair{"follows At:", followsAt},
        std::pair{"marker moved", markerMoved}, std::pair{"thumbnail SWR", thumbnailSwr},
        std::pair{"full SWR", fullSwrShown}, std::pair{"reloaded", reloaded},
        std::pair{"refused", refused}, std::pair{"CR line endings", crRead},
        std::pair{"lone point", lonePoint},
        std::pair{"removed", removed}, std::pair{"gone forgotten", goneForgotten},
        std::pair{"session only", sessionOnly}, std::pair{"saved remembers", savedRemembers},
        std::pair{"overwrite forgets", overwriteForgets}};
    for (const auto& [name, passed] : checks) {
        if (passed) continue;
        std::fprintf(stderr, "measured file %s failed: readout \"%s\" status \"%s\" error \"%s\"\n",
            name, qUtf8Printable(property("readout").toString()), qUtf8Printable(status),
            qUtf8Printable(error + refusal));
        return NECWB_SMOKE_FAILURE("measured file");
    }
    return 0;
}

// Tuning the feed system, at each plane shown and each place a measured file was measured: a
// file shown at the plane it was measured at stays where it is, and one shown at the other
// plane goes through the current chain; the historical overlay is the old antenna, so it
// stays as solved at the feedpoint and goes through the current chain at the radio. A lossless
// 4:1 balun is tuned to 9:1; the file is a flat 50 Ω, the model 50 Ω and the overlay 100 Ω at
// 14.1 MHz, so every SWR is worked out by hand.
auto feedPlanesTuning(QApplication& application) -> int
{
    using necwb::analysis::ReferencePlane;
    const auto filesKey = QStringLiteral("results/measuredFiles");
    const auto atRadioKey = QStringLiteral("results/measuredAtRadio");
    const auto cleanup = qScopeGuard([&] {
        QSettings{}.remove(filesKey);
        QSettings{}.remove(atRadioKey);
    });
    QTemporaryDir folder;
    const auto measuredPath = folder.filePath(QStringLiteral("flat.s1p"));
    {
        QFile file(measuredPath);
        if (file.open(QIODevice::WriteOnly)) file.write("# MHz S RI R 50\n14.0 0 0\n14.1 0 0\n14.2 0 0\n");
    }
    QWidget host;
    necwb::ui::ResultsController results(&host);
    auto* layout = new QHBoxLayout(&host);
    layout->addWidget(results.fullView(), 1);
    layout->addWidget(results.column());
    host.resize(1100, 800);
    host.show();
    results.openModel(folder.filePath(QStringLiteral("dipole.nec")));
    results.setResults(necwb::ui::ResultData::make(sampleResult()), QStringLiteral("feed"), {});
    auto historical = sampleResult();
    for (auto& point : historical.feedpoints) point.impedance *= 2.0;
    results.setReference(necwb::ui::ResultData::make(historical), QStringLiteral("old"), {});
    results.setReferenceVisible(true);
    results.setFrequency(14.1);
    results.showView(necwb::ui::ResultView::SmithChart);
    application.processEvents();
    if (!results.loadMeasured(measuredPath).isEmpty()) return NECWB_SMOKE_FAILURE("measured file");
    auto* chart = results.fullView()->findChild<QWidget*>(QStringLiteral("smithChart"));
    auto* plane = results.fullView()->findChild<QComboBox*>(QStringLiteral("smithPlane"));
    auto* atRadio = results.fullView()->findChild<QAction*>(QStringLiteral("smithMeasuredAtRadio"));
    auto* atFeedpoint = results.fullView()->findChild<QAction*>(QStringLiteral("smithMeasuredAtFeedpoint"));
    if (chart == nullptr || plane == nullptr || atRadio == nullptr || atFeedpoint == nullptr)
        return NECWB_SMOKE_FAILURE("Smith chart plane controls");
    // The SWR in the readout entry whose first line starts with this label.
    const auto swrOf = [&](const QString& label) {
        QImage image(chart->size(), QImage::Format_ARGB32_Premultiplied);
        QPainter painter(&image);
        chart->render(&painter);
        const auto lines = chart->property("readout").toString().split(QLatin1Char('\n'));
        auto found = false;
        for (const auto& line : lines) {
            if (line.startsWith(label + QStringLiteral(" · ")) || (label.isEmpty() && line.endsWith(QStringLiteral("MHz"))
                    && !line.contains(QStringLiteral(" · "))))
                found = true;
            else if (found && line.startsWith(QStringLiteral("SWR ")))
                return line.section(QLatin1Char(' '), 1, 1);
        }
        return QString{};
    };
    const auto tune = [&](double ratio) {
        necwb::model::FeedChain chain;
        chain.match = {necwb::model::makeBalun(ratio)};
        results.setFeedChain(chain);
        application.processEvents();
    };

    struct Case {
        ReferencePlane shown;
        ReferencePlane measuredAt;
        // Measured, model and overlay SWR with the 4:1, then with the 9:1.
        std::array<const char*, 3> before;
        std::array<const char*, 3> after;
    };
    const std::array cases{
        Case{ReferencePlane::Feedpoint, ReferencePlane::Feedpoint, {"1.00", "1.00", "2.00"},
            {"1.00", "1.00", "2.00"}},
        Case{ReferencePlane::Radio, ReferencePlane::Radio, {"1.00", "4.00", "2.00"},
            {"1.00", "9.00", "4.50"}},
        Case{ReferencePlane::Feedpoint, ReferencePlane::Radio, {"4.00", "1.00", "2.00"},
            {"9.00", "1.00", "2.00"}},
        Case{ReferencePlane::Radio, ReferencePlane::Feedpoint, {"4.00", "4.00", "2.00"},
            {"9.00", "9.00", "4.50"}},
    };
    const auto planeName = [](ReferencePlane plane) {
        return plane == ReferencePlane::Radio ? "radio" : "feedpoint";
    };
    for (const auto& test : cases) {
        tune(4.0);
        const auto index = test.shown == ReferencePlane::Radio ? 1 : 0;
        plane->setCurrentIndex(index);
        Q_EMIT plane->activated(index);
        (test.measuredAt == ReferencePlane::Radio ? atRadio : atFeedpoint)->trigger();
        application.processEvents();
        for (const auto& [expected, when] : {std::pair{test.before, "before"}, std::pair{test.after, "after"}}) {
            if (when == std::string_view("after")) tune(9.0);
            const std::array found{swrOf(QStringLiteral("flat.s1p")), swrOf({}),
                swrOf(QStringLiteral("Compared old"))};
            for (std::size_t index = 0; index < found.size(); ++index) {
                if (found[index] == QString::fromLatin1(expected[index])) continue;
                std::fprintf(stderr, "feed planes tuning: shown at %s, measured at %s, %s tuning: %s "
                                     "SWR %s, expected %s\nreadout:\n%s\n",
                    planeName(test.shown), planeName(test.measuredAt), when,
                    std::array{"measured", "model", "overlay"}[index], qUtf8Printable(found[index]),
                    expected[index], qUtf8Printable(chart->property("readout").toString()));
                return NECWB_SMOKE_FAILURE("feed planes tuning");
            }
        }
    }
    return 0;
}

// A feed chain shows the impedance at the radio: the plane combos on the Smith chart and the SWR
// plots, the strip's SWR at the radio, the chain's loss in the readout, and a measured file
// moved to the plane shown from where it was measured, remembered with it.
auto feedSystemPlanes(QApplication& application) -> int
{
    const auto atRadioKey = QStringLiteral("results/measuredAtRadio");
    const auto filesKey = QStringLiteral("results/measuredFiles");
    QSettings{}.remove(atRadioKey);
    QSettings{}.remove(filesKey);
    const auto cleanup = qScopeGuard([&] {
        QSettings{}.remove(atRadioKey);
        QSettings{}.remove(filesKey);
    });
    QTemporaryDir folder;
    // Γ 0 against 75 Ω at 14.1 MHz: 75 Ω.
    const auto measuredPath = folder.filePath(QStringLiteral("radio.s1p"));
    {
        QFile file(measuredPath);
        if (file.open(QIODevice::WriteOnly | QIODevice::Text))
            file.write("# MHz S RI R 75\n14.0 0.1 0\n14.1 0 0\n14.2 0.1 0\n");
    }
    const auto modelPath = folder.filePath(QStringLiteral("dipole.nec"));
    const auto paint = [](QWidget& widget) {
        QImage image(widget.size(), QImage::Format_ARGB32_Premultiplied);
        QPainter painter(&image);
        widget.render(&painter);
    };

    QWidget host;
    necwb::ui::ResultsController results(&host);
    auto* layout = new QHBoxLayout(&host);
    layout->addWidget(results.fullView(), 1);
    layout->addWidget(results.column());
    host.resize(1100, 800);
    host.show();
    results.openModel(modelPath);
    // 50 Ω at 14.1 MHz, so a 4:1 balun gives 12.5 Ω at the radio: SWR 4.
    results.setResults(necwb::ui::ResultData::make(sampleResult()), QStringLiteral("feed"), {});
    results.setFrequency(14.1);
    results.showView(necwb::ui::ResultView::SmithChart);
    application.processEvents();
    auto* chart = results.fullView()->findChild<QWidget*>(QStringLiteral("smithChart"));
    auto* plane = results.fullView()->findChild<QComboBox*>(QStringLiteral("smithPlane"));
    auto* measuredAt = results.fullView()->findChild<QAction*>(QStringLiteral("smithMeasuredAtRadio"));
    auto* swr = results.column()->findChild<QLabel*>(QStringLiteral("resultsSwr"));
    // The SWR row: the end shown, and beside it the other end.
    auto* swrOther = results.column()->findChild<QLabel*>(QStringLiteral("resultsSwrOther"));
    auto* thumbnail = results.column()->findChild<QWidget*>(QStringLiteral("swrSweepPlot"));
    if (chart == nullptr || plane == nullptr || measuredAt == nullptr || swr == nullptr
        || thumbnail == nullptr)
        return NECWB_SMOKE_FAILURE("feed system controls");
    const auto property = [chart](const char* name) { return chart->property(name).toString(); };
    const auto swrText = [swr, swrOther] { return swr->text() + QStringLiteral(" · ") + swrOther->text(); };

    paint(*chart);
    const auto noChain = plane->isHidden() && !measuredAt->isEnabled()
        && !swrText().contains(QStringLiteral("radio"))
        && !property("readout").contains(QStringLiteral("Chain loss"));

    necwb::model::FeedChain chain;
    chain.match = {necwb::model::makeBalun(4.0)};
    results.setFeedChain(chain);
    application.processEvents();
    paint(*chart);
    const auto chainShown = plane->isVisible() && !measuredAt->isEnabled()
        && swrText().contains(QStringLiteral("radio 4"))
        && property("readout").contains(QStringLiteral("Chain loss 0.00 dB"))
        && property("readout").contains(QStringLiteral("SWR 1.00"))
        && !property("title").contains(QStringLiteral("at radio"));

    plane->setCurrentIndex(1);
    Q_EMIT plane->activated(1);
    application.processEvents();
    paint(*chart);
    const auto atRadio = property("title").contains(QStringLiteral("at radio"))
        && property("readout").contains(QStringLiteral("SWR 4.00"))
        && thumbnail->property("title").toString().contains(QStringLiteral("at radio"));
    // The SWR plots follow, and their own combo shows the same plane.
    results.showView(necwb::ui::ResultView::Swr);
    application.processEvents();
    auto* sweepPlane = results.fullView()->findChild<QComboBox*>(QStringLiteral("sweepPlane"));
    auto* fullSwr = results.fullView()->findChild<QWidget*>(QStringLiteral("swrSweepPlot"));
    const auto sweepFollows = sweepPlane != nullptr && sweepPlane->isVisible()
        && sweepPlane->currentIndex() == 1 && fullSwr != nullptr
        && fullSwr->property("title").toString().contains(QStringLiteral("at radio"));

    // A file measured at the radio: shown as it is at the radio, de-embedded to 300 Ω (SWR 6)
    // at the feedpoint; the choice is remembered for the model.
    results.showView(necwb::ui::ResultView::SmithChart);
    application.processEvents();
    results.loadMeasured(measuredPath);
    application.processEvents();
    measuredAt->trigger();
    application.processEvents();
    paint(*chart);
    const auto measuredAtRadio = measuredAt->isEnabled() && measuredAt->isChecked()
        && property("readout").contains(QStringLiteral("radio.s1p · measured 14.100 MHz"))
        && property("readout").contains(QStringLiteral("SWR 1.50"))
        && QSettings{}.value(atRadioKey).toMap().value(modelPath).toBool();
    plane->setCurrentIndex(0);
    Q_EMIT plane->activated(0);
    application.processEvents();
    paint(*chart);
    const auto deEmbedded = property("readout").contains(QStringLiteral("SWR 6.00"));
    auto remembered = false;
    {
        QWidget otherHost;
        necwb::ui::ResultsController again(&otherHost);
        again.openModel(modelPath);
        auto* otherAt = again.fullView()->findChild<QAction*>(QStringLiteral("smithMeasuredAtRadio"));
        again.setFeedChain(chain);
        again.showView(necwb::ui::ResultView::SmithChart);
        remembered = again.measured() && otherAt != nullptr && otherAt->isChecked();
    }
    // Without a chain both planes are the feedpoint: the controls go and the file shows as is.
    results.setFeedChain(std::nullopt);
    application.processEvents();
    paint(*chart);
    const auto chainRemoved = plane->isHidden() && !measuredAt->isEnabled()
        && !swrText().contains(QStringLiteral("radio"))
        && property("readout").contains(QStringLiteral("SWR 1.50"));

    const std::array checks{std::pair{"no chain", noChain}, std::pair{"chain shown", chainShown},
        std::pair{"at radio", atRadio}, std::pair{"sweep follows", sweepFollows},
        std::pair{"measured at radio", measuredAtRadio}, std::pair{"de-embedded", deEmbedded},
        std::pair{"remembered", remembered}, std::pair{"chain removed", chainRemoved}};
    for (const auto& [name, passed] : checks) {
        if (passed) continue;
        std::fprintf(stderr, "feed system %s failed: readout \"%s\" title \"%s\" swr \"%s\"\n",
            name, qUtf8Printable(property("readout")), qUtf8Printable(property("title")),
            qUtf8Printable(swrText()));
        return NECWB_SMOKE_FAILURE("feed system planes");
    }
    return 0;
}

// The Feed row opens the feed page; a choice writes the deck's CM NECWB lines as one Undo
// step, which the tree row names, and a raw edit of the lines shows on the page.
auto feedSystemPage(QApplication& application) -> int
{
    necwb::ui::MainWindow window;
    auto* deck = window.findChild<QPlainTextEdit*>(QStringLiteral("necSourceEditor"));
    auto* tree = window.findChild<QTreeWidget*>(QStringLiteral("modelTree"));
    QAction* check = nullptr;
    QAction* undo = nullptr;
    for (auto* action : window.findChildren<QAction*>()) {
        if (action->text() == QStringLiteral("&Check Model")) check = action;
        if (action->text().startsWith(QStringLiteral("&Undo"))) undo = action;
    }
    if (deck == nullptr || tree == nullptr || check == nullptr || undo == nullptr)
        return NECWB_SMOKE_FAILURE("feed page controls");
    window.show();
    const auto source = QStringLiteral("CM dipole\nCE\nGW 1 11 0 -5 10 0 5 10 .001\nGE 0\n"
                                       "EX 0 1 6 0 1 0\nFR 0 1 0 0 14.1 0\nEN\n");
    deck->setPlainText(source);
    check->trigger();
    application.processEvents();
    auto* feedRow = tree->findItems(QStringLiteral("Feed"), Qt::MatchExactly | Qt::MatchRecursive).value(0);
    if (feedRow == nullptr) return NECWB_SMOKE_FAILURE("feed row");
    const auto noneShown = feedRow->text(1) == QStringLiteral("none");
    tree->setCurrentItem(feedRow);
    application.processEvents();
    auto* page = window.findChild<QWidget*>(QStringLiteral("feedChainPage"));
    // The balun is a part of the network, added from + and edited in the part's fields.
    auto* addBalun = page ? page->findChild<QAction*>(QStringLiteral("matchAdd10")) : nullptr;
    auto* list = page ? page->findChild<QListWidget*>(QStringLiteral("matchList")) : nullptr;
    auto* ratio = page ? page->findChild<QDoubleSpinBox*>(QStringLiteral("matchValue")) : nullptr;
    auto* remove = page ? page->findChild<QToolButton*>(QStringLiteral("matchRemove")) : nullptr;
    auto* place = page ? page->findChild<QComboBox*>(QStringLiteral("matchPlace")) : nullptr;
    auto* line = page ? page->findChild<QComboBox*>(QStringLiteral("feedLine")) : nullptr;
    auto* length = page ? page->findChild<QDoubleSpinBox*>(QStringLiteral("feedLineLength")) : nullptr;
    if (addBalun == nullptr || list == nullptr || ratio == nullptr || remove == nullptr
        || place == nullptr || line == nullptr || length == nullptr)
        return NECWB_SMOKE_FAILURE("feed page fields");
    const auto pageShown = page->isVisible() && place->isHidden() && length->isHidden();

    const auto choose = [&application](QComboBox* box, const QString& text) {
        box->setCurrentIndex(box->findText(text));
        Q_EMIT box->activated(box->currentIndex());
        application.processEvents();
    };
    addBalun->trigger();
    application.processEvents();
    const auto balunWritten = deck->toPlainText().contains(
            QStringLiteral("CM dipole\nCM NECWB feed balun 4:1 at=feedpoint\nCE\n"))
        && place->isVisible() && feedRow->text(1) == QStringLiteral("4:1");
    choose(line, QStringLiteral("450-ladder"));
    length->setValue(20.0);
    Q_EMIT length->editingFinished();
    choose(place, QStringLiteral("Radio end"));
    application.processEvents();
    const auto chainWritten = deck->toPlainText().contains(
            QStringLiteral("CM NECWB feed balun 4:1 at=radio\nCM NECWB feed line 450-ladder "))
        && feedRow->text(1).startsWith(QStringLiteral("20 "))
        && feedRow->text(1).endsWith(QStringLiteral("450-ladder · 4:1"));
    // Each choice is one Undo step.
    undo->trigger();
    application.processEvents();
    const auto undone = deck->toPlainText().contains(QStringLiteral("feed balun 4:1 at=feedpoint"))
        && place->currentText() == QStringLiteral("Feedpoint end");
    // A raw edit of the lines shows on the page.
    auto text = deck->toPlainText();
    text.replace(QStringLiteral("balun 4:1"), QStringLiteral("balun 9:1"));
    deck->setPlainText(text);
    check->trigger();
    application.processEvents();
    const auto rawEditShown = selectPart(list, QStringLiteral("B1"))
        && list->currentItem()->text().contains(QStringLiteral("Balun 9:1"))
        && std::abs(ratio->value() - 9.0) < 1e-9
        && feedRow->text(1) == QStringLiteral("9:1 · 20 m 450-ladder");
    // Removing the balun and choosing no line removes the lines.
    remove->click();
    choose(line, QStringLiteral("None"));
    const auto removed = deck->toPlainText() == source && feedRow->text(1) == QStringLiteral("none");

    const std::array checks{std::pair{"none shown", noneShown}, std::pair{"page shown", pageShown},
        std::pair{"balun written", balunWritten}, std::pair{"chain written", chainWritten},
        std::pair{"undone", undone}, std::pair{"raw edit shown", rawEditShown},
        std::pair{"removed", removed}};
    for (const auto& [name, passed] : checks) {
        if (passed) continue;
        std::fprintf(stderr, "feed page %s failed: row \"%s\" deck:\n%s\n", name,
            qUtf8Printable(feedRow->text(1)), qUtf8Printable(deck->toPlainText()));
        return NECWB_SMOKE_FAILURE("feed system page");
    }
    return 0;
}

// The matching network on the Smith chart: the chain's path at At: part by part, a handle at
// the selected matching part's end only, and a drag that changes that part's value live and
// once more when it ends.
auto matchingPathAndDrag(QApplication& application) -> int
{
    QWidget host;
    necwb::ui::ResultsController results(&host);
    auto* layout = new QHBoxLayout(&host);
    layout->addWidget(results.fullView(), 1);
    layout->addWidget(results.column());
    host.resize(1100, 800);
    host.show();
    results.setResults(necwb::ui::ResultData::make(sampleResult()), QStringLiteral("match"), {});
    results.setFrequency(14.1);
    results.showView(necwb::ui::ResultView::SmithChart);
    application.processEvents();
    auto* chart = results.fullView()->findChild<QWidget*>(QStringLiteral("smithChart"));
    auto* swr = results.column()->findChild<QLabel*>(QStringLiteral("resultsSwr"));
    // The SWR row: the end shown, and beside it the other end.
    auto* swrOther = results.column()->findChild<QLabel*>(QStringLiteral("resultsSwrOther"));
    if (chart == nullptr || swr == nullptr) return NECWB_SMOKE_FAILURE("matching path controls");
    const auto paint = [&chart] {
        QImage image(chart->size(), QImage::Format_ARGB32_Premultiplied);
        QPainter painter(&image);
        chart->render(&painter);
    };
    const auto handles = [chart] { return chart->property("pathEnds").toList(); };

    // 50 Ω through a 4:1 transformer is 12.5 Ω; an L network takes it back to 50 Ω.
    using necwb::model::MatchKind;
    const auto omega = 2.0 * std::numbers::pi * 14.1e6;
    const auto q = std::sqrt(3.0);
    const auto part = [](MatchKind kind, double value) {
        necwb::model::MatchElement element;
        element.kind = kind;
        element.value = value;
        return element;
    };
    necwb::model::FeedChain chain;
    chain.match = {part(MatchKind::Transformer, 4.0), part(MatchKind::SeriesInductor, q * 12.5 / omega),
        part(MatchKind::ShuntCapacitor, q / 50.0 / omega)};
    using necwb::ui::ChainEditStage;
    std::vector<std::pair<necwb::model::FeedChain, ChainEditStage>> edits;
    results.setFeedChainEditedCallback([&](const necwb::model::FeedChain& edited, ChainEditStage stage) {
        edits.emplace_back(edited, stage);
        results.setFeedChain(edited);
    });
    results.setFeedChain(chain);
    application.processEvents();
    paint();
    const auto centre = chart->property("chartCentre").toPointF();
    const auto near = [](QPointF first, QPointF second) {
        return std::hypot(first.x() - second.x(), first.y() - second.y()) < 3.0;
    };
    const auto drawn = chart->property("pathPartCount").toInt() == 3 && handles().size() == 3
        && near(handles().value(2).toPointF(), centre)
        && (swr->text() + QStringLiteral(" · ") + swrOther->text()).contains(QStringLiteral("radio 1.00"));
    // No handle until a part is selected; then only its own.
    const auto noHandles = !chart->property("valueHandle").isValid();
    results.setFeedSelection(necwb::model::FeedSelection::part(chain.match[2].id));
    paint();
    const auto ownHandle = chart->property("valueHandle").toPointF() == handles().value(2).toPointF()
        && !chart->property("positionHandle").isValid();

    // Drag the shunt C's end a little: each move changes its value, and the release once more.
    const auto start = handles().value(2).toPointF().toPoint();
    QTest::mousePress(chart, Qt::LeftButton, {}, start);
    QTest::mouseMove(chart, start + QPoint(0, -20));
    application.processEvents();
    const auto moved = !edits.empty() && edits.back().second == ChainEditStage::Moving
        && edits.back().first.match[2].value != chain.match[2].value
        && edits.back().first.match[1] == chain.match[1];
    paint();
    const auto handleFollows = near(handles().value(2).toPointF(), start + QPointF(0, -20));
    QTest::mouseRelease(chart, Qt::LeftButton, {}, start + QPoint(0, -20));
    application.processEvents();
    const auto released = !edits.empty() && edits.back().second == ChainEditStage::Done
        && !(swr->text() + QStringLiteral(" · ") + swrOther->text()).contains(QStringLiteral("radio 1.00"));
    // Off the fed frequency's point, or without a chain, there is no path.
    results.setFeedChain(std::nullopt);
    application.processEvents();
    paint();
    const auto cleared = chart->property("pathPartCount").toInt() == 0 && handles().isEmpty();

    const std::array checks{std::pair{"drawn", drawn}, std::pair{"no handles", noHandles},
        std::pair{"own handle", ownHandle}, std::pair{"moved", moved},
        std::pair{"handle follows", handleFollows}, std::pair{"released", released},
        std::pair{"cleared", cleared}};
    for (const auto& [name, passed] : checks) {
        if (passed) continue;
        std::fprintf(stderr, "matching path %s failed: parts %d handles %d edits %zu swr \"%s\"\n",
            name, chart->property("pathPartCount").toInt(), static_cast<int>(handles().size()),
            edits.size(), qUtf8Printable((swr->text() + QStringLiteral(" · ") + swrOther->text())));
        return NECWB_SMOKE_FAILURE("matching path and drag");
    }
    return 0;
}

// A drag on the Smith chart goes through the Feed page as the main window wires it: a click on a
// handle, or a move shorter than the drag distance, changes nothing; Escape puts back the chain,
// an edit still waiting to be written and the deck's modified state; a drag writes one Undo
// step, and one that ends with nothing changed writes none.
auto matchingDragSafety(QApplication& application) -> int
{
    using necwb::model::MatchKind;
    using necwb::ui::ChainEditStage;
    QWidget host;
    necwb::ui::ResultsController results(&host);
    auto* layout = new QHBoxLayout(&host);
    layout->addWidget(results.fullView(), 1);
    layout->addWidget(results.column());
    host.resize(1100, 800);
    host.show();
    results.setResults(necwb::ui::ResultData::make(sampleResult()), QStringLiteral("match"), {});
    results.setFrequency(14.1);
    results.showView(necwb::ui::ResultView::SmithChart);
    application.processEvents();
    auto* chart = results.fullView()->findChild<QWidget*>(QStringLiteral("smithChart"));
    auto* swr = results.column()->findChild<QLabel*>(QStringLiteral("resultsSwr"));
    // The SWR row: the end shown, and beside it the other end.
    auto* swrOther = results.column()->findChild<QLabel*>(QStringLiteral("resultsSwrOther"));
    if (chart == nullptr || swr == nullptr) return NECWB_SMOKE_FAILURE("matching drag controls");
    const auto paint = [&chart] {
        QImage image(chart->size(), QImage::Format_ARGB32_Premultiplied);
        QPainter painter(&image);
        chart->render(&painter);
    };
    const auto handle = [&] {
        paint();
        return chart->property("pathEnds").toList().value(2).toPointF();
    };
    // Selects a part by clicking its label on the chart, as often as it takes where labels are
    // stacked; a part already selected is left so, as another click would go on to the next.
    const auto selectOnChart = [&](int index) {
        for (auto click = 0; click < 5; ++click) {
            paint();
            if (chart->property("pathSelectedParts").toList() == QVariantList{index}) return true;
            const auto at = chart->property("pathLabelPositions").toList().value(index).toPointF().toPoint();
            QTest::mouseClick(chart, Qt::LeftButton, {}, at);
            application.processEvents();
        }
        return false;
    };
    const auto near = [](QPointF first, QPointF second) {
        return std::hypot(first.x() - second.x(), first.y() - second.y()) < 1.0;
    };

    // The L network of the drag test, behind a lossless 1:1 balun whose loss is edited below.
    const auto omega = 2.0 * std::numbers::pi * 14.1e6;
    const auto q = std::sqrt(3.0);
    const auto part = [](MatchKind kind, double value) {
        necwb::model::MatchElement element;
        element.kind = kind;
        element.value = value;
        return element;
    };
    necwb::model::FeedChain chain;
    // The balun last at the feedpoint end, as its feed line puts it.
    chain.match = {part(MatchKind::Transformer, 4.0), part(MatchKind::SeriesInductor, q * 12.5 / omega),
        part(MatchKind::ShuntCapacitor, q / 50.0 / omega), necwb::model::makeBalun(1.0)};

    // Wired as in the main window; each commit is one Undo step there.
    QTextDocument deck;
    necwb::ui::FeedChainEditor editor(&deck);
    necwb::model::ModelSetup setup;
    setup.feedChain = chain;
    auto commits = 0;
    // The deck's text, once a check below starts keeping it.
    std::string deckText;
    std::optional<necwb::model::FeedChain> previewed;
    editor.setPreviewCallback([&](std::optional<necwb::model::FeedChain> shown) {
        previewed = shown;
        results.previewFeedChain(std::move(shown));
    });
    editor.setCommitCallback([&](std::optional<necwb::model::FeedChain> written) {
        ++commits;
        if (!deckText.empty()) deckText = necwb::nec::withFeedChain(deckText, written);
        deck.setModified(true);
        setup.feedChain = std::move(written);
        editor.setData(setup);
    });
    results.setFeedChainEditedCallback([&](const necwb::model::FeedChain& edited, ChainEditStage stage) {
        editor.setEditedChain(edited, stage);
    });
    editor.setSelectionCallback([&](necwb::model::FeedSelection selection) {
        results.setFeedSelection(selection);
    });
    results.setFeedSelectedCallback([&](necwb::model::FeedSelection selection) { editor.select(selection); });
    editor.setData(setup);
    results.setFeedChain(chain);
    deck.setModified(false);
    application.processEvents();
    const auto origin = handle();
    const auto matched = (swr->text() + QStringLiteral(" · ") + swrOther->text());
    const auto threshold = QApplication::startDragDistance();
    const auto drag = [&](QPoint by) {
        selectOnChart(2);
        const auto start = handle().toPoint();
        QTest::mousePress(chart, Qt::LeftButton, {}, start);
        QTest::mouseMove(chart, start + by / 2);
        QTest::mouseMove(chart, start + by);
        application.processEvents();
        return start + by;
    };

    // A click a little off the shunt C's end, with nothing selected, shows no handle to press;
    // a click on its label selects it, here and on the Feed page, and changes nothing; then a
    // press on its handle that moves less than the drag distance.
    const auto click = origin.toPoint() + QPoint(4, 3);
    QTest::mousePress(chart, Qt::LeftButton, {}, click);
    QTest::mouseRelease(chart, Qt::LeftButton, {}, click);
    application.processEvents();
    paint();
    const auto noHandle = !chart->property("valueHandle").isValid();
    QTest::mouseClick(chart, Qt::LeftButton, {},
        chart->property("pathLabelPositions").toList().value(2).toPointF().toPoint());
    application.processEvents();
    paint();
    const auto clickSelected = noHandle && chart->property("pathSelectedParts").toList() == QVariantList{2}
        && editor.selection().kind == necwb::model::FeedSelection::Kind::Part
        && chart->property("valueHandle").toPointF() == origin;
    QTest::mousePress(chart, Qt::LeftButton, {}, origin.toPoint());
    QTest::mouseMove(chart, origin.toPoint() + QPoint(threshold / 2, 0));
    QTest::mouseRelease(chart, Qt::LeftButton, {}, origin.toPoint() + QPoint(threshold / 2, 0));
    application.processEvents();
    const auto clickUnchanged = clickSelected && commits == 0 && !deck.isModified()
        && near(handle(), origin) && (swr->text() + QStringLiteral(" · ") + swrOther->text()) == matched;

    // A drag, then Escape: back as it was, nothing written, and the release that follows does
    // nothing either.
    const auto released = drag(QPoint(0, -25));
    const auto dragging = !near(handle(), origin) && deck.isModified() && (swr->text() + QStringLiteral(" · ") + swrOther->text()) != matched;
    QTest::keyClick(chart, Qt::Key_Escape);
    application.processEvents();
    const auto restored = near(handle(), origin) && (swr->text() + QStringLiteral(" · ") + swrOther->text()) == matched && !deck.isModified()
        && commits == 0;
    QTest::mouseRelease(chart, Qt::LeftButton, {}, released);
    application.processEvents();
    const auto releaseAfterEscape = commits == 0 && near(handle(), origin) && !deck.isModified();

    // A drag released writes one Undo step, however many steps it moved through.
    // Every part labelled by family in electrical order, the balun among them without a handle;
    // the drag cancelled above still selected the part it moved.
    paint();
    const auto labelled = chart->property("pathLabels").toStringList()
            == QStringList{QStringLiteral("T1"), QStringLiteral("L2"), QStringLiteral("C3"), QStringLiteral("B4")}
        && chart->property("valueHandle").isValid()
        && chart->property("pathSelectedParts").toList() == QVariantList{2};
    QTest::mouseRelease(chart, Qt::LeftButton, {}, drag(QPoint(0, -25)));
    application.processEvents();
    const auto oneStep = commits == 1 && deck.isModified();
    // The part dragged is selected on the Feed page, and so emphasised on the chart.
    paint();
    const auto draggedSelected = editor.selection().kind == necwb::model::FeedSelection::Kind::Part
        && setup.feedChain && necwb::model::partIndex(*setup.feedChain, editor.selection().id)
        && setup.feedChain->match[*necwb::model::partIndex(*setup.feedChain, editor.selection().id)].kind
            == MatchKind::ShuntCapacitor
        && chart->property("pathSelectedParts").toList() == QVariantList{2};
    // Escape keeps changes that were unsaved before the drag unsaved.
    const auto unsavedEnd = drag(QPoint(0, 25));
    QTest::keyClick(chart, Qt::Key_Escape);
    QTest::mouseRelease(chart, Qt::LeftButton, {}, unsavedEnd);
    application.processEvents();
    const auto keptUnsaved = deck.isModified() && commits == 1;

    // An edit still waiting for editing to pause comes back with Escape and is written once.
    setup.feedChain = chain;
    editor.setData(setup);
    results.setFeedChain(chain);
    deck.setModified(false);
    application.processEvents();
    // The balun's loss is its own field on the Feed page's list; a drag selects the part it
    // moves, so the balun is selected again before each edit of its loss.
    auto* balunLoss = editor.findChild<QDoubleSpinBox*>(QStringLiteral("matchBalunLoss"));
    auto* network = editor.findChild<QListWidget*>(QStringLiteral("matchList"));
    if (balunLoss == nullptr || network == nullptr) return NECWB_SMOKE_FAILURE("feed balun loss field");
    const auto selectBalun = [&] { return selectPart(network, QStringLiteral("B4")); };
    if (!selectBalun()) return NECWB_SMOKE_FAILURE("feed balun row");
    paint();
    const auto balunEmphasised = chart->property("pathSelectedParts").toList() == QVariantList{3};
    balunLoss->setValue(0.5);
    application.processEvents();
    const auto pendingShown = (swr->text() + QStringLiteral(" · ") + swrOther->text());
    const auto pendingStart = handle();
    const auto pendingEnd = drag(QPoint(-25, 0));
    QTest::keyClick(chart, Qt::Key_Escape);
    QTest::mouseRelease(chart, Qt::LeftButton, {}, pendingEnd);
    application.processEvents();
    const auto pendingBack = (swr->text() + QStringLiteral(" · ") + swrOther->text()) == pendingShown && near(handle(), pendingStart)
        && deck.isModified() && commits == 1;
    // Had Escape gone back to the deck's chain, there would be nothing left to write.
    QTest::qWait(1000);
    const auto pendingWritten = commits == 2 && setup.feedChain
        && necwb::model::findBalun(*setup.feedChain)
        && necwb::model::findBalun(*setup.feedChain)->lossDb == 0.5;

    // A drag that ends with the chain it began with writes nothing and leaves the deck as it was.
    deck.setModified(false);
    auto nudged = *setup.feedChain;
    nudged.match[2].value *= 1.1;
    editor.setEditedChain(nudged, ChainEditStage::Moving);
    const auto nudgedModified = deck.isModified();
    editor.setEditedChain(*setup.feedChain, ChainEditStage::Done);
    const auto sameNoCommit = nudgedModified && commits == 2 && !deck.isModified();

    // Each check below starts from this chain, written and saved.
    const auto reset = [&](const necwb::model::FeedChain& start) {
        setup.feedChain = start;
        editor.setData(setup);
        results.setFeedChain(start);
        deck.setModified(false);
        application.processEvents();
        commits = 0;
    };

    // Pressed off the handle's centre, dragged away and back to the very press point, then
    // released: the part is as it was, exactly, and nothing is written; with lossy parts too.
    const auto roundTrip = [&](int index) {
        selectOnChart(index);
        paint();
        const auto at = chart->property("valueHandle").toPointF().toPoint() + QPoint(5, 4);
        QTest::mousePress(chart, Qt::LeftButton, {}, at);
        QTest::mouseMove(chart, at + QPoint(0, -15));
        QTest::mouseMove(chart, at + QPoint(-10, -30));
        application.processEvents();
        const auto changed = previewed && setup.feedChain && *previewed != *setup.feedChain;
        QTest::mouseMove(chart, at);
        QTest::mouseRelease(chart, Qt::LeftButton, {}, at);
        application.processEvents();
        return changed && commits == 0 && !deck.isModified() && previewed == setup.feedChain;
    };
    reset(chain);
    const auto idealBack = roundTrip(2) && roundTrip(1) && (swr->text() + QStringLiteral(" · ") + swrOther->text()) == matched;
    auto lossy = chain;
    lossy.match[1].q = 120.0;
    lossy.match[2].q = 400.0;
    reset(lossy);
    const auto lossyBack = roundTrip(2) && roundTrip(1) && setup.feedChain == lossy;
    // Just pressing the handle off its centre and moving a few pixels moves the part a few
    // pixels' worth, not to the pointer.
    reset(chain);
    selectOnChart(2);
    const auto offCentre = handle().toPoint() + QPoint(5, 4);
    QTest::mousePress(chart, Qt::LeftButton, {}, offCentre);
    QTest::mouseMove(chart, offCentre + QPoint(0, -2 * threshold));
    application.processEvents();
    // A shunt C's end moves on its conductance circle, so a little to the side of a straight
    // move; it no longer jumps the grip's offset to the pointer.
    const auto gripped = handle() - (origin + QPointF(0, -2 * threshold));
    const auto toPointer = handle() - QPointF(offCentre + QPoint(0, -2 * threshold));
    const auto keepsGrip = std::hypot(gripped.x(), gripped.y()) < 2.5
        && std::hypot(toPointer.x(), toPointer.y()) > 5.0;
    QTest::keyClick(chart, Qt::Key_Escape);
    QTest::mouseRelease(chart, Qt::LeftButton, {}, offCentre + QPoint(0, -2 * threshold));
    application.processEvents();

    // Saved during a drag, as Ctrl+S with the button held: the deck is saved without the drag,
    // which carries on; Escape then goes back to the saved deck, and a release writes one step.
    const auto save = [&] {
        editor.flush();
        deck.setModified(false);
    };
    reset(chain);
    auto end = drag(QPoint(0, -25));
    save();
    const auto savedWithoutDrag = commits == 0 && setup.feedChain == chain && !near(handle(), origin);
    QTest::mouseMove(chart, end + QPoint(0, -10));
    application.processEvents();
    QTest::keyClick(chart, Qt::Key_Escape);
    QTest::mouseRelease(chart, Qt::LeftButton, {}, end + QPoint(0, -10));
    application.processEvents();
    const auto saveThenEscape = savedWithoutDrag && commits == 0 && !deck.isModified()
        && near(handle(), origin) && previewed == chain;
    reset(chain);
    end = drag(QPoint(0, -25));
    save();
    QTest::mouseMove(chart, end + QPoint(0, -10));
    QTest::mouseRelease(chart, Qt::LeftButton, {}, end + QPoint(0, -10));
    application.processEvents();
    const auto saveThenRelease = commits == 1 && deck.isModified() && setup.feedChain != chain
        && previewed == setup.feedChain;
    // With an edit waiting, Save writes that edit, not the drag; Escape keeps it written.
    reset(chain);
    if (!selectBalun()) return NECWB_SMOKE_FAILURE("feed balun row");
    balunLoss->setValue(0.25);
    application.processEvents();
    end = drag(QPoint(0, -25));
    save();
    const auto savedBalun = [&] {
        auto saved = chain;
        necwb::model::findBalun(saved)->lossDb = 0.25;
        return saved.match;
    };
    const auto pendingSaved = commits == 1 && setup.feedChain
        && necwb::model::findBalun(*setup.feedChain)
        && necwb::model::findBalun(*setup.feedChain)->lossDb == 0.25
        && setup.feedChain->match == savedBalun();
    QTest::keyClick(chart, Qt::Key_Escape);
    QTest::mouseRelease(chart, Qt::LeftButton, {}, end);
    application.processEvents();
    QTest::qWait(1000);
    const auto pendingSaveEscape = pendingSaved && commits == 1 && !deck.isModified()
        && previewed == setup.feedChain;

    // A drag cut short without a release, as when the window loses the focus, is cancelled, and
    // Escape is no longer taken from the rest of the window.
    reset(chain);
    end = drag(QPoint(0, -25));
    QEvent deactivate(QEvent::WindowDeactivate);
    QApplication::sendEvent(&host, &deactivate);
    application.processEvents();
    const auto deactivated = commits == 0 && !deck.isModified() && near(handle(), origin);
    QTest::mouseRelease(chart, Qt::LeftButton, {}, end);
    QKeyEvent escape(QEvent::ShortcutOverride, Qt::Key_Escape, Qt::NoModifier);
    escape.ignore();
    QApplication::sendEvent(&host, &escape);
    const auto escapeFree = deactivated && !escape.isAccepted();
    // A move with the button no longer held means its release went elsewhere.
    reset(chain);
    end = drag(QPoint(0, -25));
    QMouseEvent stray(QEvent::MouseMove, QPointF(end + QPoint(0, -10)),
        chart->mapToGlobal(QPointF(end + QPoint(0, -10))), Qt::NoButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(chart, &stray);
    application.processEvents();
    const auto lostRelease = commits == 0 && !deck.isModified() && near(handle(), origin);
    QTest::mouseRelease(chart, Qt::LeftButton, {}, end);
    application.processEvents();

    // Values finer than the Feed page's boxes show: the chain and the deck keep them exactly,
    // through Escape, a drag back to the press, and an edit of another field.
    auto precise = chain;
    *necwb::model::findBalun(precise) = necwb::model::makeBalun(4.37123, 30.125);
    necwb::model::FeedLine custom;
    custom.type = necwb::model::CustomLineType;
    custom.lengthMeters = 7.0;
    custom.characteristicImpedanceOhms = 75.1234;
    custom.velocityFactor = 0.66667;
    custom.loss = {10.5, 1.234567};
    precise.line = custom;
    deckText = necwb::nec::withFeedChain("CM precise\nCE\nEN\n", precise);
    const auto deckBefore = deckText;
    // The chain as the deck says it, its parts to the digits written.
    const auto parsed = necwb::nec::readFeedChain(necwb::nec::NecParser{}.parse(deckText)).chain;
    const auto sameBalun = [](const necwb::model::FeedChain& first, const necwb::model::FeedChain& second) {
        const auto* a = necwb::model::findBalun(first);
        const auto* b = necwb::model::findBalun(second);
        return a && b && *a == *b;
    };
    const auto parsedExact = parsed && sameBalun(*parsed, precise) && parsed->line == precise.line;
    if (parsed) precise = *parsed;
    reset(precise);
    end = drag(QPoint(0, -25));
    QTest::keyClick(chart, Qt::Key_Escape);
    QTest::mouseRelease(chart, Qt::LeftButton, {}, end);
    application.processEvents();
    const auto preciseEscape = parsedExact && previewed == precise && commits == 0
        && !deck.isModified() && deckText == deckBefore;
    const auto preciseBack = roundTrip(2) && previewed == precise && deckText == deckBefore;
    // A drag released writes the part dragged; the balun and line lines stay as written.
    const auto changedLines = [&] {
        auto count = 0;
        std::istringstream before(deckBefore);
        std::istringstream after(deckText);
        std::string first;
        std::string second;
        while (std::getline(before, first) && std::getline(after, second)) count += first != second ? 1 : 0;
        return count;
    };
    QTest::mouseRelease(chart, Qt::LeftButton, {}, drag(QPoint(0, -25)));
    application.processEvents();
    const auto preciseDragged = commits == 1 && setup.feedChain && sameBalun(*setup.feedChain, precise)
        && setup.feedChain->line == precise.line && changedLines() == 1
        && deckText.find("loss=30.125dB") != std::string::npos;
    // Another field edited on the Feed page: only its line changes.
    reset(precise);
    deckText = deckBefore;
    auto* length = editor.findChild<QDoubleSpinBox*>(QStringLiteral("feedLineLength"));
    if (length == nullptr) return NECWB_SMOKE_FAILURE("feed line length field");
    length->setValue(length->value() + 1.0);
    editor.flush();
    const auto preciseEdit = commits == 1 && setup.feedChain && sameBalun(*setup.feedChain, precise)
        && setup.feedChain->match == precise.match
        && setup.feedChain->line->characteristicImpedanceOhms == custom.characteristicImpedanceOhms
        && setup.feedChain->line->velocityFactor == custom.velocityFactor
        && setup.feedChain->line->loss == custom.loss && changedLines() == 1
        && deckText.find("feed balun 4.37123:1 at=feedpoint loss=30.125dB") != std::string::npos;
    deckText.clear();

    const std::array checks{std::pair{"click changes nothing", clickUnchanged},
        std::pair{"exact chain back on Escape", preciseEscape},
        std::pair{"exact chain back at the press", preciseBack},
        std::pair{"exact values kept by a drag", preciseDragged},
        std::pair{"exact values kept by another edit", preciseEdit},
        std::pair{"back to the press point", idealBack}, std::pair{"lossy back", lossyBack},
        std::pair{"keeps its grip", keepsGrip}, std::pair{"save then Escape", saveThenEscape},
        std::pair{"save then release", saveThenRelease},
        std::pair{"pending saved then Escape", pendingSaveEscape},
        std::pair{"cancelled on deactivation", escapeFree},
        std::pair{"cancelled on a lost release", lostRelease},
        std::pair{"dragging", dragging}, std::pair{"Escape restores", restored},
        std::pair{"release after Escape", releaseAfterEscape}, std::pair{"one Undo step", oneStep},
        std::pair{"labelled by family", labelled}, std::pair{"selected balun emphasised", balunEmphasised}, std::pair{"dragged part selected", draggedSelected},
        std::pair{"unsaved changes kept", keptUnsaved}, std::pair{"pending edit back", pendingBack},
        std::pair{"pending edit written", pendingWritten},
        std::pair{"unchanged drag writes nothing", sameNoCommit}};
    auto failed = false;
    for (const auto& [name, passed] : checks) {
        if (passed) continue;
        std::fprintf(stderr, "matching drag safety %s failed\n", name);
        failed = true;
    }
    return failed ? NECWB_SMOKE_FAILURE("matching drag safety") : 0;
}

// PR D presentation: every part in its family's colour (light and dark sets, each at 3:1 or more
// on its background and apart from the trace colours), labels on 11 parts on a narrow chart, the
// path's ANT and RADIO ends and arrows, the network strip (one line, scrolling, hover, click and
// Left/Right selecting by id with the Feed page, collapsed and remembered, gone with no feed
// system), the swatch on each Feed page row, the selected part's readout line, the export
// caption, and no negative zero in the readout.
auto feedPresentation(QApplication& application) -> int
{
    using necwb::ui::PartFamily;
    QWidget host;
    necwb::ui::ResultsController results(&host);
    auto* layout = new QHBoxLayout(&host);
    layout->addWidget(results.fullView(), 1);
    host.resize(430, 640);
    host.show();
    results.setResults(necwb::ui::ResultData::make(sampleResult()), QStringLiteral("present"), {});
    results.setFrequency(14.1);
    results.showView(necwb::ui::ResultView::SmithChart);
    application.processEvents();
    auto* chart = results.fullView()->findChild<QWidget*>(QStringLiteral("smithChart"));
    auto* strip = results.fullView()->findChild<QWidget*>(QStringLiteral("smithNetworkStrip"));
    auto* toggle = results.fullView()->findChild<QToolButton*>(QStringLiteral("smithNetworkToggle"));
    if (chart == nullptr || strip == nullptr || toggle == nullptr)
        return NECWB_SMOKE_FAILURE("feed presentation widgets");
    const auto property = [&](const char* name) {
        QImage image(chart->size(), QImage::Format_ARGB32_Premultiplied);
        QPainter painter(&image);
        chart->render(&painter);
        return chart->property(name);
    };
    // No feed system: no strip and no toggle.
    const auto noneWithoutChain = !strip->isVisible() && !toggle->isVisible();

    const std::string original = "CM presentation\n"
                                 "CM NECWB feed line RG-213 length=66ft\n"
                                 "CM NECWB match feedpoint series-l 1uH\n"
                                 "CM NECWB match feedpoint balun 4:1\n"
                                 "CM NECWB match 5ft open-stub RG-213 length=2ft\n"
                                 "CM NECWB match 10ft shunt-c 100pF\n"
                                 "CM NECWB match 15ft short-stub RG-213 length=1ft\n"
                                 "CM NECWB match 20ft series-r 5ohm\n"
                                 "CM NECWB match 25ft line RG-213 length=3ft\n"
                                 "CM NECWB match 30ft shunt-l 0.5uH\n"
                                 "CM NECWB match 35ft shunt-r 1000ohm\n"
                                 "CM NECWB match radio transformer 2:1\n"
                                 "CM NECWB match radio series-c 200pF\n"
                                 "CE\nEN\n";
    QTextDocument deck;
    necwb::ui::FeedChainEditor editor(&deck);
    editor.setLengthUnit(necwb::model::LengthUnit::Foot);
    necwb::model::ModelSetup setup;
    setup.feedChain = necwb::nec::readFeedChain(necwb::nec::NecParser{}.parse(original)).chain;
    editor.setPreviewCallback([&](std::optional<necwb::model::FeedChain> shown) {
        results.previewFeedChain(std::move(shown));
    });
    editor.setSelectionCallback([&](necwb::model::FeedSelection selection) { results.setFeedSelection(selection); });
    results.setFeedSelectedCallback([&](necwb::model::FeedSelection selection) { editor.select(selection); });
    editor.setData(setup);
    editor.show();
    application.processEvents();
    if (!setup.feedChain || setup.feedChain->match.size() != 11)
        return NECWB_SMOKE_FAILURE("feed presentation setup");
    const auto chainNow = [&] { return *setup.feedChain; };

    // Eleven labels, all different, each part (and the main line's slices) in its family colour.
    const auto familyOf = [](const QString& label) {
        if (label.isEmpty()) return PartFamily::MainLine;
        if (label.startsWith(QStringLiteral("TL"))) return PartFamily::SeriesLine;
        if (label.startsWith(QStringLiteral("OS")) || label.startsWith(QStringLiteral("SS"))) return PartFamily::Stub;
        switch (label.front().toLatin1()) {
        case 'B':
        case 'T': return PartFamily::Transformer;
        case 'L': return PartFamily::Inductor;
        case 'C': return PartFamily::Capacitor;
        default: return PartFamily::Resistor;
        }
    };
    const auto coloured = [&](bool dark) {
        const auto labels = property("pathLabels").toStringList();
        const auto colors = property("pathColors").toList();
        if (labels.size() != colors.size() || labels.isEmpty()) return false;
        for (qsizetype index = 0; index < labels.size(); ++index) {
            if (colors[index].value<QColor>() != necwb::ui::familyColor(familyOf(labels[index]), dark))
                return false;
        }
        return true;
    };
    auto partLabels = property("pathLabels").toStringList();
    partLabels.removeAll(QString{});
    const auto unique = QSet<QString>(partLabels.begin(), partLabels.end()).size() == 11;
    auto labelSpots = property("pathLabelPositions").toList();
    labelSpots.removeAll(QVariant{});
    const auto lightColours = coloured(false);

    // Contrast and distance from the trace colours, for both sets.
    const auto luminance = [](const QColor& color) {
        const auto channel = [](double value) {
            return value <= 0.04045 ? value / 12.92 : std::pow((value + 0.055) / 1.055, 2.4);
        };
        return 0.2126 * channel(color.redF()) + 0.7152 * channel(color.greenF())
            + 0.0722 * channel(color.blueF());
    };
    const auto contrast = [&](const QColor& a, const QColor& b) {
        const auto first = luminance(a);
        const auto second = luminance(b);
        return (std::max(first, second) + 0.05) / (std::min(first, second) + 0.05);
    };
    const auto lab = [&](const QColor& color) {
        const auto channel = [](double value) {
            return value <= 0.04045 ? value / 12.92 : std::pow((value + 0.055) / 1.055, 2.4);
        };
        const auto r = channel(color.redF());
        const auto g = channel(color.greenF());
        const auto b = channel(color.blueF());
        const auto f = [](double t) { return t > 0.008856 ? std::cbrt(t) : 7.787 * t + 16.0 / 116.0; };
        const auto x = f((0.4124 * r + 0.3576 * g + 0.1805 * b) / 0.95047);
        const auto y = f(0.2126 * r + 0.7152 * g + 0.0722 * b);
        const auto z = f((0.0193 * r + 0.1192 * g + 0.9505 * b) / 1.08883);
        return std::array{116.0 * y - 16.0, 500.0 * (x - y), 200.0 * (y - z)};
    };
    const auto distance = [&](const QColor& a, const QColor& b) {
        const auto p = lab(a);
        const auto q = lab(b);
        return std::hypot(p[0] - q[0], p[1] - q[1], p[2] - q[2]);
    };
    // Every family at 4:1 or more on its background, and 25 or more (CIE76 ΔE) from every
    // other family and from the chart's own colours: the swept curve (its overlay and live
    // points share it) and the measured file. The series line shares the main line's colour,
    // dashed.
    auto palettesOk = true;
    const std::array families{PartFamily::MainLine, PartFamily::Transformer, PartFamily::Inductor,
        PartFamily::Capacitor, PartFamily::Resistor, PartFamily::Stub};
    for (const auto dark : {false, true}) {
        const auto base = dark ? QColor(42, 42, 42) : QColor(Qt::white);
        const std::array traces{necwb::ui::chartTraceColor(necwb::ui::ChartTrace::Model, dark),
            necwb::ui::chartTraceColor(necwb::ui::ChartTrace::Measured, dark)};
        for (std::size_t first = 0; first < families.size(); ++first) {
            const auto color = necwb::ui::familyColor(families[first], dark);
            if (contrast(color, base) < 4.0) palettesOk = false;
            for (const auto& trace : traces) {
                if (distance(color, trace) < 25.0) palettesOk = false;
            }
            for (auto second = first + 1; second < families.size(); ++second) {
                if (distance(color, necwb::ui::familyColor(families[second], dark)) < 25.0)
                    palettesOk = false;
            }
        }
        if (necwb::ui::familyColor(PartFamily::SeriesLine, dark) != necwb::ui::familyColor(PartFamily::MainLine, dark)
            || necwb::ui::familyPenStyle(PartFamily::SeriesLine) != Qt::DashLine)
            palettesOk = false;
        for (const auto& trace : traces) {
            if (contrast(trace, base) < 4.0) palettesOk = false;
        }
    }

    // ANT where the path starts, RADIO where it ends, an arrow on the parts.
    const auto starts = property("pathStarts").toList();
    const auto ends = property("pathEnds").toList();
    const auto endMarkers = property("antMarker").toPointF() == starts.value(0).toPointF()
        && property("radioMarker").toPointF() == ends.value(ends.size() - 1).toPointF()
        && property("pathArrowCount").toInt() > 0;

    // The strip: one line, scrolling on this narrow chart, ANT → … → RADIO.
    application.processEvents();
    auto chips = strip->findChildren<QAbstractButton*>(QStringLiteral("smithNetworkChip"));
    chips.removeIf([](QAbstractButton* chip) { return !chip->isVisibleTo(chip->parentWidget()); });
    std::ranges::sort(chips, {}, [](QAbstractButton* chip) { return chip->x(); });
    const auto oneLine = strip->isVisible() && toggle->isVisible() && chips.size() == 11
        && strip->height() <= chips.front()->sizeHint().height() + 2
        && strip->property("scrollable").toBool();
    const auto chipLabels = [&] {
        QStringList shown;
        for (auto* chip : chips) shown.push_back(chip->text().section(QLatin1Char(' '), 0, 0));
        return shown;
    };
    const auto stripOrder = chipLabels() == partLabels;
    const auto accessible = chips.value(3) && chips[3]->accessibleName().startsWith(QStringLiteral("C4, Shunt C 100 pF, at 10 ft"));

    // Hover a chip: its path is lit on the chart, and no longer once the pointer leaves.
    const auto pathOf = [&](const QString& label) {
        return static_cast<int>(property("pathLabels").toStringList().indexOf(label));
    };
    auto* c4 = chips.value(3);
    QEnterEvent enter(QPointF(4, 4), QPointF(4, 4), c4->mapToGlobal(QPointF(4, 4)));
    QApplication::sendEvent(c4, &enter);
    const auto lit = property("pathHighlightedParts").toList() == QVariantList{pathOf(QStringLiteral("C4"))};
    QEvent leave(QEvent::Leave);
    QApplication::sendEvent(c4, &leave);
    const auto unlit = property("pathHighlightedParts").toList().isEmpty();

    // Click it: selected on the chart and the Feed page, by id; the chip checked.
    QTest::mouseClick(c4, Qt::LeftButton);
    application.processEvents();
    const auto c4Id = chainNow().match[3].id;
    const auto clicked = editor.selection() == necwb::model::FeedSelection::part(c4Id)
        && property("pathSelectedParts").toList() == QVariantList{pathOf(QStringLiteral("C4"))}
        && c4->isChecked() && c4->font().bold();
    // The readout's line for it: what goes in, what comes out, its loss, and no negative zero.
    const auto readout = property("readout").toString();
    const auto partLine = readout.contains(QStringLiteral("C4 · ")) && readout.contains(QStringLiteral(" → "))
        && readout.contains(QStringLiteral(" · loss 0.00 dB"));
    const auto noNegativeZero = !readout.contains(QStringLiteral("-0.0"))
        && !readout.contains(QStringLiteral("− j0.0")) && !readout.contains(QStringLiteral("−0.0"));

    // Right goes to the next part and keeps it in view; the last chip is scrolled to.
    c4->setFocus();
    QTest::keyClick(c4, Qt::Key_Right);
    application.processEvents();
    const auto stepped = editor.selection() == necwb::model::FeedSelection::part(chainNow().match[4].id)
        && chips[4]->isChecked() && !c4->isChecked();
    QTest::mouseClick(chips.back(), Qt::LeftButton);
    application.processEvents();
    auto* scroll = strip->findChild<QScrollArea*>(QStringLiteral("smithNetworkScroll"));
    const auto lastRect = QRect(chips.back()->mapTo(scroll->viewport(), QPoint(0, 0)), chips.back()->size());
    const auto inView = scroll->viewport()->rect().contains(lastRect);

    // From the Feed page: the strip follows.
    editor.select(necwb::model::FeedSelection::part(chainNow().match[0].id));
    results.setFeedSelection(necwb::model::FeedSelection::part(chainNow().match[0].id));
    application.processEvents();
    const auto fromPage = chips[0]->isChecked() && !chips.back()->isChecked();
    // Escape on a chip clears the selection everywhere.
    chips[0]->setFocus();
    QTest::keyClick(chips[0], Qt::Key_Escape);
    application.processEvents();
    const auto escaped = editor.selection().kind == necwb::model::FeedSelection::Kind::None
        && property("pathSelectedParts").toList().isEmpty() && !chips[0]->isChecked();

    // The Feed page rows carry the same swatch as the chart's colour.
    auto* list = editor.findChild<QListWidget*>(QStringLiteral("matchList"));
    auto swatches = list != nullptr && list->count() > 11;
    for (auto row = 0; list && row < list->count(); ++row) {
        const auto* item = list->item(row);
        const auto text = item->text();
        const auto family = item->data(Qt::UserRole + 1);
        if (text.contains(QStringLiteral("ANTENNA")) || text.contains(QStringLiteral("RADIO"))) {
            swatches = swatches && !family.isValid();
            continue;
        }
        const auto expected = text.contains(QStringLiteral("┃")) ? PartFamily::MainLine
                                                                 : familyOf(text.trimmed().section(QLatin1Char(' '), 0, 0));
        swatches = swatches && !item->icon().isNull() && family.toInt() == static_cast<int>(expected);
    }

    // The exported image gains one caption line with the network.
    auto* view = static_cast<necwb::ui::SmithChartView*>(chart->parentWidget());
    const auto image = view->exportedImage();
    const auto captioned = image.height() / image.devicePixelRatio() > chart->height();

    // The dark set on a dark palette: the chart's and the strip's own, as an application style
    // sheet (the main window's) keeps a palette from passing down; then back.
    const auto light = chart->palette();
    QPalette dark = light;
    dark.setColor(QPalette::Base, QColor(42, 42, 42));
    dark.setColor(QPalette::Window, QColor(50, 50, 50));
    dark.setColor(QPalette::Text, QColor(230, 230, 230));
    dark.setColor(QPalette::WindowText, QColor(230, 230, 230));
    const auto stripLight = strip->palette();
    chart->setPalette(dark);
    strip->setPalette(dark);
    application.processEvents();
    const auto darkColours = coloured(true);
    const auto darkChips = std::ranges::all_of(chips, [](QAbstractButton* chip) {
        const auto image = chip->icon().pixmap(chip->iconSize()).toImage();
        if (image.isNull()) return false;
        // On a dash for the series line, whose middle is the gap between its two.
        const auto family = static_cast<PartFamily>(chip->property("family").toInt());
        const auto centre = image.pixelColor(
            family == PartFamily::SeriesLine ? image.width() / 4 : image.width() / 2, image.height() / 2);
        return centre.rgb() == necwb::ui::familyColor(static_cast<PartFamily>(chip->property("family").toInt()), true).rgb();
    });
    chart->setPalette(light);
    strip->setPalette(stripLight);
    application.processEvents();
    const auto lightAgain = coloured(false);
    // Collapsed: nothing under the chart, remembered; shown again on request.
    toggle->setChecked(false);
    application.processEvents();
    const auto collapsed = !strip->isVisible()
        && !QSettings{}.value(QStringLiteral("results/smithNetworkStrip"), true).toBool();
    toggle->setChecked(true);
    application.processEvents();
    const auto expanded = strip->isVisible()
        && QSettings{}.value(QStringLiteral("results/smithNetworkStrip"), false).toBool();
    // No feed system: gone, toggle included.
    results.previewFeedChain(std::nullopt);
    application.processEvents();
    const auto gone = !strip->isVisible() && !toggle->isVisible();

    auto failed = false;
    const auto check = [&failed](const char* name, bool passed) {
        if (passed) return;
        std::fprintf(stderr, "feed presentation %s failed\n", name);
        failed = true;
    };
    check("no strip without a chain", noneWithoutChain);
    check("unique labels", unique && labelSpots.size() == 11);
    check("light colours", lightColours);
    check("palettes", palettesOk);
    check("end markers", endMarkers);
    check("one line", oneLine);
    check("strip order", stripOrder);
    check("accessible name", accessible);
    check("hover lit", lit);
    check("hover unlit", unlit);
    check("click selects", clicked);
    check("part readout", partLine);
    check("no negative zero", noNegativeZero);
    check("right steps", stepped);
    check("last in view", inView);
    check("from page", fromPage);
    check("escape clears", escaped);
    check("row swatches", swatches);
    check("export caption", captioned);
    check("dark colours", darkColours);
    check("dark chips", darkChips);
    check("light again", lightAgain);
    check("collapsed", collapsed);
    check("expanded", expanded);
    check("gone", gone);
    return failed ? NECWB_SMOKE_FAILURE("feed presentation") : 0;
}


// Selection first on the Smith chart (PR C): a click on a part's label selects it here and on
// the Feed page and changes nothing; only the selected part shows its handles; its position
// handle moves it along the real lossy line, following the line's phase, clamped between its
// neighbours (a tie keeps the order, the dragged part's line alone moving in the deck), and
// unmoved by a live solve mid-drag; overlapping handles go to the value, Shift to the position;
// a matched line turns position dragging off; Escape clears the selection from either side;
// pan, zoom, Fit and point selection still work with a part selected.
auto feedChartInteraction(QApplication& application) -> int
{
    using necwb::model::MatchKind;
    using necwb::ui::ChainEditStage;
    constexpr auto Foot = 0.3048;
    QWidget host;
    necwb::ui::ResultsController results(&host);
    auto* layout = new QHBoxLayout(&host);
    layout->addWidget(results.fullView(), 1);
    layout->addWidget(results.column());
    host.resize(1100, 800);
    host.show();
    results.setResults(necwb::ui::ResultData::make(sampleResult()), QStringLiteral("match"), {});
    results.setFrequency(14.1);
    results.showView(necwb::ui::ResultView::SmithChart);
    application.processEvents();
    auto* chart = results.fullView()->findChild<QWidget*>(QStringLiteral("smithChart"));
    if (chart == nullptr) return NECWB_SMOKE_FAILURE("feed chart interaction chart");
    const auto paint = [&chart] {
        QImage image(chart->size(), QImage::Format_ARGB32_Premultiplied);
        QPainter painter(&image);
        chart->render(&painter);
    };
    const auto property = [&](const char* name) {
        paint();
        return chart->property(name);
    };

    // T1 at the feedpoint makes 50 Ω into 12.5 Ω; OS2 (no length yet) at 10 ft, C3 at 25 ft
    // (listed first), C4 at 40 ft, on 66 ft of RG-213.
    const std::string original = "CM interaction\n"
                                 "CM NECWB feed line RG-213 length=66ft\n"
                                 "CM NECWB match feedpoint transformer 4:1\n"
                                 "CM NECWB match 25ft shunt-c 120pF\n"
                                 "CM NECWB match 10ft open-stub RG-213 length=0ft\n"
                                 "CM NECWB match 40ft shunt-c 47pF\n"
                                 "CE\nEN\n";
    auto deckText = original;
    QTextDocument deck;
    necwb::ui::FeedChainEditor editor(&deck);
    editor.setLengthUnit(necwb::model::LengthUnit::Foot);
    necwb::model::ModelSetup setup;
    const auto reread = [&] {
        setup.feedChain = necwb::nec::readFeedChain(necwb::nec::NecParser{}.parse(deckText)).chain;
    };
    auto commits = 0;
    std::optional<necwb::model::FeedChain> previewed;
    editor.setPreviewCallback([&](std::optional<necwb::model::FeedChain> shown) {
        previewed = shown;
        results.previewFeedChain(std::move(shown));
    });
    editor.setCommitCallback([&](std::optional<necwb::model::FeedChain> written) {
        ++commits;
        deckText = necwb::nec::withFeedChain(deckText, written);
        deck.setModified(true);
        reread();
        editor.setData(setup);
    });
    results.setFeedChainEditedCallback([&](const necwb::model::FeedChain& edited, ChainEditStage stage) {
        editor.setEditedChain(edited, stage);
    });
    editor.setSelectionCallback([&](necwb::model::FeedSelection selection) { results.setFeedSelection(selection); });
    results.setFeedSelectedCallback([&](necwb::model::FeedSelection selection) { editor.select(selection); });
    const auto load = [&](const std::string& text) {
        deckText = text;
        reread();
        editor.setData(setup);
        deck.setModified(false);
        application.processEvents();
        commits = 0;
    };
    load(original);
    editor.show();
    application.processEvents();
    auto* list = editor.findChild<QListWidget*>(QStringLiteral("matchList"));
    if (list == nullptr || !setup.feedChain) return NECWB_SMOKE_FAILURE("feed chart interaction setup");

    // Γ on screen: the whole chart, its centre where T1 starts (50 Ω at the feedpoint).
    const auto centre = property("pathStarts").toList().value(0).toPointF();
    const auto radius = property("chartRadius").toDouble();
    const auto screen = [&](std::complex<double> reflection) {
        return QPointF(centre.x() + radius * reflection.real(), centre.y() - radius * reflection.imag())
            .toPoint();
    };
    const auto byValue = [](const necwb::model::FeedChain& chain, MatchKind kind, double value)
        -> const necwb::model::MatchElement* {
        const auto found = std::ranges::find_if(chain.match, [&](const auto& part) {
            return part.kind == kind && std::abs(part.value - value) < 1.0e-18;
        });
        return found == chain.match.end() ? nullptr : &*found;
    };
    const auto c3Distance = [&]() -> double {
        const auto* part = previewed ? byValue(*previewed, MatchKind::ShuntCapacitor, 120.0e-12) : nullptr;
        return part ? part->distanceMeters / Foot : -1.0;
    };
    // The parts' labels in path order: a slice of no length between two parts drops out.
    const auto labels = [&] {
        auto shown = property("pathLabels").toStringList();
        shown.removeAll(QString{});
        return shown;
    };
    const QStringList startLabels{QStringLiteral("T1"), QStringLiteral("OS2"), QStringLiteral("C3"),
        QStringLiteral("C4")};
    const auto pathIndex = [&](const QString& label) {
        return static_cast<int>(property("pathLabels").toStringList().indexOf(label));
    };
    const auto clickLabel = [&](int index) {
        QTest::mouseClick(chart, Qt::LeftButton, {},
            property("pathLabelPositions").toList().value(index).toPointF().toPoint());
        application.processEvents();
    };
    const auto selectedOnPage = [&](MatchKind kind, double value) {
        const auto selection = editor.selection();
        const auto index = selection.kind == necwb::model::FeedSelection::Kind::Part && setup.feedChain
            ? necwb::model::partIndex(*setup.feedChain, selection.id) : std::nullopt;
        return index && setup.feedChain->match[*index].kind == kind
            && std::abs(setup.feedChain->match[*index].value - value) < 1.0e-18;
    };
    const auto hoverTip = [&](QPointF at) {
        QTest::mouseMove(chart, at.toPoint());
        application.processEvents();
        return chart->property("pathHandleTip").toString();
    };

    // Nothing selected: no handles. A click on C3's label selects it on both sides, nothing else.
    const auto noHandles = !property("valueHandle").isValid() && !property("positionHandle").isValid()
        && labels() == startLabels;
    clickLabel(4);
    const auto selected = property("pathSelectedParts").toList() == QVariantList{4}
        && selectedOnPage(MatchKind::ShuntCapacitor, 120.0e-12) && commits == 0
        && !deck.isModified() && deckText == original;
    const auto bothHandles = property("valueHandle").isValid() && property("positionHandle").isValid()
        && property("positionHandleEnabled").toBool()
        && property("positionHandle").toPointF() == property("pathStarts").toList().value(4).toPointF()
        && property("valueHandle").toPointF() == property("pathEnds").toList().value(4).toPointF();
    const auto tips = hoverTip(property("positionHandle").toPointF())
            == QStringLiteral("Drag: C3 position along RG-213")
        && hoverTip(property("valueHandle").toPointF()) == QStringLiteral("Drag: C3 value");

    // The track C3 moves along, worked out from the deck's chain as the chart works it out.
    const auto c3Id = byValue(*setup.feedChain, MatchKind::ShuntCapacitor, 120.0e-12)->id;
    auto track = necwb::analysis::positionTrack(*setup.feedChain, c3Id, 14.1, 50.0, {50.0, 0.0});
    if (!track) return NECWB_SMOKE_FAILURE("feed chart interaction track");
    const auto walk = [&](const necwb::analysis::PositionTrack& on, double fromFeet, double toFeet,
                          std::vector<double>* seen) {
        const auto steps = static_cast<int>(std::ceil(std::abs(toFeet - fromFeet) / 0.25));
        for (auto step = 1; step <= steps; ++step) {
            const auto feet = fromFeet + (toFeet - fromFeet) * step / steps;
            QTest::mouseMove(chart, screen(*necwb::analysis::trackReflection(on, feet * Foot)));
            application.processEvents();
            if (seen) seen->push_back(c3Distance());
        }
    };
    const auto pressPosition = [&](Qt::KeyboardModifiers modifiers = {}) {
        const auto at = property("positionHandle").toPointF().toPoint();
        QTest::mousePress(chart, Qt::LeftButton, modifiers, at);
        return at;
    };

    // Dragged along the track from 25 to 35 ft: the distance follows the pointer step by step;
    // a live solve arriving half way (another feedpoint impedance) does not move the drag.
    pressPosition();
    std::vector<double> seen;
    walk(*track, 25.0, 30.0, &seen);
    auto live = sampleResult();
    std::erase_if(live.feedpoints, [](const auto& point) { return point.frequencyMHz != 14.1; });
    for (auto& point : live.feedpoints) point.impedance = {80.0, 30.0};
    results.setLivePoint(live, 14.1);
    application.processEvents();
    walk(*track, 30.0, 35.0, &seen);
    auto follows = seen.size() > 30;
    for (std::size_t index = 1; index < seen.size(); ++index)
        follows = follows && seen[index] >= seen[index - 1] - 1.0e-9 && seen[index] - seen[index - 1] < 0.5;
    const auto liveIgnored = std::abs(c3Distance() - 35.0) < 0.1 && labels() == startLabels;
    QTest::mouseRelease(chart, Qt::LeftButton, {}, screen(*necwb::analysis::trackReflection(*track, 35.0 * Foot)));
    application.processEvents();
    results.clearLivePoints();
    application.processEvents();
    // One Undo step, writing only C3's line, where it stands.
    const auto lines = [](const std::string& text) {
        std::vector<std::string> split;
        std::istringstream input(text);
        for (std::string line; std::getline(input, line);) split.push_back(line);
        return split;
    };
    const auto changed = [&](const std::string& before) {
        const auto first = lines(before);
        const auto second = lines(deckText);
        auto count = first.size() == second.size() ? 0 : 99;
        for (std::size_t index = 0; index < std::min(first.size(), second.size()); ++index)
            count += first[index] != second[index] ? 1 : 0;
        return count;
    };
    // The pointer lands on whole pixels, so the drag ends within a pixel's worth of 35 ft; the
    // deck has it rounded to 0.01 ft, and the chart shows that same distance.
    const std::regex positionLine(R"(CM NECWB match (\d+(?:\.\d{1,2})?)ft shunt-c 120pF)");
    std::smatch written;
    const auto c3Line = lines(deckText).size() > 3 ? lines(deckText)[3] : std::string{};
    const auto writtenFeet = std::regex_match(c3Line, written, positionLine)
        ? std::stod(written[1].str()) : -1.0;
    const auto* c3Read = setup.feedChain ? byValue(*setup.feedChain, MatchKind::ShuntCapacitor, 120.0e-12) : nullptr;
    const auto oneStep = commits == 1 && changed(original) == 1 && std::abs(writtenFeet - 35.0) < 0.05
        && c3Read && c3Read->distanceInFeet && std::abs(c3Read->distanceMeters / Foot - writtenFeet) < 1.0e-9
        && std::abs(c3Distance() - writtenFeet) < 1.0e-9;
    const auto oneStepState = QStringLiteral("commits %1, changed lines %2, C3's line \"%3\"")
        .arg(commits).arg(changed(original)).arg(QString::fromStdString(c3Line));
    const auto afterFirst = deckText;

    // Past C4 at 40 ft: it stops there, nothing crosses; Escape puts back 35 ft and writes nothing.
    // Read back from the deck, its parts have new ids.
    track = necwb::analysis::positionTrack(*setup.feedChain,
        byValue(*setup.feedChain, MatchKind::ShuntCapacitor, 120.0e-12)->id, 14.1, 50.0, {50.0, 0.0});
    auto clamped = track.has_value() && std::abs(track->toMeters / Foot - 40.0) < 1.0e-9;
    if (track) {
        pressPosition();
        seen.clear();
        walk(*track, 35.0, 46.0, &seen);
        for (const auto feet : seen) clamped = clamped && feet <= 40.0 + 1.0e-9;
        clamped = clamped && std::abs(c3Distance() - 40.0) < 1.0e-9 && labels() == startLabels;
        QTest::keyClick(chart, Qt::Key_Escape);
        QTest::mouseRelease(chart, Qt::LeftButton, {}, chart->rect().center());
        application.processEvents();
        clamped = clamped && commits == 1 && deckText == afterFirst && std::abs(c3Distance() - 35.0) < 0.1;
    }

    // Down past OS2 at 10 ft, more than a half wavelength away: it follows all the way and stops
    // at 10 ft, still after OS2. Listed ahead of OS2 in the deck, its line alone moves after it.
    auto tie = track.has_value();
    if (track) {
        pressPosition();
        seen.clear();
        walk(*track, 35.0, 6.0, &seen);
        for (std::size_t index = 1; index < seen.size(); ++index)
            tie = tie && seen[index] <= seen[index - 1] + 1.0e-9 && seen[index] >= 10.0 - 1.0e-9;
        tie = tie && std::abs(c3Distance() - 10.0) < 1.0e-9 && labels() == startLabels;
        QTest::mouseRelease(chart, Qt::LeftButton, {}, screen(*necwb::analysis::trackReflection(*track, 6.0 * Foot)));
        application.processEvents();
        const auto text = lines(deckText);
        tie = tie && commits == 2 && labels() == startLabels && text.size() == lines(original).size()
            && text[3] == "CM NECWB match 10ft open-stub RG-213 length=0ft"
            && text[4] == "CM NECWB match 10ft shunt-c 120pF"
            && text[5] == "CM NECWB match 40ft shunt-c 47pF";
        if (!tie) std::fprintf(stderr, "tie deck:\n%s\n", deckText.c_str());
    }

    // OS2 has no length, so its handles overlap: the value wins a press, Shift the position.
    clickLabel(2);
    const auto stubSelected = property("pathSelectedParts").toList() == QVariantList{2}
        && selectedOnPage(MatchKind::OpenStub, 0.0);
    const auto stubAt = property("valueHandle").toPointF();
    const auto overlapTip = stubSelected && property("positionHandle").toPointF() == stubAt
        && hoverTip(stubAt) == QStringLiteral("Drag: OS2 value · Shift+drag: position");
    const auto stub = [&]() -> const necwb::model::MatchElement* {
        if (!previewed) return nullptr;
        const auto found = std::ranges::find(previewed->match, MatchKind::OpenStub, &necwb::model::MatchElement::kind);
        return found == previewed->match.end() ? nullptr : &*found;
    };
    QTest::mousePress(chart, Qt::LeftButton, {}, stubAt.toPoint());
    QTest::mouseMove(chart, stubAt.toPoint() + QPoint(0, 12));
    QTest::mouseMove(chart, stubAt.toPoint() + QPoint(0, 25));
    application.processEvents();
    const auto valueDragged = stub() && stub()->line.lengthMeters > 0.0
        && std::abs(stub()->distanceMeters / Foot - 10.0) < 1.0e-9;
    QTest::keyClick(chart, Qt::Key_Escape);
    QTest::mouseRelease(chart, Qt::LeftButton, {}, stubAt.toPoint() + QPoint(0, 25));
    application.processEvents();
    const auto osId = std::ranges::find(setup.feedChain->match, MatchKind::OpenStub, &necwb::model::MatchElement::kind)->id;
    const auto stubTrack = necwb::analysis::positionTrack(*setup.feedChain, osId, 14.1, 50.0, {50.0, 0.0});
    auto positionDragged = stubTrack.has_value();
    if (stubTrack) {
        QTest::mousePress(chart, Qt::LeftButton, Qt::ShiftModifier, stubAt.toPoint());
        for (auto feet = 9.75; feet >= 7.9; feet -= 0.25) {
            QTest::mouseMove(chart, screen(*necwb::analysis::trackReflection(*stubTrack, feet * Foot)));
            application.processEvents();
        }
        positionDragged = stub() && stub()->line.lengthMeters == 0.0
            && std::abs(stub()->distanceMeters / Foot - 8.0) < 0.1;
        QTest::keyClick(chart, Qt::Key_Escape);
        QTest::mouseRelease(chart, Qt::LeftButton, {}, chart->rect().center());
        application.processEvents();
    }
    const auto overlapUntouched = commits == 2 && previewed == setup.feedChain;

    // Escape with no drag clears the selection, on the chart and on the page; then from the page.
    QTest::keyClick(chart, Qt::Key_Escape);
    application.processEvents();
    const auto chartEscape = property("pathSelectedParts").toList().isEmpty()
        && editor.selection().kind == necwb::model::FeedSelection::Kind::None
        && !property("valueHandle").isValid();
    QKeyEvent free(QEvent::ShortcutOverride, Qt::Key_Escape, Qt::NoModifier);
    free.ignore();
    QApplication::sendEvent(chart, &free);
    const auto escapeFreeWhenNothing = !free.isAccepted();
    selectPart(list, QStringLiteral("C4"));
    const auto pageSelected = property("pathSelectedParts").toList() == QVariantList{pathIndex(QStringLiteral("C4"))};
    QTest::keyClick(list, Qt::Key_Escape);
    application.processEvents();
    const auto pageEscape = pageSelected && property("pathSelectedParts").toList().isEmpty()
        && editor.selection().kind == necwb::model::FeedSelection::Kind::None && commits == 2;

    // With a part selected, a drag from empty chart pans, the wheel zooms, a double-click fits
    // and a click on a point selects its frequency; none of them changes the selection or chain.
    clickLabel(pathIndex(QStringLiteral("C3")));
    const auto corner = QPoint(chart->width() - 30, chart->height() - 30);
    const auto scaleBefore = property("zoomScale").toDouble();
    QWheelEvent wheel(QPointF(corner), chart->mapToGlobal(QPointF(corner)), {}, QPoint(0, 240),
        Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
    QApplication::sendEvent(chart, &wheel);
    const auto zoomed = property("zoomScale").toDouble() != scaleBefore;
    // Zoomed in, there is room to pan.
    const auto viewBefore = property("viewCenter").toPointF();
    QTest::mousePress(chart, Qt::LeftButton, {}, corner);
    QTest::mouseMove(chart, corner + QPoint(-20, -10));
    QTest::mouseMove(chart, corner + QPoint(-40, -20));
    QTest::mouseRelease(chart, Qt::LeftButton, {}, corner + QPoint(-40, -20));
    application.processEvents();
    const auto panned = property("viewCenter").toPointF() != viewBefore;
    QTest::mouseDClick(chart, Qt::LeftButton, {}, corner);
    application.processEvents();
    const auto fitted = property("viewFitted").toBool() || property("zoomScale").toDouble() == 1.0;
    QTest::mouseDClick(chart, Qt::LeftButton, {}, corner);
    application.processEvents();
    if (property("zoomScale").toDouble() != 1.0) QTest::mouseDClick(chart, Qt::LeftButton, {}, corner);
    application.processEvents();
    const auto point = property("pointPositions").toList().value(0).toPointF().toPoint();
    QTest::mouseClick(chart, Qt::LeftButton, {}, point);
    application.processEvents();
    const auto pointPicked = std::abs(property("selectedFrequencyMHz").toDouble() - 14.0) < 1.0e-9;
    const auto viewKept = panned && zoomed && fitted && pointPicked
        && property("pathSelectedParts").toList().isEmpty() == false && commits == 2
        && selectedOnPage(MatchKind::ShuntCapacitor, 120.0e-12);
    results.setFrequency(14.1);
    application.processEvents();

    // C4's value dragged and released: written to 4 significant digits, and the chart works with
    // that same value.
    clickLabel(pathIndex(QStringLiteral("C4")));
    const auto c4At = property("valueHandle").toPointF().toPoint();
    QTest::mousePress(chart, Qt::LeftButton, {}, c4At);
    QTest::mouseMove(chart, c4At + QPoint(0, -15));
    QTest::mouseMove(chart, c4At + QPoint(0, -30));
    QTest::mouseRelease(chart, Qt::LeftButton, {}, c4At + QPoint(0, -30));
    application.processEvents();
    const auto* c4Read = [&]() -> const necwb::model::MatchElement* {
        if (!setup.feedChain) return nullptr;
        const auto found = std::ranges::find_if(setup.feedChain->match, [](const auto& part) {
            return part.kind == MatchKind::ShuntCapacitor && part.place == necwb::model::MatchPlace::Along
                && std::abs(part.distanceMeters / 0.3048 - 40.0) < 1.0e-9;
        });
        return found == setup.feedChain->match.end() ? nullptr : &*found;
    }();
    const auto c4Line = lines(deckText).size() > 5 ? lines(deckText)[5] : std::string{};
    const std::regex valueLine(R"(CM NECWB match 40ft shunt-c (\d+(?:\.\d+)?)pF)");
    std::smatch value;
    // Its significant digits: the digits less leading zeros.
    const auto significant = [](const std::string& number) {
        std::string digits;
        std::ranges::copy_if(number, std::back_inserter(digits), [](char c) { return c >= '0' && c <= '9'; });
        const auto first = digits.find_first_not_of('0');
        return first == std::string::npos ? 0 : static_cast<int>(digits.size() - first);
    };
    const auto digits = std::regex_match(c4Line, value, valueLine) ? significant(value[1].str()) : 99;
    const auto valueRounded = commits == 3 && c4Read && c4Read->value != 47.0e-12 && digits <= 4
        // As read back from "18.06pF" (18.06 × 1e-12), a last bit off the rounded 1.806e-11.
        && std::abs(c4Read->value / necwb::model::roundedValue(c4Read->value) - 1.0) < 1.0e-12
        && previewed == setup.feedChain;
    const auto valueState = QStringLiteral("commits %1, C4's line \"%2\"").arg(commits)
        .arg(QString::fromStdString(c4Line));

    // A line matched where the part is: no transformer, so the line starts at 50 Ω and Γ stays at
    // the centre. OS1's position handle is hollow, says why, and a press on it does nothing.
    load("CM matched\n"
         "CM NECWB feed line RG-213 length=66ft\n"
         "CM NECWB match 10ft open-stub RG-213 length=0ft\n"
         "CE\nEN\n");
    clickLabel(1);
    const auto matchedAt = property("positionHandle").toPointF();
    const auto matchedOff = property("pathSelectedParts").toList() == QVariantList{1}
        && property("positionHandle").isValid() && !property("positionHandleEnabled").toBool()
        && hoverTip(matchedAt) == QStringLiteral("Drag: OS1 value · Line is matched here: set the "
                                                 "position on the Feed page");
    const auto matchedView = property("viewCenter").toPointF();
    const auto matchedChain = previewed;
    QTest::mousePress(chart, Qt::LeftButton, Qt::ShiftModifier, matchedAt.toPoint());
    QTest::mouseMove(chart, matchedAt.toPoint() + QPoint(20, 0));
    QTest::mouseMove(chart, matchedAt.toPoint() + QPoint(40, 0));
    QTest::mouseRelease(chart, Qt::LeftButton, {}, matchedAt.toPoint() + QPoint(40, 0));
    application.processEvents();
    const auto matchedNothing = matchedOff && previewed == matchedChain && commits == 0
        && !deck.isModified() && property("viewCenter").toPointF() == matchedView;

    const std::array checks{std::pair{"no handles unselected", noHandles},
        std::pair{"click selects", selected}, std::pair{"both handles", bothHandles},
        std::pair{"handle tooltips", tips}, std::pair{"follows the track", follows},
        std::pair{"live solve ignored mid-drag", liveIgnored}, std::pair{"one Undo step", oneStep},
        std::pair{"clamped at the neighbour", clamped}, std::pair{"tie keeps the order", tie},
        std::pair{"overlap tooltip", overlapTip}, std::pair{"value wins the press", valueDragged},
        std::pair{"Shift picks the position", positionDragged},
        std::pair{"overlap drags cancelled", overlapUntouched},
        std::pair{"Escape clears on the chart", chartEscape},
        std::pair{"Escape free with nothing selected", escapeFreeWhenNothing},
        std::pair{"Escape clears on the page", pageEscape},
        std::pair{"pan, zoom, Fit and points", viewKept},
        std::pair{"value drag rounded", valueRounded},
        std::pair{"matched line", matchedNothing}};
    auto failed = false;
    for (const auto& [name, passed] : checks) {
        if (passed) continue;
        // The state of the step that failed: the counters run on to the end.
        const auto state = std::string_view(name) == "one Undo step" ? oneStepState
            : std::string_view(name) == "value drag rounded" ? valueState : QString{};
        std::fprintf(stderr, "feed chart interaction %s failed%s%s\n", name,
            state.isEmpty() ? "" : ": ", qUtf8Printable(state));
        failed = true;
    }
    return failed ? NECWB_SMOKE_FAILURE("feed chart interaction") : 0;
}

// The Feed page's matching network: + adds a part after the selected one and writes it, its
// fields change it, ↑ ↓ and At move it, − removes it; the tree row counts the parts.
auto matchingNetworkPage(QApplication& application) -> int
{
    necwb::ui::MainWindow window;
    auto* deck = window.findChild<QPlainTextEdit*>(QStringLiteral("necSourceEditor"));
    auto* tree = window.findChild<QTreeWidget*>(QStringLiteral("modelTree"));
    QAction* check = nullptr;
    for (auto* action : window.findChildren<QAction*>()) {
        if (action->text() == QStringLiteral("&Check Model")) check = action;
    }
    if (deck == nullptr || tree == nullptr || check == nullptr)
        return NECWB_SMOKE_FAILURE("matching page controls");
    window.show();
    const auto source = QStringLiteral("CM dipole\nCE\nGW 1 11 0 -5 10 0 5 10 .001\nGE 0\n"
                                       "EX 0 1 6 0 1 0\nFR 0 1 0 0 14.1 0\nEN\n");
    deck->setPlainText(source);
    check->trigger();
    application.processEvents();
    auto* feedRow = tree->findItems(QStringLiteral("Feed"), Qt::MatchExactly | Qt::MatchRecursive).value(0);
    if (feedRow == nullptr) return NECWB_SMOKE_FAILURE("feed row");
    tree->setCurrentItem(feedRow);
    application.processEvents();
    auto* page = window.findChild<QWidget*>(QStringLiteral("feedChainPage"));
    auto* list = page ? page->findChild<QListWidget*>(QStringLiteral("matchList")) : nullptr;
    auto* addShuntC = page ? page->findChild<QAction*>(QStringLiteral("matchAdd3")) : nullptr;
    auto* addSeriesL = page ? page->findChild<QAction*>(QStringLiteral("matchAdd0")) : nullptr;
    auto* value = page ? page->findChild<QDoubleSpinBox*>(QStringLiteral("matchValue")) : nullptr;
    auto* qBox = page ? page->findChild<QDoubleSpinBox*>(QStringLiteral("matchQ")) : nullptr;
    auto* place = page ? page->findChild<QComboBox*>(QStringLiteral("matchPlace")) : nullptr;
    auto* up = page ? page->findChild<QToolButton*>(QStringLiteral("matchUp")) : nullptr;
    auto* remove = page ? page->findChild<QToolButton*>(QStringLiteral("matchRemove")) : nullptr;
    if (list == nullptr || addShuntC == nullptr || addSeriesL == nullptr || value == nullptr
        || qBox == nullptr || place == nullptr || up == nullptr || remove == nullptr)
        return NECWB_SMOKE_FAILURE("matching page fields");
    const auto text = [deck] { return deck->toPlainText(); };

    addShuntC->trigger();
    application.processEvents();
    // ANTENNA, the part, RADIO.
    const auto added = text().contains(QStringLiteral("CM dipole\nCM NECWB match feedpoint shunt-c 100pF\nCE\n"))
        && list->count() == 3 && list->currentRow() == 1 && value->isVisible() && qBox->isVisible()
        && feedRow->text(1) == QStringLiteral("1-part match");
    value->setValue(150.0);
    qBox->setValue(400.0);
    Q_EMIT qBox->editingFinished();
    application.processEvents();
    const auto edited = text().contains(QStringLiteral("match feedpoint shunt-c 150pF q=400"))
        && list->item(1)->text() == QStringLiteral("C1    Shunt C 150 pF · Q 400 · Feedpoint");
    // A series L after it, then moved ahead of it, toward the antenna.
    addSeriesL->trigger();
    application.processEvents();
    up->click();
    application.processEvents();
    const auto moved = text().contains(QStringLiteral(
                           "match feedpoint series-l 1uH\nCM NECWB match feedpoint shunt-c 150pF"))
        && list->currentRow() == 1 && networkRow(list, QStringLiteral("L1")) == 1
        && feedRow->text(1) == QStringLiteral("2-part match");
    // The shunt C to the radio end, then removed.
    list->setCurrentRow(2);
    const auto radioEnd = place->findData(static_cast<int>(necwb::model::MatchPlace::Radio));
    place->setCurrentIndex(radioEnd);
    Q_EMIT place->activated(radioEnd);
    application.processEvents();
    const auto atRadio = text().contains(QStringLiteral("match radio shunt-c 150pF q=400"))
        && feedRow->text(1) == QStringLiteral("1-part match · 1-part match at radio");
    remove->click();
    selectPart(list, QStringLiteral("L1"));
    remove->click();
    application.processEvents();
    const auto removed = text() == source && feedRow->text(1) == QStringLiteral("none");

    const std::array checks{std::pair{"added", added}, std::pair{"edited", edited},
        std::pair{"moved", moved}, std::pair{"at radio", atRadio}, std::pair{"removed", removed}};
    for (const auto& [name, passed] : checks) {
        if (passed) continue;
        std::fprintf(stderr, "matching page %s failed: row \"%s\" deck:\n%s\n", name,
            qUtf8Printable(feedRow->text(1)), qUtf8Printable(text()));
        return NECWB_SMOKE_FAILURE("matching network page");
    }
    return 0;
}

// Parts along the line on the Feed page, wired as in the main window (each commit is written to
// the deck and read back): an edit of another field leaves them, and the balun's place among the
// parts, exactly as written; a part's At can be set to a distance along the line, which shows
// how far it is from the radio; a part past the line's end is warned about until the line is
// long enough.
auto feedPositions(QApplication& application) -> int
{
    QTextDocument deck;
    necwb::ui::FeedChainEditor editor(&deck);
    editor.setLengthUnit(necwb::model::LengthUnit::Foot);
    const std::string original = "CM positions\n"
                                 "CM NECWB feed line RG-213 length=66ft\n"
                                 "CM NECWB match feedpoint series-l 1.2uH\n"
                                 "CM NECWB match feedpoint balun 4:1 loss=0.2dB\n"
                                 "CM NECWB match feedpoint shunt-c 47pF\n"
                                 "CM NECWB match 12.5ft open-stub RG-213 length=2.4ft\n"
                                 "CM NECWB match 80ft shunt-c 120pF\n"
                                 "CE\nEN\n";
    auto deckText = original;
    necwb::model::ModelSetup setup;
    const auto reread = [&] {
        setup.feedChain = necwb::nec::readFeedChain(necwb::nec::NecParser{}.parse(deckText)).chain;
    };
    reread();
    auto commits = 0;
    editor.setCommitCallback([&](std::optional<necwb::model::FeedChain> written) {
        ++commits;
        deckText = necwb::nec::withFeedChain(deckText, written);
        reread();
        editor.setData(setup);
    });
    editor.setData(setup);
    editor.show();
    application.processEvents();
    auto* length = editor.findChild<QDoubleSpinBox*>(QStringLiteral("feedLineLength"));
    auto* list = editor.findChild<QListWidget*>(QStringLiteral("matchList"));
    auto* place = editor.findChild<QComboBox*>(QStringLiteral("matchPlace"));
    auto* distance = editor.findChild<QDoubleSpinBox*>(QStringLiteral("matchDistance"));
    auto* note = editor.findChild<QLabel*>(QStringLiteral("matchDistanceNote"));
    if (length == nullptr || list == nullptr || place == nullptr || distance == nullptr
        || note == nullptr)
        return NECWB_SMOKE_FAILURE("feed position fields");
    // The parts' warnings, on their rows: the row's tooltip, marked ⚠.
    const auto warnings = [list] {
        QStringList shown;
        for (auto row = 0; row < list->count(); ++row) {
            if (list->item(row)->text().endsWith(QStringLiteral(" ⚠")))
                shown.push_back(list->item(row)->toolTip());
        }
        return shown;
    };

    editor.flush();
    // ANTENNA, the three feedpoint parts, a slice, the stub, a slice, the shunt C past the end,
    // RADIO.
    const auto untouched = commits == 0 && deckText == original && list->count() == 9
        && warnings() == QStringList{QStringLiteral("Shunt C at 80 ft is past the end of the 66 ft "
                                                    "line: worked out at 66 ft")};
    // The line made longer: only its line changes, and the warning goes.
    length->setValue(100.0);
    editor.flush();
    auto expected = original;
    expected.replace(expected.find("length=66ft"), 11, "length=100ft");
    const auto lengthened = commits == 1 && deckText == expected && warnings().isEmpty();
    // The series L moved along the line: it leaves the feedpoint end, and the balun stays ahead
    // of the shunt C it was ahead of.
    if (!selectPart(list, QStringLiteral("L1"))) return NECWB_SMOKE_FAILURE("feed series L row");
    const auto along = place->findData(static_cast<int>(necwb::model::MatchPlace::Along));
    place->setCurrentIndex(along);
    Q_EMIT place->activated(along);
    application.processEvents();
    distance->setValue(30.0);
    Q_EMIT distance->editingFinished();
    application.processEvents();
    const auto movedText = "CM positions\n"
                           "CM NECWB feed line RG-213 length=100ft\n"
                           "CM NECWB match feedpoint balun 4:1 loss=0.2dB\n"
                           "CM NECWB match feedpoint shunt-c 47pF\n"
                           "CM NECWB match 12.5ft open-stub RG-213 length=2.4ft\n"
                           "CM NECWB match 80ft shunt-c 120pF\n"
                           "CM NECWB match 30ft series-l 1.2uH\n"
                           "CE\nEN\n";
    const auto moved = commits == 3 && deckText == movedText && distance->isVisible()
        && note->text() == QStringLiteral("70 ft from the radio");
    // Its electrical order: the balun still ahead of the shunt C at the feedpoint end.
    const auto order = setup.feedChain ? necwb::analysis::electricalSequence(*setup.feedChain)
                                       : std::vector<necwb::analysis::ChainStep>{};
    const auto kindAt = [&](std::size_t at) {
        return at < order.size() && order[at].kind == necwb::analysis::ChainStep::Kind::Part
            ? std::optional{setup.feedChain->match[order[at].index].kind} : std::nullopt;
    };
    const auto ordered = kindAt(0) == necwb::model::MatchKind::Balun
        && kindAt(1) == necwb::model::MatchKind::ShuntCapacitor;
    // Without a line the parts along it stay as written, and the page says where they go.
    auto* line = editor.findChild<QComboBox*>(QStringLiteral("feedLine"));
    if (line == nullptr) return NECWB_SMOKE_FAILURE("feed line field");
    line->setCurrentIndex(0);
    Q_EMIT line->activated(0);
    application.processEvents();
    const auto collapsed = deckText.find("CM NECWB match 30ft series-l 1.2uH") != std::string::npos
        && deckText.find("feed line") == std::string::npos && warnings().size() == 3
        && warnings().join(QLatin1Char('\n')).contains(QStringLiteral("has no line to sit on"))
        && note->text().startsWith(QStringLiteral("Series L at 30 ft has no line to sit on"));

    const std::array checks{std::pair{"untouched", untouched}, std::pair{"lengthened", lengthened},
        std::pair{"moved along", moved}, std::pair{"balun order", ordered},
        std::pair{"line removed", collapsed}};
    for (const auto& [name, passed] : checks) {
        if (passed) continue;
        std::fprintf(stderr, "feed positions %s failed (%d commits, warnings \"%s\", note \"%s\"):\n%s\n",
            name, commits, qUtf8Printable(warnings().join(QLatin1Char('|'))),
            qUtf8Printable(note->text()), deckText.c_str());
        return NECWB_SMOKE_FAILURE("feed positions");
    }
    return 0;
}

// Distances along the line through a change of display unit: the balun's and a match part's
// distance, edited and written, show converted from what they are now, back again, and stay
// exactly as written through an edit of another field.
auto feedDistanceUnits(QApplication& application) -> int
{
    QTextDocument deck;
    necwb::ui::FeedChainEditor editor(&deck);
    editor.setLengthUnit(necwb::model::LengthUnit::Meter);
    std::string deckText = "CM units\n"
                           "CM NECWB feed line RG-213 length=20m\n"
                           "CM NECWB match 3m balun 4:1\n"
                           "CM NECWB match 5m shunt-c 47pF\n"
                           "CE\nEN\n";
    necwb::model::ModelSetup setup;
    const auto reread = [&] {
        setup.feedChain = necwb::nec::readFeedChain(necwb::nec::NecParser{}.parse(deckText)).chain;
    };
    reread();
    editor.setCommitCallback([&](std::optional<necwb::model::FeedChain> written) {
        deckText = necwb::nec::withFeedChain(deckText, written);
        reread();
        editor.setData(setup);
    });
    editor.setData(setup);
    editor.show();
    application.processEvents();
    // The balun is a part on the list like the shunt C: each one's distance is the one
    // Distance box, shown for the part selected.
    auto* distance = editor.findChild<QDoubleSpinBox*>(QStringLiteral("matchDistance"));
    auto* length = editor.findChild<QDoubleSpinBox*>(QStringLiteral("feedLineLength"));
    auto* list = editor.findChild<QListWidget*>(QStringLiteral("matchList"));
    if (distance == nullptr || length == nullptr || list == nullptr)
        return NECWB_SMOKE_FAILURE("feed distance fields");
    const auto shown = [&](const char* label) {
        return selectPart(list, QString::fromLatin1(label)) ? distance->value() : -1.0;
    };
    double balun = 0.0;
    double part = 0.0;
    const auto read = [&] {
        balun = shown("B1");
        part = shown("C2");
    };
    const auto near = [](double value, double expected) { return std::abs(value - expected) < 0.002; };
    const auto has = [&deckText](const char* line) { return deckText.find(line) != std::string::npos; };

    if (!selectPart(list, QStringLiteral("B1"))) return NECWB_SMOKE_FAILURE("feed balun row");
    distance->setValue(6.0);
    Q_EMIT distance->editingFinished();
    // Labels follow the electrical order: with the balun at 6 m the shunt C at 5 m is C1.
    if (!selectPart(list, QStringLiteral("C1"))) return NECWB_SMOKE_FAILURE("feed shunt C row");
    distance->setValue(7.0);
    Q_EMIT distance->editingFinished();
    application.processEvents();
    const auto written = has("CM NECWB match 6m balun 4:1\n") && has("CM NECWB match 7m shunt-c 47pF\n");
    editor.setLengthUnit(necwb::model::LengthUnit::Foot);
    application.processEvents();
    read();
    const auto inFeet = near(balun, 19.685) && near(part, 22.966);
    editor.setLengthUnit(necwb::model::LengthUnit::Meter);
    application.processEvents();
    read();
    const auto inMeters = near(balun, 6.0) && near(part, 7.0);
    // In feet again, the line made longer: only its line changes.
    editor.setLengthUnit(necwb::model::LengthUnit::Foot);
    length->setValue(length->value() + 10.0);
    editor.flush();
    const auto kept = has("CM NECWB match 6m balun 4:1\n") && has("CM NECWB match 7m shunt-c 47pF\n")
        && !has("length=20m");

    const std::array checks{std::pair{"written", written}, std::pair{"shown in feet", inFeet},
        std::pair{"shown in meters", inMeters}, std::pair{"kept", kept}};
    for (const auto& [name, passed] : checks) {
        if (passed) continue;
        std::fprintf(stderr, "feed distance units %s failed (balun %g, part %g):\n%s\n", name,
            balun, part, deckText.c_str());
        return NECWB_SMOKE_FAILURE("feed distance units");
    }
    return 0;
}

// The Feed page's physical list (PR B), wired as in the main window (each commit is written to
// the deck and read back): rows in electrical order with ANTENNA, the line's slices and RADIO;
// ↑ and ↓ only among parts at the same place, the balun included, each order written; a second
// balun refused; a slice selecting the main line; warnings on the rows; the distance to the radio;
// exact values kept; a click writing nothing; and a balun line another overrides never coming
// back when the balun is removed from the list.
auto feedNetworkList(QApplication& application) -> int
{
    QTextDocument deck;
    necwb::ui::FeedChainEditor editor(&deck);
    editor.setLengthUnit(necwb::model::LengthUnit::Foot);
    const std::string original = "CM list\n"
                                 "CM NECWB feed balun 4:1 at=feedpoint loss=0.2dB\n"
                                 "CM NECWB feed line RG-213 length=66ft\n"
                                 "CM NECWB match feedpoint series-l 1.2uH q=200\n"
                                 "CM NECWB match 10ft open-stub RG-213 length=2.4ft\n"
                                 "CM NECWB match 25ft shunt-c 120.123456pF\n"
                                 "CM NECWB match 25ft shunt-l 2uH\n"
                                 "CM NECWB match 80ft series-c 100pF\n"
                                 "CM NECWB match radio transformer 2:1\n"
                                 "CE\nEN\n";
    auto deckText = original;
    necwb::model::ModelSetup setup;
    const auto reread = [&] {
        setup.feedChain = necwb::nec::readFeedChain(necwb::nec::NecParser{}.parse(deckText)).chain;
    };
    reread();
    auto commits = 0;
    editor.setCommitCallback([&](std::optional<necwb::model::FeedChain> written) {
        ++commits;
        deckText = necwb::nec::withFeedChain(deckText, written);
        reread();
        editor.setData(setup);
    });
    std::vector<necwb::model::FeedSelection> selections;
    editor.setSelectionCallback([&](necwb::model::FeedSelection selection) { selections.push_back(selection); });
    editor.setData(setup);
    editor.show();
    application.processEvents();
    auto* list = editor.findChild<QListWidget*>(QStringLiteral("matchList"));
    auto* up = editor.findChild<QToolButton*>(QStringLiteral("matchUp"));
    auto* down = editor.findChild<QToolButton*>(QStringLiteral("matchDown"));
    auto* remove = editor.findChild<QToolButton*>(QStringLiteral("matchRemove"));
    auto* addBalun = editor.findChild<QAction*>(QStringLiteral("matchAdd10"));
    auto* q = editor.findChild<QDoubleSpinBox*>(QStringLiteral("matchQ"));
    auto* note = editor.findChild<QLabel*>(QStringLiteral("matchDistanceNote"));
    auto* length = editor.findChild<QDoubleSpinBox*>(QStringLiteral("feedLineLength"));
    if (list == nullptr || up == nullptr || down == nullptr || remove == nullptr
        || addBalun == nullptr || q == nullptr || note == nullptr || length == nullptr)
        return NECWB_SMOKE_FAILURE("feed list fields");
    const auto has = [&deckText](const char* text) { return deckText.find(text) != std::string::npos; };
    // The rows as "ANTENNA L1 B2 | OS3 ...": a part by its label, a slice as |.
    const auto rows = [list] {
        QStringList shown;
        for (auto row = 0; row < list->count(); ++row) {
            const auto text = list->item(row)->text();
            shown.push_back(text.contains(QStringLiteral("┃")) ? QStringLiteral("|")
                                                              : text.section(QLatin1Char(' '), 0, 0));
        }
        return shown.join(QLatin1Char(' '));
    };
    const auto row = [list](int at) { return list->item(at)->text(); };

    // In electrical order: the legacy balun last at the feedpoint end, the line cut at 10 and
    // 25 ft, the series C past the end worked out at 66 ft and warned about.
    editor.flush();
    const auto ordered = rows() == QStringLiteral("ANTENNA L1 B2 | OS3 | C4 L5 | C6 T7 RADIO")
        && row(3).contains(QStringLiteral("RG-213 10 ft · 0–10 ft"))
        && row(5).contains(QStringLiteral("RG-213 15 ft · 10–25 ft"))
        && row(8).contains(QStringLiteral("RG-213 41 ft · 25–66 ft"))
        && row(4).contains(QStringLiteral("Open stub 2.4 ft RG-213 · at 10 ft"))
        && row(1).contains(QStringLiteral("Series L 1.2 µH · Q 200 · Feedpoint"))
        && row(2).contains(QStringLiteral("Balun 4:1 · 0.2 dB · Feedpoint"))
        && row(10).contains(QStringLiteral("Transformer 2 : 1 · Radio"));
    const auto warned = row(9).endsWith(QStringLiteral(" ⚠"))
        && list->item(9)->toolTip()
            == QStringLiteral("Series C at 80 ft is past the end of the 66 ft line: worked out at 66 ft")
        && selectPart(list, QStringLiteral("C6"))
        && note->text() == list->item(9)->toolTip();
    // How far a part along the line is from the radio. Alone at its place, it can still move
    // to the places on either side.
    const auto remaining = selectPart(list, QStringLiteral("OS3"))
        && note->text() == QStringLiteral("56 ft from the radio") && up->isEnabled() && down->isEnabled();
    // Selecting rows writes nothing.
    const auto clicksWrite = commits == 0 && deckText == original && !deck.isModified();

    // A second balun cannot be added.
    const auto oneBalun = !addBalun->isEnabled();

    // The balun moved ahead of the series L: written in the ordered spelling, the other lines
    // where they were; and back.
    selectPart(list, QStringLiteral("B2"));
    // Last at the feedpoint: ↓ would take it onto the line, at 10 ft.
    const auto balunButtons = up->isEnabled() && down->isEnabled();
    up->click();
    application.processEvents();
    const auto balunUp = commits == 1 && rows().startsWith(QStringLiteral("ANTENNA B1 L2 |"))
        && !has("feed balun") && has("CM NECWB match feedpoint balun 4:1 loss=0.2dB\nCM NECWB match "
                                     "feedpoint series-l 1.2uH q=200\nCM NECWB match 10ft open-stub")
        && list->currentItem() && list->currentItem()->text().startsWith(QStringLiteral("B1 "));
    down->click();
    application.processEvents();
    const auto balunDown = commits == 2 && rows().startsWith(QStringLiteral("ANTENNA L1 B2 |"))
        && has("CM NECWB match feedpoint series-l 1.2uH q=200\nCM NECWB match feedpoint balun 4:1 loss=0.2dB\n");

    // Two parts at one distance: the shunt C after the shunt L, written in that order; the
    // shunt C's value, finer than its box shows, untouched.
    selectPart(list, QStringLiteral("C4"));
    // First at 25 ft: ↑ would take it to 10 ft.
    const auto sameDistanceButtons = up->isEnabled() && down->isEnabled();
    down->click();
    application.processEvents();
    const auto swapped = commits == 3 && rows() == QStringLiteral("ANTENNA L1 B2 | OS3 | L4 C5 | C6 T7 RADIO")
        && has("CM NECWB match 25ft shunt-l 2uH\nCM NECWB match 25ft shunt-c 120.123456pF\n");
    // Another field of it edited: its value stays exact.
    q->setValue(300.0);
    Q_EMIT q->editingFinished();
    application.processEvents();
    const auto exact = commits == 4 && has("CM NECWB match 25ft shunt-c 120.123456pF q=300\n");

    // A slice selects the main line: every slice selected, the length focused, nothing to move.
    list->setCurrentRow(3);
    application.processEvents();
    auto slicesSelected = true;
    for (auto at = 0; at < list->count(); ++at) {
        if (row(at).contains(QStringLiteral("┃")) && !list->item(at)->isSelected()) slicesSelected = false;
    }
    const auto mainLine = editor.selection() == necwb::model::FeedSelection::mainLine()
        && !selections.empty() && selections.back() == necwb::model::FeedSelection::mainLine()
        && slicesSelected && !remove->isEnabled() && !up->isEnabled() && commits == 4
        && (!editor.isActiveWindow() || length->hasFocus());

    // A balun line another one overrides is not brought back by removing the balun on the list.
    deckText = "CM over\nCM NECWB feed balun 4:1 at=feedpoint\nCM NECWB feed tuner auto\n"
               "CM NECWB match feedpoint balun 9:1\nCE\nEN\n";
    reread();
    editor.setData(setup);
    application.processEvents();
    const auto counting = selectPart(list, QStringLiteral("B1"))
        && list->currentItem()->text().contains(QStringLiteral("Balun 9:1")) && !addBalun->isEnabled();
    remove->click();
    application.processEvents();
    const auto overriddenGone = counting && deckText.find("balun") == std::string::npos
        && (!setup.feedChain || !necwb::model::findBalun(*setup.feedChain)) && addBalun->isEnabled()
        && deckText.find("CM NECWB feed tuner auto\n") != std::string::npos;

    const std::array checks{std::pair{"electrical order", ordered}, std::pair{"warning on row", warned},
        std::pair{"distance to the radio", remaining}, std::pair{"clicks write nothing", clicksWrite},
        std::pair{"one balun", oneBalun}, std::pair{"balun buttons", balunButtons},
        std::pair{"balun up", balunUp}, std::pair{"balun down", balunDown},
        std::pair{"same-distance buttons", sameDistanceButtons}, std::pair{"same distance swapped", swapped},
        std::pair{"exact value kept", exact}, std::pair{"slice selects the line", mainLine},
        std::pair{"overridden balun gone", overriddenGone}};
    for (const auto& [name, passed] : checks) {
        if (passed) continue;
        std::fprintf(stderr, "feed list %s failed (%d commits, rows \"%s\", note \"%s\"):\n%s\n", name,
            commits, qUtf8Printable(rows()), qUtf8Printable(note->text()), deckText.c_str());
        return NECWB_SMOKE_FAILURE("feed network list");
    }
    return 0;
}

// The Feed page in the main window at 1360x900, a part selected: the list, its button row and
// the part's fields never overlap, the buttons take a click, and the pane scrolls to whatever
// does not fit. The mouse wheel over a field without the focus scrolls the pane and changes
// nothing; every length on the page is in the app's length unit.
auto feedPageLayout(QApplication& application) -> int
{
    necwb::ui::MainWindow window;
    auto* deck = window.findChild<QPlainTextEdit*>(QStringLiteral("necSourceEditor"));
    auto* tree = window.findChild<QTreeWidget*>(QStringLiteral("modelTree"));
    QAction* check = nullptr;
    for (auto* action : window.findChildren<QAction*>()) {
        if (action->text() == QStringLiteral("&Check Model")) check = action;
    }
    if (deck == nullptr || tree == nullptr || check == nullptr)
        return NECWB_SMOKE_FAILURE("feed layout controls");
    window.resize(1360, 900);
    window.show();
    const auto source = QStringLiteral(
        "CM layout\nCM NECWB feed balun 4:1 at=feedpoint loss=0.2dB\n"
        "CM NECWB feed line RG-213 length=66ft\nCM NECWB match feedpoint series-l 1.2uH q=200\n"
        "CM NECWB match 10ft open-stub RG-213 length=2.4ft\nCM NECWB match 25ft shunt-c 120pF\n"
        "CM NECWB match radio transformer 2:1\n"
        "CE\nGW 1 11 0 -5 10 0 5 10 .001\nGE 0\nEX 0 1 6 0 1 0\nFR 0 1 0 0 14.1 0\nEN\n");
    deck->setPlainText(source);
    check->trigger();
    application.processEvents();
    auto* feedRow = tree->findItems(QStringLiteral("Feed"), Qt::MatchExactly | Qt::MatchRecursive).value(0);
    if (feedRow == nullptr) return NECWB_SMOKE_FAILURE("feed row");
    tree->setCurrentItem(feedRow);
    application.processEvents();
    auto* page = window.findChild<QWidget*>(QStringLiteral("feedChainPage"));
    auto* list = page ? page->findChild<QListWidget*>(QStringLiteral("matchList")) : nullptr;
    auto* add = page ? page->findChild<QToolButton*>(QStringLiteral("matchAdd")) : nullptr;
    auto* remove = page ? page->findChild<QToolButton*>(QStringLiteral("matchRemove")) : nullptr;
    auto* up = page ? page->findChild<QToolButton*>(QStringLiteral("matchUp")) : nullptr;
    auto* value = page ? page->findChild<QDoubleSpinBox*>(QStringLiteral("matchValue")) : nullptr;
    auto* place = page ? page->findChild<QComboBox*>(QStringLiteral("matchPlace")) : nullptr;
    auto* length = page ? page->findChild<QDoubleSpinBox*>(QStringLiteral("feedLineLength")) : nullptr;
    auto* note = page ? page->findChild<QLabel*>(QStringLiteral("matchDistanceNote")) : nullptr;
    QScrollArea* scroll = nullptr;
    for (auto* parent = page ? page->parentWidget() : nullptr; parent && !scroll; parent = parent->parentWidget())
        scroll = qobject_cast<QScrollArea*>(parent);
    if (list == nullptr || add == nullptr || remove == nullptr || up == nullptr || value == nullptr
        || place == nullptr || length == nullptr || note == nullptr || scroll == nullptr)
        return NECWB_SMOKE_FAILURE("feed layout fields");
    const auto rectIn = [page](const QWidget* widget) {
        return QRect(widget->mapTo(page, QPoint{}), widget->size());
    };

    // The left column as narrow as it goes, where the form's rows wrap.
    if (auto* split = window.findChild<QSplitter*>(QStringLiteral("workbenchSplit"))) {
        auto sizes = split->sizes();
        if (sizes.size() == 3) {
            sizes[1] += sizes[0] - 1;
            sizes[0] = 1;
            split->setSizes(sizes);
        }
    }
    application.processEvents();
    // The balun selected: its fields below the button row, the row below the list.
    selectPart(list, QStringLiteral("B2"));
    application.processEvents();
    const auto listRect = rectIn(list);
    const auto buttonsApart = !rectIn(add).intersects(listRect) && !rectIn(remove).intersects(listRect)
        && !rectIn(up).intersects(listRect) && rectIn(add).top() >= listRect.bottom()
        && rectIn(value).top() >= rectIn(add).bottom() && rectIn(place).top() >= rectIn(add).bottom()
        && value->isVisible() && value->height() >= value->minimumSizeHint().height()
        && list->height() <= 12 * (list->fontMetrics().height() + 8);
    // The pane scrolls rather than squeezing the page.
    const auto fits = page->height() >= page->minimumSizeHint().height();
    // A click on − (the balun selected) reaches the button: the balun goes.
    scroll->ensureWidgetVisible(remove);
    application.processEvents();
    const auto centre = remove->rect().center();
    const auto clickable = window.childAt(remove->mapTo(&window, centre)) == remove;

    // The wheel over the ratio without the focus changes nothing and writes nothing; it scrolls
    // the pane instead when there is anything to scroll.
    window.activateWindow();
    list->setFocus();
    application.processEvents();
    const auto ratio = value->value();
    const auto deckBefore = deck->toPlainText();
    const auto modifiedBefore = deck->document()->isModified();
    const auto wheel = [&application](QWidget* widget, int delta) {
        const QPointF at(widget->width() / 2.0, widget->height() / 2.0);
        QWheelEvent event(at, widget->mapToGlobal(at), {}, QPoint(0, delta), Qt::NoButton,
            Qt::NoModifier, Qt::NoScrollPhase, false);
        QApplication::sendEvent(widget, &event);
        application.processEvents();
    };
    for (auto turn = 0; turn < 5; ++turn) {
        wheel(value, -120);
        wheel(place, -120);
        wheel(length, -120);
    }
    QTest::qWait(900);
    const auto wheelInert = value->value() == ratio && deck->toPlainText() == deckBefore
        && deck->document()->isModified() == modifiedBefore
        && place->currentData().toInt() == static_cast<int>(necwb::model::MatchPlace::Feedpoint);
    // With the focus, the wheel still steps the box.
    value->setFocus();
    application.processEvents();
    const auto focusedSteps = !value->hasFocus() || [&] {
        wheel(value, 120);
        return value->value() != ratio;
    }();

    // Every length in the app's unit, meters here: the line's 66 ft, the slices and the stub's
    // distance; the deck keeps feet.
    const auto meters = std::abs(length->value() - 20.117) < 0.001 && length->suffix() == QStringLiteral(" m");
    auto rowsInMeters = true;
    for (auto row = 0; row < list->count(); ++row) {
        const auto text = list->item(row)->text();
        if (text.contains(QStringLiteral(" ft"))) rowsInMeters = false;
    }
    selectPart(list, QStringLiteral("OS3"));
    const auto unitShown = meters && rowsInMeters
        && networkRow(list, QStringLiteral("OS3")) >= 0
        && list->item(networkRow(list, QStringLiteral("OS3")))->text().contains(QStringLiteral("at 3.048 m"))
        && note->text().endsWith(QStringLiteral(" m from the radio"))
        && deck->toPlainText().contains(QStringLiteral("length=66ft"))
        && deck->toPlainText().contains(QStringLiteral("match 10ft open-stub"));

    const std::array checks{std::pair{"buttons apart from the list", buttonsApart},
        std::pair{"page not squeezed", fits}, std::pair{"buttons clickable", clickable},
        std::pair{"wheel changes nothing", wheelInert}, std::pair{"wheel steps a focused box", focusedSteps},
        std::pair{"one length unit", unitShown}};
    for (const auto& [name, passed] : checks) {
        if (passed) continue;
        QStringList rows;
        for (auto row = 0; row < list->count(); ++row) rows.push_back(list->item(row)->text());
        std::fprintf(stderr, "feed page layout %s failed: list %d,%d %dx%d add %d,%d page %d (min %d) "
                             "value %g length %g%s rows:\n%s\nnote \"%s\"\n",
            name, rectIn(list).x(), rectIn(list).y(), list->width(), list->height(), rectIn(add).x(),
            rectIn(add).y(), page->height(), page->minimumSizeHint().height(), value->value(),
            length->value(), qUtf8Printable(length->suffix()), qUtf8Printable(rows.join(QLatin1Char('\n'))),
            qUtf8Printable(note->text()));
        return NECWB_SMOKE_FAILURE("feed page layout");
    }
    return 0;
}

// Parts the deck gives values they cannot have, on the Feed page: each stays a row, red with ⚠,
// its fields saying why; nothing is written until a field is changed; the ratio and value boxes
// cannot go to 0 or below, so the page never writes such a value itself.
auto feedBadValues(QApplication& application) -> int
{
    QTextDocument deck;
    necwb::ui::FeedChainEditor editor(&deck);
    editor.setLengthUnit(necwb::model::LengthUnit::Meter);
    const std::string original = "CM bad\n"
                                 "CM NECWB feed line RG-213 length=10m\n"
                                 "CM NECWB match feedpoint balun 0:1\n"
                                 "CM NECWB match feedpoint shunt-c -5pF\n"
                                 "CM NECWB match feedpoint series-l 1uH q=0\n"
                                 "CM NECWB match 2m open-stub RG-213 length=-1m\n"
                                 "CM NECWB match radio short-stub custom z0=0 vf=1.5 length=1m\n"
                                 "CM NECWB match radio transformer -2:1\n"
                                 "CE\nEN\n";
    auto deckText = original;
    necwb::model::ModelSetup setup;
    const auto reread = [&] {
        setup.feedChain = necwb::nec::readFeedChain(necwb::nec::NecParser{}.parse(deckText)).chain;
    };
    reread();
    auto commits = 0;
    editor.setCommitCallback([&](std::optional<necwb::model::FeedChain> written) {
        ++commits;
        deckText = necwb::nec::withFeedChain(deckText, written);
        reread();
        editor.setData(setup);
    });
    editor.setData(setup);
    editor.show();
    application.processEvents();
    auto* list = editor.findChild<QListWidget*>(QStringLiteral("matchList"));
    auto* value = editor.findChild<QDoubleSpinBox*>(QStringLiteral("matchValue"));
    auto* problem = editor.findChild<QLabel*>(QStringLiteral("matchProblem"));
    if (list == nullptr || value == nullptr || problem == nullptr)
        return NECWB_SMOKE_FAILURE("feed bad value fields");
    QStringList warned;
    for (auto row = 0; row < list->count(); ++row) {
        if (list->item(row)->text().endsWith(QStringLiteral(" ⚠")))
            warned.push_back(list->item(row)->text().section(QLatin1Char(' '), 0, 0));
    }
    // Every part listed and warned about; selecting them writes nothing.
    const auto listed = warned == QStringList{QStringLiteral("B1"), QStringLiteral("C2"),
                                     QStringLiteral("L3"), QStringLiteral("OS4"),
                                     QStringLiteral("SS5"), QStringLiteral("T6")};
    auto explained = true;
    for (const auto& label : warned) {
        explained = explained && selectPart(list, label) && problem->isVisible()
            && problem->text().contains(QStringLiteral("cannot be worked out"));
    }
    editor.flush();
    const auto untouched = commits == 0 && deckText == original;
    // The balun's ratio box: its least is 0.01, not 0; a value typed in replaces the deck's.
    selectPart(list, QStringLiteral("B1"));
    const auto least = value->minimum() == 0.01;
    // Typed as 0, it holds at its least; entered, that is the ratio written.
    value->setFocus();
    value->selectAll();
    QTest::keyClicks(value, QStringLiteral("0"));
    QTest::keyClick(value, Qt::Key_Return);
    application.processEvents();
    const auto ratioFixed = commits == 1 && deckText.find("CM NECWB match feedpoint balun 0.01:1\n") != std::string::npos
        && networkRow(list, QStringLiteral("B1")) >= 0
        && !list->item(networkRow(list, QStringLiteral("B1")))->text().endsWith(QStringLiteral(" ⚠"));
    // The shunt C's box likewise holds at 0.01 pF; the other lines stay as written.
    selectPart(list, QStringLiteral("C2"));
    const auto capacitorLeast = value->minimum() == 0.01 && value->decimals() == 2;
    const auto othersKept = deckText.find("shunt-c -5pF\n") != std::string::npos
        && deckText.find("q=0\n") != std::string::npos && deckText.find("length=-1m\n") != std::string::npos
        && deckText.find("z0=0 vf=1.5 length=1m\n") != std::string::npos
        && deckText.find("transformer -2:1\n") != std::string::npos;
    // Nothing left focused: hiding the page on the way out would end an edit and commit to
    // this test's locals after they are gone.
    value->clearFocus();
    editor.hide();

    const std::array checks{std::pair{"listed with warnings", listed}, std::pair{"explained", explained},
        std::pair{"untouched", untouched}, std::pair{"ratio least", least},
        std::pair{"ratio fixed", ratioFixed}, std::pair{"capacitor least", capacitorLeast},
        std::pair{"others kept", othersKept}};
    for (const auto& [name, passed] : checks) {
        if (passed) continue;
        std::fprintf(stderr, "feed bad values %s failed (%d commits, warned \"%s\", problem \"%s\", "
                             "min %g):\n%s\n", name, commits, qUtf8Printable(warned.join(QLatin1Char(' '))),
            qUtf8Printable(problem->text()), value->minimum(), deckText.c_str());
        return NECWB_SMOKE_FAILURE("feed bad values");
    }
    return 0;
}

auto solveSelector(QApplication& application) -> int
{
    // A deck that solves 14 MHz again after a load: the column shows one solve, the last by
    // default, and a compact selector picks another; an ordinary run shows no selector. Live
    // points solve the model as the deck ends, so they show only with the last solve.
    NECWB_SMOKE_STEP();
    {
        QWidget host;
        necwb::ui::ResultsController results(&host);
        auto* column = results.column();
        auto* hostLayout = new QHBoxLayout(&host);
        hostLayout->addWidget(results.fullView(), 1);
        hostLayout->addWidget(column);
        host.resize(1100, 900);
        host.show();
        application.processEvents();
        const auto resistance = [column] {
            const auto* found = column->findChild<QLabel*>(QStringLiteral("resultsResistance"));
            return found == nullptr ? QString{} : found->text();
        };
        auto* selector = column->findChild<necwb::ui::SolveSelector*>(QStringLiteral("resultsSolve"));
        auto* frequency = column->findChild<QComboBox*>(QStringLiteral("resultsFrequency"));
        necwb::analysis::AnalysisResult run;
        const auto feed = [](double frequencyMHz, double ohms, int solve) {
            necwb::analysis::FeedpointResult point{frequencyMHz, 1, 4, {1.0, 0.0},
                {1.0 / ohms, 0.0}, {ohms, 0.0}, 0.5 / ohms};
            point.solve = solve;
            return point;
        };
        run.feedpoints = {feed(13.5, 65.0, 0), feed(14.0, 72.0, 0), feed(14.5, 79.0, 0),
            feed(14.0, 172.0, 1)};
        run.solveChanges = {{}, {"LD", "EX"}};
        results.setResults(necwb::ui::ResultData::make(run), QStringLiteral("two-solves"), {});
        application.processEvents();
        const auto lastByDefault = selector != nullptr && selector->isVisibleTo(column)
            && selector->count() == 2 && selector->currentIndex() == 1
            && selector->itemText(1) == QStringLiteral("Solve 2 · after LD, EX")
            && results.selectedSolve() == 1 && results.data()->result().feedpoints.size() == 1
            && frequency->count() == 1 && resistance().startsWith(QStringLiteral("172"));
        // The box stays as narrow as "Solve 9/9", whatever its list holds.
        const auto compact = selector != nullptr
            && selector->sizeHint().width() < selector->fontMetrics().horizontalAdvance(
                selector->itemText(1)) + 40;
        if (selector != nullptr) selector->setCurrentIndex(0);
        application.processEvents();
        const auto firstPicked = results.selectedSolve() == 0
            && results.data()->result().feedpoints.size() == 3 && frequency->count() == 3
            && frequency->currentData().toDouble() == 14.0
            && resistance().startsWith(QStringLiteral("72"));
        results.setResults(necwb::ui::ResultData::make(run), QStringLiteral("two-solves"), {});
        const auto choiceKept = results.selectedSolve() == 0;
        necwb::analysis::AnalysisResult point;
        point.feedpoints = {feed(14.0, 100.0, 0)};
        results.setLivePoint(point, 14.0);
        application.processEvents();
        const auto liveHiddenOnEarlierSolve = resistance().startsWith(QStringLiteral("72"));
        results.setSolve(1);
        application.processEvents();
        const auto liveOnLastSolve = resistance().startsWith(QStringLiteral("100"));
        results.setResults(necwb::ui::ResultData::make(
            necwb::analysis::resultForSolve(run, 0)), QStringLiteral("one-solve"), {});
        application.processEvents();
        const auto ordinaryHidden = selector != nullptr && !selector->isVisibleTo(column)
            && results.data()->result().feedpoints.size() == 3;

        // Run Review shows the same selector, at the last solve.
        QTemporaryDir reviewDirectory;
        QFile reviewOutput(QDir(reviewDirectory.path()).filePath(QStringLiteral("model.out")));
        const auto written = reviewOutput.open(QIODevice::WriteOnly) && reviewOutput.write(
            " FREQUENCY : 1.4000E+01 MHz\n"
            " ANTENNA INPUT PARAMETERS\n"
            " 1 4 1.0E+00 0.0E+00 1.0E-02 0.0E+00 7.2E+01 0.0E+00 0 0 5.0E-03\n"
            "\n"
            "  DATA CARD No:   4 LD   0     1     4     4  1.00000E+02\n"
            " FREQUENCY : 1.4000E+01 MHz\n"
            " ANTENNA INPUT PARAMETERS\n"
            " 1 4 1.0E+00 0.0E+00 5.0E-03 0.0E+00 1.72E+02 0.0E+00 0 0 2.5E-03\n"
            "\n") > 0;
        reviewOutput.close();
        necwb::ui::AnalysisRunRecord record;
        record.directory = reviewDirectory.path();
        necwb::ui::RunReviewWindow review;
        const auto reviewLoaded = written && review.showRun(record, QStringLiteral("active.nec"));
        application.processEvents();
        auto* reviewSolve = review.findChild<necwb::ui::SolveSelector*>(
            QStringLiteral("runReviewSolve"));
        const auto reviewSelector = reviewLoaded && reviewSolve != nullptr
            && reviewSolve->isVisibleTo(&review) && reviewSolve->currentIndex() == 1
            && reviewSolve->itemText(1) == QStringLiteral("Solve 2 · after LD");
        review.close();

        const std::array checks{std::pair{"last by default", lastByDefault},
            std::pair{"compact", compact}, std::pair{"first picked", firstPicked},
            std::pair{"choice kept", choiceKept},
            std::pair{"live hidden on an earlier solve", liveHiddenOnEarlierSolve},
            std::pair{"live on the last solve", liveOnLastSolve},
            std::pair{"ordinary run hidden", ordinaryHidden},
            std::pair{"run review selector", reviewSelector}};
        for (const auto& [name, passed] : checks) {
            if (passed) continue;
            std::fprintf(stderr, "solve selector %s failed: R \"%s\", solve %d\n", name,
                qUtf8Printable(resistance()), results.selectedSolve());
            return NECWB_SMOKE_FAILURE("solve selector");
        }
        QSettings{}.remove(QStringLiteral("resultsColumn"));
    }
    return 0;
}

auto statusMessage(QApplication& application) -> int
{
    // A temporary status message, such as "Live: 14 MHz solved in 0.12 s", is painted over the
    // file name's place and gives it back when it ends.
    NECWB_SMOKE_STEP();
    {
        QMainWindow window;
        auto* bar = new necwb::ui::WorkbenchStatusBar(&window);
        window.setStatusBar(bar);
        bar->setFileStatus(QStringLiteral("model.nec"), {});
        window.resize(900, 300);
        window.show();
        application.processEvents();
        const auto render = [bar] {
            QImage image(bar->size(), QImage::Format_RGB32);
            image.fill(Qt::white);
            bar->render(&image);
            return image;
        };
        const auto without = render();
        const QString message = QStringLiteral("Live: 14 MHz solved in 0.12 s");
        bar->showMessage(message, 5000);
        application.processEvents();
        const auto with = render();
        auto* file = bar->findChild<QLabel*>(QStringLiteral("statusFile"));
        const auto shown = file != nullptr && bar->currentMessage() == message && with != without
            && !file->isVisible();
        bar->clearMessage();
        application.processEvents();
        const auto restored = file != nullptr && file->isVisible() && render() == without;
        if (!shown || !restored) {
            std::fprintf(stderr, "status message shown %d, file restored %d\n", shown, restored);
            return NECWB_SMOKE_FAILURE("status message");
        }
    }
    return 0;
}

}

auto resultsSteps() -> std::vector<SmokeStep>
{
    return {
        {"frequency stepping", [](QApplication&) { return checkFrequencyStepping(); }},
        {"lone point marker", [](QApplication&) { return checkLonePointMarker(); }},
        {"quick sweep needs one configuration", [](QApplication&) { return checkQuickSweepNeedsOneConfiguration(); }},
        {"live shutdown and empty results", [](QApplication& application) { return checkLiveShutdownAndEmptyResults(application); }},
        {"display formatting", &displayFormatting},
        {"sweep plots", &sweepPlots},
        {"currents antenna view", &currentsAntennaView},
        {"3D pattern centred on the antenna", &patternCentredOnAntenna},
        {"overlay pattern matching", &overlayPatternMatching},
        {"current paths and radiation views", &currentsAndRadiation},
        {"results column", &resultsColumn},
        {"Smith chart", &smithChart},
        {"measured file", &measuredFile},
        {"Smith chart range and zoom", &smithRangeAndZoom},
        {"feed system planes", &feedSystemPlanes},
        {"feed planes tuning", &feedPlanesTuning},
        {"feed system page", &feedSystemPage},
        {"matching path and drag", &matchingPathAndDrag},
        {"matching drag safety", &matchingDragSafety},
        {"feed chart interaction", &feedChartInteraction},
        {"feed presentation", &feedPresentation},
        {"feed positions", &feedPositions},
        {"feed distance units", &feedDistanceUnits},
        {"feed network list", &feedNetworkList},
        {"feed page layout", &feedPageLayout},
        {"feed bad values", &feedBadValues},
        {"matching network page", &matchingNetworkPage},
        {"feed chain in the main window", [](QApplication& application) { return feedChainInMainWindow(application); }},
        {"network strip after runs", [](QApplication& application) { return stripAfterRuns(application); }},
        {"solve selector", &solveSelector},
        {"status message", &statusMessage},
    };
}
