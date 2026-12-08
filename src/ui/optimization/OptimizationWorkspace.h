#pragma once

#include "analysis/AnalysisResult.h"
#include "analysis/AdaptiveSearch.h"
#include "analysis/DifferentialEvolutionSearch.h"
#include "analysis/NelderMeadSearch.h"
#include "analysis/OptimizationBaseline.h"
#include "analysis/OptimizationObjective.h"
#include "analysis/OptimizationPreset.h"
#include "model/ModelSetup.h"
#include "nec/NecSymbolResolver.h"
#include "ui/analysis/AnalysisRunStore.h"
#include "ui/optimization/CandidateEvaluator.h"

#include <QString>
#include <QWidget>

#include <array>
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <unordered_map>
#include <vector>

class QComboBox;
class QDialog;
class QDoubleSpinBox;
class QGroupBox;
class QJsonObject;
class QHBoxLayout;
class QLabel;
class QListWidget;
class QPoint;
class QProgressBar;
class QPushButton;
class QSplitter;
class QSpinBox;
class QTableWidget;
class QTabWidget;

namespace necwb::ui {

class CandidatePlotsView;
class OptimizationComparePanel;
class SweepPlotsView;

class OptimizationWorkspace final : public QWidget {
public:
    explicit OptimizationWorkspace(QWidget* parent = nullptr);
    ~OptimizationWorkspace() override;

    void setContext(QString source, QString sourceFile, QString backend,
        QString executable, int timeoutSeconds, bool modelValid);
    void setModelValid(bool valid);
    // Forgets the candidates, for a model newly opened or started.
    void clearStudy();
    void setExternalRunActive(bool active);
    void setRunsChangedCallback(std::function<void()> callback);
    // The search range of a variable ticked Use; nothing for one the search leaves alone.
    [[nodiscard]] auto variableRange(const QString& name) const
        -> std::optional<std::pair<double, double>>;
    void setVariableRange(const QString& name, double minimum, double maximum);
    // Called when a variable's Use, minimum or maximum is edited here.
    void setVariableRangesChangedCallback(std::function<void()> callback);
    void setRunningChangedCallback(std::function<void()> callback);
    void setReturnToCurrentWorkCallback(std::function<void()> callback);
    void setParameterizationHelpCallback(std::function<void()> callback);
    void setApplyParameterCallback(
        std::function<bool(std::vector<std::pair<QString, double>>)> callback);
    void setApplyAndRunCallback(
        std::function<bool(std::vector<std::pair<QString, double>>)> callback);
    void setBaselineRunCallback(std::function<bool(
        const analysis::FrequencyPlan&, const analysis::OptimizationObjectiveSpec&)> callback);
    void setCancelBaselineRunCallback(std::function<void()> callback);
    void setFindMaximumGainCallback(std::function<bool(double)> callback);
    void setLatestAnalysisResult(const analysis::AnalysisResult& result);
    void setOptimizationBaseline(const AnalysisRunRecord& record,
        const analysis::AnalysisResult& result);
    void finishOptimizationBaseline(bool succeeded, QString detail = {});
    auto loadSession(const QString& sessionId) -> bool;
    void leaveHistoricalSession();
    [[nodiscard]] auto isRunning() const noexcept -> bool;
    void restoreCandidateDetailsWindow();
    void cancel();
    void cancelAndWait();

protected:
    // Below the width of the setup and results side by side, they stack and the view
    // scrolls vertically instead of sideways.
    void resizeEvent(QResizeEvent* event) override;

private:
    enum class FrequencyMode {
        ModelSweep,
        Explicit,
        Continuous
    };

    enum class SearchMethod {
        ParameterSweep,
        Adaptive,
        NelderMead,
        DifferentialEvolution
    };

    struct FrequencySelectionState {
        FrequencyMode mode{FrequencyMode::ModelSweep};
        std::vector<double> explicitFrequenciesMHz;
        double continuousStartMHz{};
        double continuousStopMHz{};
        double continuousStepMHz{};
    };

    struct StudySetup {
        struct VariableRange {
            QString name;
            double resolvedValue{};
            double minimum{};
            double maximum{};
            double tolerance{0.01};
        };

        SearchMethod searchMethod{SearchMethod::ParameterSweep};
        QString variable;
        double minimum{};
        double maximum{};
        int candidateLimit{};
        double scoreTolerance{};
        int populationSize{};
        int maximumGenerations{};
        double mutationFactor{};
        double crossoverRate{};
        int randomSeed{};
        std::vector<VariableRange> variables;
        FrequencySelectionState frequencySelection;
        std::vector<double> frequenciesMHz;
        analysis::OptimizationObjectiveSpec objective;
    };

    struct Candidate {
        double value{};
        std::vector<double> values;
        int row{};
        AnalysisRunRecord record;
        std::vector<analysis::FeedpointResult> feedpoints;
        std::vector<analysis::RadiationSample> radiation;
        std::optional<analysis::OptimizationObjectiveResult> evaluation;
        std::optional<analysis::OptimizationObjectiveResult> availableMeasurements;
        bool analysisLoaded{};
        int refinementRound{};
        QString trialRole;
        QString failureDetail;
    };

    void buildHistoricalBanner();
    void buildConfigurationPanel();
    [[nodiscard]] auto buildSearchSection(QWidget* parent) -> QGroupBox*;
    [[nodiscard]] auto buildFrequencySection(QWidget* parent) -> QGroupBox*;
    [[nodiscard]] auto buildObjectiveSection(QWidget* parent) -> QGroupBox*;
    [[nodiscard]] auto buildStudyHeader() -> QHBoxLayout*;
    [[nodiscard]] auto buildResultsPanel() -> QWidget*;
    void buildCandidateDetailsWindow();
    void connectObjectiveSignals();
    void connectSearchSignals();
    void connectFrequencySignals();
    void connectResultSignals();
    void populateVariables(const nec::SymbolResolution& resolution);
    void fitVariablesTableHeight();
    [[nodiscard]] auto selectedVariables() const
        -> std::vector<StudySetup::VariableRange>;
    [[nodiscard]] auto candidateDescription(const Candidate& candidate) const -> QString;
    void updateObjectiveControls();
    void applySelectedObjectivePreset();
    void updateObjectivePresetControls();
    void markObjectiveCustom();
    void updateLatestPatternPeakControls();
    void updateDirectionalSeedState();
    void setDirection(analysis::DirectionalEvaluationMode mode, double thetaDegrees,
        double phiDegrees);
    [[nodiscard]] auto seedDirectionFromLatestPattern() -> bool;
    void setLatestRadiation(std::vector<analysis::RadiationSample> radiation);
    [[nodiscard]] auto latestPatternPeak(analysis::RadiationComponent component,
        double frequencyMHz) -> const std::optional<analysis::RadiationPeak>&;
    [[nodiscard]] auto latestTrackedCutMetrics(analysis::RadiationComponent component,
        analysis::DirectionalEvaluationMode mode, double cutAngleDegrees)
        -> const std::vector<analysis::RadiationFrequencyMetric>&;
    [[nodiscard]] auto directionalPresetRequiresSetup() const -> bool;
    void chooseDirectionStrategy();
    void useLatestPatternPeak();
    void updateFrequencyControls();
    void updateSearchMethodControls();
    void updateSetupSummaries();
    void updateWorkload();
    void showCandidateDetails(int row);
    void updateCandidateDetails(int row);
    void resetCandidateDetails();
    void updateCandidateActionState();
    void showCandidateContextMenu(const QPoint& position);
    void sortCandidateTable(int column);
    void applyCandidateSort();
    [[nodiscard]] auto candidateIndexAtTableRow(int row) const -> int;
    [[nodiscard]] auto tableRowForCandidateIndex(int candidateIndex) const -> int;
    [[nodiscard]] auto candidateParameterValues(int row) const
        -> std::vector<std::pair<QString, double>>;
    void applyCandidate(int row, bool runAfterApply);
    // True when the model is as the study ran on it, apart from the optimized values, or
    // when asked, listing what differs, the person applies anyway.
    auto confirmApplyToChangedModel() -> bool;
    void updateCandidateRowToolTip(int row);
    auto ensureCandidateAnalysisLoaded(Candidate& candidate) -> bool;
    void updateCandidatePlots();
    void updateComparisonCandidate();
    void updateBaselineState();
    void requestOptimizationStart();
    [[nodiscard]] auto baselineRequirements(const StudySetup& setup) const
        -> analysis::OptimizationBaselineRequirements;
    void updateReadiness();
    [[nodiscard]] auto readinessBlocker(const StudySetup& setup) const -> QString;
    // Why a checked variable that sets a whole-number field cannot be varied this way, or empty.
    [[nodiscard]] auto wholeNumberBlocker(const StudySetup& setup) const -> QString;
    void populateModelFrequencies(const model::FrequencyDefinition& frequency);
    void setExplicitFrequencies(const std::vector<double>& frequenciesMHz);
    void addExplicitFrequency(double frequencyMHz);
    void removeSelectedFrequencies();
    void clearExplicitFrequencies();
    void chooseAmateurBands();
    void pasteExplicitFrequencies();
    void editFrequencySetup();
    void editObjectiveSetup();
    void restoreObjectiveSetup(const analysis::OptimizationObjectiveSpec& objective);
    void startSweep();
    void cancelSweep();
    void startNextCandidate();
    [[nodiscard]] auto prepareNextSearchCandidates() -> bool;
    void appendCandidate(double value, int refinementRound = 0,
        QString trialRole = {});
    void appendCandidate(std::vector<double> values, int refinementRound,
        QString trialRole);
    void finishCurrentCandidate(CandidateEvaluationResult result);
    void finishSweep();
    void saveSessionCompletionMetadata();
    auto writeCandidateMetadata(const Candidate& candidate) -> bool;
    // The study's search, objective and frequency settings added to metadata's own fields.
    [[nodiscard]] auto studyMetadata(const StudySetup& setup, QJsonObject metadata) const
        -> QJsonObject;
    void setCandidateStatus(int row, const QString& status);
    [[nodiscard]] auto selectedObjective() const -> analysis::OptimizationObjectiveSpec;
    [[nodiscard]] auto selectedObjectivePreset() const -> analysis::OptimizationPresetId;
    [[nodiscard]] auto selectedFrequencyMode() const -> FrequencyMode;
    [[nodiscard]] auto selectedSearchMethod() const -> SearchMethod;
    [[nodiscard]] auto selectedFrequencyPlan() const -> analysis::FrequencyPlan;
    [[nodiscard]] auto explicitFrequencies() const -> std::vector<double>;
    [[nodiscard]] auto currentStudySetup() const -> StudySetup;
    [[nodiscard]] auto captureFrequencySelection() const -> FrequencySelectionState;
    void restoreFrequencySelection(const FrequencySelectionState& state);
    [[nodiscard]] static auto isMultivariable(SearchMethod method) noexcept -> bool;
    [[nodiscard]] auto searchMethodName(SearchMethod method) const -> QString;
    [[nodiscard]] static auto searchMethodId(SearchMethod method) -> QString;
    [[nodiscard]] auto currentSearchIteration() const noexcept -> int;
    [[nodiscard]] auto currentStopReasonId() const -> QString;
    [[nodiscard]] auto bestBoundaryDescription() const -> QString;

    QTableWidget* variablesTable_{};
    QWidget* parameterSettings_{};
    QComboBox* objectivePresetControl_{};
    QDoubleSpinBox* presetSwrLimitControl_{};
    QLabel* presetSwrLimitLabel_{};
    QTableWidget* objectiveCriteriaTable_{};
    QDoubleSpinBox* swrWeightControl_{};
    QDoubleSpinBox* resistanceWeightControl_{};
    QDoubleSpinBox* resistanceTargetControl_{};
    QDoubleSpinBox* reactanceWeightControl_{};
    QDoubleSpinBox* reactanceTargetControl_{};
    QDoubleSpinBox* forwardGainWeightControl_{};
    QDoubleSpinBox* frontToBackWeightControl_{};
    QDoubleSpinBox* frontToRearWeightControl_{};
    std::array<QComboBox*, 6> objectiveGoalControls_{};
    std::array<QDoubleSpinBox*, 6> objectiveValueControls_{};
    std::array<QComboBox*, 6> objectiveAggregationControls_{};
    QPushButton* resetObjectiveDefaultsButton_{};
    QLabel* directionSetupSummaryLabel_{};
    QWidget* directionSetupPanel_{};
    QLabel* directionSetupLabel_{};
    QPushButton* directionSetupButton_{};
    QPushButton* findMaximumGainButton_{};
    QComboBox* radiationComponentControl_{};
    QComboBox* frontToRearRegionControl_{};
    QPushButton* useLatestPatternPeakButton_{};
    QLabel* latestPatternPeakLabel_{};
    QWidget* latestPatternPeakPanel_{};
    QLabel* latestPatternPeakFieldLabel_{};
    QLabel* radiationComponentLabel_{};
    QLabel* frontToRearRegionLabel_{};
    QComboBox* frequencyModeControl_{};
    QWidget* explicitFrequencyPanel_{};
    QWidget* continuousFrequencyPanel_{};
    QListWidget* frequencyTable_{};
    QDoubleSpinBox* frequencyEntryControl_{};
    QPushButton* addFrequencyButton_{};
    QPushButton* removeFrequencyButton_{};
    QPushButton* pasteFrequencyButton_{};
    QPushButton* clearFrequencyButton_{};
    QPushButton* addAmateurBandButton_{};
    QDoubleSpinBox* continuousStartControl_{};
    QDoubleSpinBox* continuousStopControl_{};
    QDoubleSpinBox* continuousStepControl_{};
    QLabel* workloadLabel_{};
    QLabel* frequencySummaryLabel_{};
    QPushButton* editFrequencyButton_{};
    QDialog* frequencyDialog_{};
    QSpinBox* pointsControl_{};
    QComboBox* searchMethodControl_{};
    QLabel* searchBudgetLabel_{};
    QLabel* adaptiveScoreToleranceLabel_{};
    QSpinBox* adaptiveMaximumEvaluationsControl_{};
    QDoubleSpinBox* adaptiveScoreToleranceControl_{};
    QWidget* differentialEvolutionSettings_{};
    QSpinBox* differentialEvolutionPopulationControl_{};
    QSpinBox* differentialEvolutionGenerationControl_{};
    QDoubleSpinBox* differentialEvolutionMutationControl_{};
    QDoubleSpinBox* differentialEvolutionCrossoverControl_{};
    QDoubleSpinBox* differentialEvolutionScoreToleranceControl_{};
    QSpinBox* differentialEvolutionSeedControl_{};
    QDoubleSpinBox* referenceImpedanceControl_{};
    QLabel* studySummaryLabel_{};
    QLabel* objectiveSummaryLabel_{};
    QLabel* objectiveWarningLabel_{};
    QLabel* objectiveExplanationLabel_{};
    QLabel* directionalFrequencyNote_{};
    QPushButton* editObjectiveButton_{};
    QDialog* objectiveDialog_{};
    QPushButton* runButton_{};
    QPushButton* cancelButton_{};
    QPushButton* applyBestButton_{};
    QProgressBar* progress_{};
    QLabel* statusLabel_{};
    QLabel* bestLabel_{};
    QWidget* configurationPanel_{};
    QTableWidget* resultsTable_{};
    CandidatePlotsView* candidatePlots_{};
    OptimizationComparePanel* comparePanel_{};
    QDialog* candidateDetailsWindow_{};
    QLabel* candidateDetailLabel_{};
    QTableWidget* candidateDetailsTable_{};
    QTabWidget* candidateDetailViews_{};
    QPushButton* applyCandidateButton_{};
    QPushButton* applyCandidateAndRunButton_{};
    QWidget* historicalBanner_{};
    QLabel* historicalBannerTitle_{};
    QPushButton* returnToCurrentWorkButton_{};
    CandidateEvaluator* evaluator_{};
    AnalysisRunStore runStore_;
    std::function<void()> runsChangedCallback_;
    std::function<void()> variableRangesChangedCallback_;
    std::function<void()> runningChangedCallback_;
    std::function<void()> returnToCurrentWorkCallback_;
    std::function<void()> parameterizationHelpCallback_;
    std::function<bool(std::vector<std::pair<QString, double>>)> applyParameterCallback_;
    std::function<bool(std::vector<std::pair<QString, double>>)> applyAndRunCallback_;
    std::function<bool(const analysis::FrequencyPlan&,
        const analysis::OptimizationObjectiveSpec&)> baselineRunCallback_;
    std::function<void()> cancelBaselineRunCallback_;
    std::function<bool(double)> findMaximumGainCallback_;
    std::vector<nec::SymbolDefinition> definitions_;
    // The variables that set a NEC whole-number field, such as a segment count, with that
    // field: no search but a sweep in whole-number steps can vary them.
    std::unordered_map<std::string, QString> wholeNumberFields_;
    // The last Parameter Sweep checked for whole-number steps, and why it cannot run.
    mutable std::pair<QString, QString> sweepStepsChecked_;
    std::vector<Candidate> candidates_;
    std::vector<double> modelFrequenciesMHz_;
    std::vector<analysis::RadiationSample> latestRadiation_;
    // Scanning a full radiation pattern is expensive and the objective controls refresh
    // many times per edit, so the last pattern-peak and tracked-cut results are kept
    // until the pattern or the query changes.
    struct LatestPatternPeak {
        analysis::RadiationComponent component{};
        double frequencyMHz{};
        std::optional<analysis::RadiationPeak> peak;
    };
    struct LatestTrackedCut {
        analysis::RadiationComponent component{};
        analysis::DirectionalEvaluationMode mode{};
        double cutAngleDegrees{};
        std::vector<analysis::RadiationFrequencyMetric> metrics;
    };
    std::optional<LatestPatternPeak> latestPatternPeakCache_;
    std::optional<LatestTrackedCut> latestTrackedCutCache_;
    analysis::DirectionalEvaluationMode directionalEvaluationMode_{
        analysis::DirectionalEvaluationMode::StrongestInAzimuthCut};
    double forwardThetaDegrees_{90.0};
    double forwardPhiDegrees_{};
    bool directionalObjectiveWasEnabled_{};
    bool directionSetupConfigured_{};
    bool directionSetupReady_{};
    bool maximumGainSearchRequested_{};
    bool maximumGainDirectionStale_{};
    bool applyingObjectivePreset_{};
    std::vector<double> activeFrequenciesMHz_;
    std::optional<AnalysisRunRecord> sessionRecord_;
    std::optional<AnalysisRunRecord> baselineRecord_;
    std::optional<analysis::AnalysisResult> baselineResult_;
    analysis::OptimizationBaselineCompatibility baselineCompatibility_;
    std::optional<FrequencySelectionState> activeFrequencySelection_;
    QSplitter* workspaceSplitter_{};
    QWidget* resultsPanel_{};
    QString source_;
    // The model as it is now, which source_ lags while a study runs, and as the study ran on it.
    QString latestSource_;
    QString studySource_;
    // The resolved deck and its fingerprint, computed once per source change in setContext;
    // readiness checks compare them with the baseline many times per edit.
    std::optional<std::string> resolvedDeck_;
    std::string modelFingerprint_;
    QString sourceFile_;
    QString backend_;
    QString executable_;
    QString selectedSymbol_;
    std::vector<StudySetup::VariableRange> activeVariables_;
    QString selectedValueSuffix_;
    analysis::OptimizationObjectiveSpec activeObjective_;
    // The configuration captured when the running study started.
    StudySetup activeSetup_;
    SearchMethod activeSearchMethod_{SearchMethod::ParameterSweep};
    int timeoutSeconds_{120};
    std::size_t candidateIndex_{};
    double bestScore_{};
    QString searchStopReason_;
    QString readinessMessage_;
    std::optional<analysis::AdaptiveVectorSearch> adaptiveVectorSearch_;
    std::optional<analysis::NelderMeadSearch> nelderMeadSearch_;
    std::optional<analysis::DifferentialEvolutionSearch> differentialEvolutionSearch_;
    int bestRow_{-1};
    int detailCandidateRow_{-1};
    int candidateSortColumn_{-1};
    Qt::SortOrder candidateSortOrder_{Qt::AscendingOrder};
    bool modelValid_{};
    // The deck changes the model between solves, which candidate decks cannot keep apart.
    bool solvesSeveralConfigurations_{};
    bool externalRunActive_{};
    bool cancelRequested_{};
    bool historicalSession_{};
    bool symbolsResolved_{};
    bool contextInitialized_{};
    bool preserveStudyOnNextContextUpdate_{};
    bool baselineRunInProgress_{};
    bool startAfterBaseline_{};
};

}
