// Plot smoke tests, group validation (necwb_plot_tests --group validation): Average Gain Test
// results, convergence and a study that solves, an archived Average Gain Test.
#include "PlotSmokeSupport.h"
#include "SolverResultChecks.h"

namespace {

auto averageGainResults(QApplication& application) -> int
{
    auto result = sampleResult();
    necwb::ui::AverageGainResultsView averageGainResults;
    QAction runAverageGain(QStringLiteral("Run Average Gain Test"), &averageGainResults);
    auto averageGainTriggered = false;
    QObject::connect(&runAverageGain, &QAction::triggered,
        [&averageGainTriggered] { averageGainTriggered = true; });
    averageGainResults.setRunAction(&runAverageGain);
    averageGainResults.resize(700, 420);
    averageGainResults.setResult(necwb::analysis::assessAverageGain(0.98, 1.0), 14.1,
        necwb::analysis::AverageGainEnvironment::FreeSpace, 4.0,
        QStringLiteral("Model: test.nec · Run: AGT"));
    averageGainResults.show();
    application.processEvents();
    auto* averageGainTable = averageGainResults.findChild<QTableWidget*>();
    auto* runAverageGainButton = averageGainResults.findChild<QToolButton*>(
        QStringLiteral("runAverageGainFromValidationButton"));
    if (runAverageGainButton != nullptr) runAverageGainButton->click();
    if (averageGainTable == nullptr || averageGainTable->item(1, 1) == nullptr
        || averageGainTable->item(1, 1)->text() != QStringLiteral("0.980")
        || runAverageGainButton == nullptr || !averageGainTriggered) {
        return NECWB_SMOKE_FAILURE("average gain results");
    }
    QImage averageGainImage(averageGainResults.size(), QImage::Format_ARGB32_Premultiplied);
    averageGainImage.fill(Qt::transparent);
    QPainter averageGainPainter(&averageGainImage);
    averageGainResults.render(&averageGainPainter);
    averageGainPainter.end();
    return 0;
}

auto convergence(QApplication& application) -> int
{
    necwb::ui::ConvergenceWorkspace convergence;
    convergence.resize(900, 620);
    convergence.show();
    application.processEvents();
    auto* runConvergence = convergence.findChild<QPushButton*>(
        QStringLiteral("runConvergenceStudyButton"));
    auto* convergenceHistoricalBanner = convergence.findChild<QWidget*>(
        QStringLiteral("convergenceHistoricalBanner"));
    auto* convergenceReturn = convergence.findChild<QPushButton*>(
        QStringLiteral("convergenceReturnToCurrentWorkButton"));
    const auto convergenceHistoryControlsValid = runConvergence != nullptr
        && runConvergence->text() == QStringLiteral("Run Convergence Study")
        && convergenceHistoricalBanner != nullptr && !convergenceHistoricalBanner->isVisible()
        && convergenceReturn != nullptr;
    if (!convergenceHistoryControlsValid)
        return NECWB_SMOKE_FAILURE("convergence history controls");
    convergence.setContext(QStringLiteral("GW 1 1 0 0 0 0.001 0 0 0.00000001\n"
                                          "GE 0\n"
                                          "EX 0 1 1 0 1 0\n"
                                          "FR 0 1 0 0 1 0\n"
                                          "EN\n"),
        QStringLiteral("tiny-wire.nec"), QStringLiteral("nec2"),
        QCoreApplication::applicationFilePath(), 120, true);
    runConvergence->click();
    application.processEvents();
    application.processEvents();
    auto* convergenceResults = convergence.findChild<QTableWidget*>(
        QStringLiteral("convergenceResultsTable"));
    auto* convergenceAssessmentDetail = convergence.findChild<QLabel*>(
        QStringLiteral("convergenceAssessmentDetail"));
    const auto* convergenceAssessment = convergenceResults == nullptr
        ? nullptr : convergenceResults->item(0, 7);
    if (convergenceAssessment == nullptr
        || convergenceAssessment->text() != QStringLiteral("Not run — segment < 0.001 λ")
        || !convergenceAssessment->toolTip().contains(QStringLiteral("0.001 wavelength"))
        || convergenceAssessment->icon().isNull() || convergenceAssessmentDetail == nullptr) {
        return NECWB_SMOKE_FAILURE("convergence compact assessment");
    }
    convergenceResults->selectRow(0);
    application.processEvents();
    if (!convergenceAssessmentDetail->isVisible()
        || !convergenceAssessmentDetail->text().contains(QStringLiteral("0.001 wavelength"))) {
        return NECWB_SMOKE_FAILURE("convergence assessment detail");
    }
    QImage convergenceImage(convergence.size(), QImage::Format_ARGB32_Premultiplied);
    convergenceImage.fill(Qt::transparent);
    QPainter convergencePainter(&convergenceImage);
    convergence.render(&convergencePainter);
    convergencePainter.end();
    const auto passed = convergenceHistoryControlsValid;
    if (!passed) return NECWB_SMOKE_FAILURE("final integrated smoke state");
    return 0;
}

// A convergence study whose steps solve through the shared solve step: each step's record and
// assessment when the report has a feedpoint, lacks one, or the solver fails.
auto convergenceSolves(QApplication& application) -> int
{
    NECWB_SMOKE_STEP();
    const auto study = [&application](const QByteArray& mode) {
        setFakeSolverMode(mode);
        necwb::ui::ConvergenceWorkspace convergence;
        convergence.resize(900, 620);
        convergence.show();
        application.processEvents();
        convergence.setContext(QStringLiteral("GW 1 21 0 -5 0 0 5 0 0.001\nGE 0\n"
                                              "EX 0 1 11 0 1 0\nFR 0 1 0 0 14 0\nEN\n"),
            QStringLiteral("dipole.nec"), QStringLiteral("nec2"),
            QCoreApplication::applicationFilePath(), 60, true);
        auto* runButton = convergence.findChild<QPushButton*>(
            QStringLiteral("runConvergenceStudyButton"));
        auto* table = convergence.findChild<QTableWidget*>(
            QStringLiteral("convergenceResultsTable"));
        QStringList assessments;
        if (runButton == nullptr || table == nullptr) return assessments;
        runButton->click();
        waitFor(application, 20000, [&convergence] { return !convergence.isRunning(); });
        for (auto row = 0; row < table->rowCount(); ++row)
            assessments << (table->item(row, 7) == nullptr ? QString{} : table->item(row, 7)->text());
        setFakeSolverMode({});
        return assessments;
    };
    const auto stepRecords = [] {
        QStringList statuses;
        for (const auto& record : necwb::ui::AnalysisRunStore{}.load()) {
            if (record.runType != QStringLiteral("convergence-step")
                || record.sourceFile != QStringLiteral("dipole.nec"))
                continue;
            statuses << record.status;
        }
        return statuses;
    };

    // The fake solver answers each step with the same feedpoint, so the study settles.
    const auto settled = study({});
    const auto settledRecords = stepRecords();
    const auto settledValid = settled.size() == 4
        && settled.front() == QStringLiteral("Baseline")
        && std::all_of(settled.begin() + 1, settled.end(), [](const QString& text) {
               return text == QStringLiteral("Within selected tolerances");
           })
        && settledRecords.size() == 4 && settledRecords.count(QStringLiteral("Completed")) == 4;
    // A report without a feedpoint, then a solver that exits with an error.
    const auto missing = study("empty");
    const auto failed = study("fail");
    const auto records = stepRecords();
    const auto failuresValid = missing == QStringList(4, QStringLiteral("No impedance result"))
        && failed == QStringList(4, QStringLiteral("Solver failed"))
        && records.size() == 12 && records.count(QStringLiteral("Failed")) == 8;
    if (!settledValid || !failuresValid) {
        qWarning() << "convergence solves" << settled << settledRecords << missing << failed
                   << records;
        return NECWB_SMOKE_FAILURE("convergence steps solved, missing a feedpoint and failed");
    }
    return 0;
}

auto archivedAverageGain(QApplication& application) -> int
{
    // An archived Average Gain Test shows the assessment stored in agt.json when it ran, even
    // where today's rules would classify the archived gain differently; an archive without
    // stored values (a version 1 display name parses too) is recalculated from its output.
    NECWB_SMOKE_STEP();
    {
        const auto archivedRun = [&](const QString& directory, const QByteArray& gainLine,
                                     const std::function<bool(const QString&)>& writeMetadata) {
            QFile output(QDir(directory).filePath(QStringLiteral("model.out")));
            const auto written = output.open(QIODevice::WriteOnly)
                && output.write(" AVERAGE POWER GAIN: " + gainLine
                       + " - SOLID ANGLE USED IN AVERAGING: (+4.0000)*PI STERADIANS\n") > 0;
            output.close();
            return written && writeMetadata(directory);
        };
        struct Shown {
            bool loaded{};
            QString classification, gain, frequency, environment, solidAngle, status;
        };
        const auto review = [&](const QString& directory) {
            necwb::ui::AnalysisRunRecord record;
            record.directory = directory;
            record.runType = QStringLiteral("average-gain-test");
            necwb::ui::RunReviewWindow window;
            Shown shown;
            shown.loaded = window.showRun(record, QStringLiteral("active.nec"));
            application.processEvents();
            const necwb::ui::AverageGainResultsView* view = nullptr;
            for (const auto* child : window.findChildren<QWidget*>())
                if (const auto* found = dynamic_cast<const necwb::ui::AverageGainResultsView*>(child))
                    view = found;
            const auto* table = view != nullptr ? view->findChild<QTableWidget*>() : nullptr;
            const auto cell = [table](int row) {
                return table != nullptr ? table->item(row, 1)->text() : QString{};
            };
            shown.classification = cell(0);
            shown.gain = cell(1);
            shown.frequency = cell(5);
            shown.environment = cell(6);
            shown.solidAngle = cell(7);
            if (const auto* label = window.findChild<QLabel*>(QStringLiteral("runReviewStatus")))
                shown.status = label->text();
            window.close();
            return shown;
        };
        const auto writeJson = [](const QString& directory, const QByteArray& json) {
            return necwb::ui::writeFile(QDir(directory).filePath(QStringLiteral("agt.json")), json);
        };

        // Version 1 stored the display name; recalculating 0.5 would give Questionable.
        QTemporaryDir versionOne;
        const auto versionOneWritten = archivedRun(versionOne.path(), "5.00000E-01",
            [&](const QString& directory) {
                return writeJson(directory, R"({"version": 1, "frequencyMHz": 7.1,
                    "environment": "free-space", "expectedGain": 1.0, "averagePowerGain": 0.5,
                    "normalizedGain": 0.5, "gainAdjustmentDb": 3.0103, "classification": "Pass",
                    "solidAnglePi": 4.0})");
            });
        const auto storedV1 = review(versionOne.path());

        // Version 2, as the AGT writes it now; recalculating would give Questionable (0.25).
        QTemporaryDir versionTwo;
        const auto versionTwoWritten = archivedRun(versionTwo.path(), "5.00000E-01",
            [](const QString& directory) {
                return necwb::ui::writeAverageGainArchive(directory, 14.1,
                    necwb::analysis::AverageGainEnvironment::PerfectGround,
                    necwb::analysis::AverageGainAssessment{0.5, 2.0, 0.95, 0.2228,
                        necwb::analysis::AverageGainClassification::Usable});
            });
        const auto storedV2 = review(versionTwo.path());

        // Only the frequency and environment, as written when a test starts.
        QTemporaryDir older;
        const auto olderWritten = archivedRun(older.path(), "9.97119E-01",
            [](const QString& directory) {
                return necwb::ui::writeAverageGainArchive(directory, 21.2,
                    necwb::analysis::AverageGainEnvironment::FreeSpace);
            });
        const auto recalculated = review(older.path());

        const auto storedRead = QStringLiteral("Archived Average Gain Test · read-only");
        const std::array checks{
            std::pair{"version 1 stored", versionOneWritten && storedV1.loaded
                && storedV1.classification == QStringLiteral("Pass")
                && storedV1.gain == necwb::ui::formatDecimal(0.5)
                && storedV1.frequency.startsWith(necwb::ui::formatDecimal(7.1))
                && storedV1.solidAngle.startsWith(necwb::ui::formatDecimal(4.0))
                && storedV1.status == storedRead},
            std::pair{"version 2 stored", versionTwoWritten && storedV2.loaded
                && storedV2.classification == QStringLiteral("Usable")
                && storedV2.gain == necwb::ui::formatDecimal(0.5)
                && storedV2.frequency.startsWith(necwb::ui::formatDecimal(14.1))
                && storedV2.environment.startsWith(QStringLiteral("Perfect ground"))
                && storedV2.solidAngle == QStringLiteral("Not reported")
                && storedV2.status == storedRead},
            std::pair{"recalculated", olderWritten && recalculated.loaded
                && recalculated.classification == QStringLiteral("Pass")
                && recalculated.gain == necwb::ui::formatDecimal(0.997119)
                && recalculated.frequency.startsWith(necwb::ui::formatDecimal(21.2))
                && recalculated.status.contains(QStringLiteral("recalculated"))}};
        for (const auto& [name, passed] : checks) {
            if (passed) continue;
            std::fprintf(stderr, "archived AGT %s failed: %s / %s / %s / %s / %s\n", name,
                qUtf8Printable(storedV1.classification), qUtf8Printable(storedV2.classification),
                qUtf8Printable(recalculated.classification), qUtf8Printable(storedV2.solidAngle),
                qUtf8Printable(recalculated.status));
            return NECWB_SMOKE_FAILURE("archived AGT");
        }
    }
    return 0;
}

}

auto validationSteps() -> std::vector<SmokeStep>
{
    return {
        {"average gain results", &averageGainResults},
        {"convergence", &convergence},
        {"convergence study solves", &convergenceSolves},
        {"archived Average Gain Test", &archivedAverageGain},
    };
}
