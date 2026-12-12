#pragma once

#include "ui/analysis/AnalysisRunStore.h"
#include "ui/analysis/SolverRun.h"

#include <QString>
#include <QWidget>

#include <complex>
#include <functional>
#include <optional>
#include <vector>

class QDoubleSpinBox;
class QLabel;
class QProgressBar;
class QPushButton;
class QSpinBox;
class QTableWidget;

namespace necwb::ui {

class ConvergenceWorkspace final : public QWidget {
public:
    explicit ConvergenceWorkspace(QWidget* parent = nullptr);

    void setContext(QString source, QString sourceFile, QString backend,
        QString executable, int timeoutSeconds, bool modelValid);
    void setExternalRunActive(bool active);
    void setRunsChangedCallback(std::function<void()> callback);
    void setRunningChangedCallback(std::function<void()> callback);
    void setSummaryChangedCallback(std::function<void(const QString&)> callback);
    void setReturnToCurrentWorkCallback(std::function<void()> callback);
    [[nodiscard]] auto isRunning() const noexcept -> bool;
    auto loadSession(const QString& sessionId) -> bool;
    void leaveHistoricalSession();
    // Starts a study with the settings shown, once they have been seen or used for this
    // model; otherwise returns false so the view can be shown to set them.
    auto start() -> bool;
    void cancel();
    void cancelAndWait();
    // Also forgets that the settings were seen, as for a newly opened model.
    void clearResults();
    void markStale();

protected:
    void showEvent(QShowEvent* event) override;

private:
    struct Step {
        double scale{1.0};
        int totalSegments{};
        int row{};
        AnalysisRunRecord record;
        QString warning;
        std::optional<std::complex<double>> impedance;
        std::optional<double> peakGainDb;
        bool withinTolerance{};
    };

    void updateReadiness();
    void startStudy();
    void cancelStudy();
    void startNextStep();
    void finishCurrentStep(SolverRunResult run);
    void finishStudy();
    [[nodiscard]] auto stepExpectation() const -> analysis::SolveExpectation;
    auto writeStepMetadata(const Step& step) const -> bool;
    void populateStepResult(Step& step, const analysis::SolveOutcome& outcome);
    void setStepStatus(int row, const QString& status, const QString& detail = {},
        bool warning = false);
    void resetTable(int rows);

    QDoubleSpinBox* frequencyControl_{};
    QSpinBox* increaseControl_{};
    QSpinBox* levelsControl_{};
    QDoubleSpinBox* impedanceToleranceControl_{};
    QDoubleSpinBox* gainToleranceControl_{};
    QPushButton* runButton_{};
    QPushButton* cancelButton_{};
    QProgressBar* progress_{};
    QLabel* statusLabel_{};
    QLabel* conclusionLabel_{};
    QLabel* assessmentDetailLabel_{};
    QTableWidget* resultsTable_{};
    QWidget* historicalBanner_{};
    QLabel* historicalBannerTitle_{};
    QPushButton* returnToCurrentWorkButton_{};
    SolverRun* run_{};
    AnalysisRunStore runStore_;
    std::function<void()> runsChangedCallback_;
    std::function<void()> runningChangedCallback_;
    std::function<void(const QString&)> summaryChangedCallback_;
    std::function<void()> returnToCurrentWorkCallback_;
    std::vector<Step> steps_;
    std::optional<AnalysisRunRecord> sessionRecord_;
    QString source_;
    QString numericSource_;
    QString sourceFile_;
    QString backend_;
    QString executable_;
    int timeoutSeconds_{120};
    std::size_t stepIndex_{};
    bool modelValid_{};
    bool externalRunActive_{};
    bool cancelRequested_{};
    bool hasResults_{};
    bool settingsSeen_{};
    bool trackGain_{};
    bool modelChangedDuringRun_{};
    bool historicalSession_{};
};

}
