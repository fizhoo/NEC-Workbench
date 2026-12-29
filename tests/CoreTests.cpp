#include "analysis/SegmentCurrentDisplay.h"
#include "analysis/SolverCommand.h"
#include "analysis/AdaptiveSearch.h"
#include "analysis/AverageGainTest.h"
#include "analysis/DifferentialEvolutionSearch.h"
#include "analysis/FeedChain.h"
#include "analysis/MatchNetwork.h"
#include "analysis/FrequencyBands.h"
#include "analysis/FrequencyPlan.h"
#include "analysis/GainDirection.h"
#include "analysis/HistoricalOverlayCompatibility.h"
#include "analysis/NecOutputParser.h"
#include "analysis/NelderMeadSearch.h"
#include "analysis/OptimizationBaseline.h"
#include "analysis/OptimizationObjective.h"
#include "analysis/OptimizationPreset.h"
#include "analysis/PatternRequests.h"
#include "analysis/ReferenceRunSelection.h"
#include "analysis/ResultSummary.h"
#include "analysis/SegmentationConvergence.h"
#include "analysis/SmithChart.h"
#include "analysis/Touchstone.h"
#include "analysis/TransmissionLine.h"
#include "analysis/SolverInput.h"
#include "analysis/SolveGroups.h"
#include "analysis/SolveOutcome.h"
#include "geometry/OrthographicProjection.h"
#include "model/AutoSegmentation.h"
#include "model/FeedChainEdit.h"
#include "model/LengthUnit.h"
#include "model/ModelBounds.h"
#include "model/ModelSummary.h"
#include "model/SegmentPlacement.h"
#include "model/SegmentSharing.h"
#include "model/WireGeometry.h"
#include "model/WireGauge.h"
#include "nec/DeckGeometryUnits.h"
#include "nec/FeedChainComment.h"
#include "nec/NecCardCatalog.h"
#include "nec/NecCardFieldEditor.h"
#include "nec/NecModelConverter.h"
#include "nec/NecModelChecker.h"
#include "nec/NecParser.h"
#include "nec/NecSetupConverter.h"
#include "nec/NecSourceEditor.h"
#include "nec/NecSourceCache.h"
#include "nec/NecSymbolResolver.h"
#include "nec/NecSymbolEditor.h"
#include "nec/NecWriter.h"
#include "nec/SegmentationEdit.h"
#include "nec/SourceChanges.h"
#include "nec/SourcePositions.h"

#include <algorithm>
#include <array>
#include <fstream>
#include <functional>
#include <sstream>
#include <cmath>
#include <complex>
#include <numbers>
#include <optional>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <span>
#include <string>
#include <vector>

namespace {

auto failures = 0;

// The balun, to remove it from a chain's parts.
auto isBalun(const necwb::model::MatchElement& element) -> bool
{
    return element.kind == necwb::model::MatchKind::Balun;
}

void expect(bool condition, const char* message)
{
    if (!condition) {
        std::cerr << "FAIL: " << message << '\n';
        ++failures;
    }
}

void testRoundTripPreservesSource()
{
    const std::string source = "CM dipole\r\nXX 1   unsupported\r\n\r\nEN\r\n";
    const auto document = necwb::nec::NecParser{}.parse(source);
    expect(document.cards().size() == 4, "parser retains every source line");
    expect(document.cards()[1].kind == necwb::nec::NecCardKind::Unknown, "unknown card is represented");
    expect(document.cards()[2].kind == necwb::nec::NecCardKind::Blank, "blank line is represented");
    expect(necwb::nec::NecWriter{}.write(document) == source, "writer preserves CRLF source exactly");
}

void testReferenceRunSelection()
{
    using necwb::analysis::ReferenceRunCandidate;
    const std::vector<ReferenceRunCandidate> candidates{
        {"older", "/models/dipole.nec", "analysis", "Completed", 10},
        {"newer", "/models/dipole.nec", "quick-sweep", "Completed", 30},
        {"active", "/models/dipole.nec", "analysis", "Completed", 40},
        {"failed", "/models/dipole.nec", "analysis", "Failed", 50},
        {"optimization", "/models/dipole.nec", "optimization-session", "Completed", 60},
        {"other-model", "/models/yagi.nec", "analysis", "Completed", 70},
    };
    const auto selected = necwb::analysis::selectPreviousReferenceRun(
        candidates, "active", "/models/dipole.nec");
    expect(selected && candidates[*selected].id == "newer",
        "reference selection chooses the newest eligible previous run");
    expect(!necwb::analysis::selectPreviousReferenceRun(candidates, "active", {}),
        "untitled models do not receive an automatic reference");
    expect(!necwb::analysis::selectPreviousReferenceRun(
        candidates, "active", "/models/missing.nec"),
        "reference selection does not cross model identities");
}

void testHistoricalOverlayCompatibility()
{
    using necwb::analysis::AnalysisResult;
    using necwb::analysis::FeedpointResult;
    using necwb::analysis::HistoricalOverlayStatus;
    using necwb::analysis::RadiationSample;

    AnalysisResult current;
    current.feedpoints = {
        FeedpointResult{14.0, 1, 6},
        FeedpointResult{14.1, 1, 6},
    };
    current.radiation = {
        RadiationSample{14.0, 90.0, 0.0, 0.0, 0.0, 5.0, 0.0, 0.0,
            necwb::analysis::PolarizationSense::Unknown, 1},
        RadiationSample{14.0, 90.0, 180.0, 0.0, 0.0, -5.0, 0.0, 0.0,
            necwb::analysis::PolarizationSense::Unknown, 1},
        RadiationSample{14.1, 90.0, 0.0, 0.0, 0.0, 5.1, 0.0, 0.0,
            necwb::analysis::PolarizationSense::Unknown, 2},
        RadiationSample{14.1, 90.0, 180.0, 0.0, 0.0, -5.1, 0.0, 0.0,
            necwb::analysis::PolarizationSense::Unknown, 2},
    };
    auto historical = current;
    auto compatibility = necwb::analysis::evaluateHistoricalOverlayCompatibility(
        current, historical);
    expect(compatibility.impedance == HistoricalOverlayStatus::Compatible
            && compatibility.radiation == HistoricalOverlayStatus::Compatible,
        "historical overlay recognizes fully compatible results");

    historical.feedpoints.pop_back();
    historical.radiation.resize(2);
    compatibility = necwb::analysis::evaluateHistoricalOverlayCompatibility(
        current, historical);
    expect(compatibility.impedance == HistoricalOverlayStatus::Partial
            && compatibility.radiation == HistoricalOverlayStatus::Partial,
        "historical overlay recognizes partial result coverage");

    historical = current;
    historical.referenceImpedanceOhms = 75.0;
    compatibility = necwb::analysis::evaluateHistoricalOverlayCompatibility(
        current, historical);
    expect(compatibility.impedance == HistoricalOverlayStatus::Compatible,
        "historical overlay ignores reference impedance because SWR is recomputed");

    for (auto& sample : historical.feedpoints) sample.frequencyMHz += 10.0;
    for (auto& sample : historical.radiation) sample.frequencyMHz += 10.0;
    compatibility = necwb::analysis::evaluateHistoricalOverlayCompatibility(
        current, historical);
    expect(compatibility.impedance == HistoricalOverlayStatus::NoMatchingData
            && compatibility.radiation == HistoricalOverlayStatus::NoMatchingData,
        "historical overlay rejects unrelated result grids");

    // One rule for the status and the plots: the same frequency and directions, the same RP
    // index preferred, any index otherwise.
    historical = current;
    for (auto& sample : historical.radiation) sample.patternIndex = 0;
    compatibility = necwb::analysis::evaluateHistoricalOverlayCompatibility(
        current, historical);
    expect(compatibility.radiation == HistoricalOverlayStatus::Compatible,
        "historical overlay matches a pattern with the same directions under another RP index");
    const auto coverage = [](const AnalysisResult& result) {
        return necwb::analysis::optimizationResultCoverage(result).radiation;
    };
    const auto currentPatterns = coverage(current);
    auto twoPatterns = current;
    for (auto sample : current.radiation) {
        sample.patternIndex = 3;
        twoPatterns.radiation.push_back(sample);
    }
    const auto twoPatternCoverage = coverage(twoPatterns);
    expect(necwb::analysis::matchingReferencePattern(currentPatterns[0], twoPatternCoverage) == 1
            && necwb::analysis::matchingReferencePattern(currentPatterns[1], twoPatternCoverage) == 2,
        "an overlay keeps the same RP index when several patterns share the directions");
    expect(necwb::analysis::matchingReferencePattern(currentPatterns[0], coverage(historical)) == 0,
        "an overlay falls back to a pattern with the same directions under another index");
    auto otherGrid = current;
    otherGrid.radiation.push_back(RadiationSample{14.0, 80.0, 0.0, 0.0, 0.0, 4.0, 0.0, 0.0,
        necwb::analysis::PolarizationSense::Unknown, 1});
    expect(!necwb::analysis::matchingReferencePattern(currentPatterns[0], coverage(otherGrid))
            && necwb::analysis::evaluateHistoricalOverlayCompatibility(current, otherGrid).radiation
                == HistoricalOverlayStatus::Partial,
        "a pattern over other directions is no overlay, in the status and the plots alike");
}

void testSmithChartMath()
{
    using namespace necwb::analysis;
    const auto close = [](double first, double second, double tolerance = 1.0e-12) {
        return std::abs(first - second) <= tolerance;
    };
    const auto closeComplex = [&close](std::complex<double> first, std::complex<double> second) {
        return close(first.real(), second.real()) && close(first.imag(), second.imag());
    };
    const auto infinity = std::numeric_limits<double>::infinity();

    // A match: Γ = 0, SWR 1, no reflected power, so return loss is infinite.
    const auto matched = reflectionValues({50.0, 0.0}, 50.0);
    expect(matched && closeComplex(matched->reflection, {}) && matched->swr == 1.0
            && matched->returnLossDb == infinity,
        "Smith: Z = Z0 is the centre with SWR 1 and infinite return loss");
    // A short: Γ = −1 at the left of the chart.
    const auto shorted = reflectionValues({}, 50.0);
    expect(shorted && closeComplex(shorted->reflection, {-1.0, 0.0}) && shorted->swr == infinity
            && close(shorted->returnLossDb, 0.0) && close(std::abs(shorted->angleDegrees), 180.0),
        "Smith: a short is Γ = −1, SWR infinite, return loss 0 dB");
    // An open: Γ tends to +1 and has no impedance to come back to.
    const auto nearlyOpen = reflectionCoefficient({1.0e12, 0.0}, 50.0);
    expect(nearlyOpen && close(nearlyOpen->real(), 1.0, 1.0e-9),
        "Smith: a very large impedance reaches Γ = +1");
    expect(!impedanceFromReflection({1.0, 0.0}, 50.0),
        "Smith: Γ = +1 is an open, with no finite impedance");
    // Purely reactive loads lie on the rim.
    for (const auto reactance : {-500.0, -50.0, -1.0, 1.0, 25.0, 50.0, 1000.0}) {
        const auto values = reflectionValues({0.0, reactance}, 50.0);
        expect(values && close(values->magnitude, 1.0) && values->swr == infinity
                && close(values->returnLossDb, 0.0, 1.0e-9),
            "Smith: a pure reactance lies on the rim");
    }
    const auto inductive = reflectionCoefficient({0.0, 50.0}, 50.0);
    expect(inductive && closeComplex(*inductive, {0.0, 1.0}),
        "Smith: +j50 on 50 Ω is the top of the chart");
    // A negative resistance reflects more than it receives: |Γ| > 1, SWR undefined (infinite),
    // return loss negative.
    const auto negative = reflectionValues({-25.0, 10.0}, 50.0);
    expect(negative && negative->magnitude > 1.0 && negative->swr == infinity
            && negative->returnLossDb < 0.0,
        "Smith: a negative resistance lies outside the chart");
    // Z = −Z0 and a Z0 that is not positive have no Γ.
    expect(!reflectionCoefficient({-50.0, 0.0}, 50.0), "Smith: Z = −Z0 has no Γ");
    expect(!reflectionCoefficient({50.0, 0.0}, 0.0) && !reflectionCoefficient({50.0, 0.0}, -50.0)
            && !impedanceFromReflection({}, 0.0),
        "Smith: Z0 must be positive");
    // Round trips, including a Z0 other than 50 Ω.
    for (const auto impedance : {std::complex<double>{12.5, -30.0}, {73.0, 42.5}, {300.0, 0.0},
             {0.0, 10.0}, {-25.0, 10.0}}) {
        for (const auto z0 : {50.0, 75.0, 450.0}) {
            const auto reflection = reflectionCoefficient(impedance, z0);
            const auto back = reflection ? impedanceFromReflection(*reflection, z0) : std::nullopt;
            expect(back && close(back->real(), impedance.real(), 1.0e-9)
                    && close(back->imag(), impedance.imag(), 1.0e-9),
                "Smith: impedance → Γ → impedance round trip");
        }
    }
    // The same SWR the SWR plot shows, and a known 2:1.
    const auto twoToOne = reflectionValues({100.0, 0.0}, 50.0);
    expect(twoToOne && close(twoToOne->swr, 2.0) && close(twoToOne->magnitude, 1.0 / 3.0)
            && close(twoToOne->returnLossDb, 20.0 * std::log10(3.0))
            && close(standingWaveRatio({100.0, 0.0}, 50.0), 2.0)
            && standingWaveRatio({-25.0, 10.0}, 50.0) == infinity
            && standingWaveRatio({50.0, 0.0}, 0.0) == infinity,
        "Smith: 100 Ω on 50 Ω is 2:1, as the SWR plot has it");
    expect(close(reflectionMagnitudeForSwr(2.0), 1.0 / 3.0) && reflectionMagnitudeForSwr(1.0) == 0.0
            && reflectionMagnitudeForSwr(infinity) == 1.0 && reflectionMagnitudeForSwr(0.5) == 0.0,
        "Smith: the radius of a constant-SWR circle");
    expect(swrFromReflection(0.5) == 3.0 && swrFromReflection(1.0) == infinity
            && swrFromReflection(1.5) == infinity && returnLossDb(0.0) == infinity
            && close(returnLossDb(0.1), 20.0) && returnLossDb(2.0) < 0.0,
        "Smith: SWR and return loss from |Γ|");
    // Grid circles pass through the points they stand for.
    for (const auto r : {0.0, 0.2, 1.0, 5.0}) {
        const auto circle = constantResistanceCircle(r);
        const auto onCircle = [&circle, &close](std::complex<double> gamma) {
            return close(std::abs(gamma - std::complex{circle.centerReal, circle.centerImaginary}),
                circle.radius, 1.0e-12);
        };
        expect(onCircle(*reflectionCoefficient({r, 0.0}, 1.0))
                && onCircle(*reflectionCoefficient({r, 3.0}, 1.0)) && onCircle({1.0, 0.0}),
            "Smith: a constant-resistance circle");
    }
    for (const auto x : {-2.0, -0.5, 0.5, 1.0, 5.0}) {
        const auto circle = constantReactanceCircle(x);
        const auto onCircle = [&circle, &close](std::complex<double> gamma) {
            return close(std::abs(gamma - std::complex{circle.centerReal, circle.centerImaginary}),
                circle.radius, 1.0e-12);
        };
        expect(onCircle(*reflectionCoefficient({0.0, x}, 1.0))
                && onCircle(*reflectionCoefficient({2.0, x}, 1.0)) && onCircle({1.0, 0.0}),
            "Smith: a constant-reactance circle");
    }
}

void testFrequencyBands()
{
    using namespace necwb::analysis;
    const auto bands = amateurBands();
    expect(bands.size() == 12 && bands.front().name == "160 m" && bands.back().name == "2 m"
            && std::ranges::is_sorted(bands, {}, [](const auto& band) { return band.range.lowMHz; })
            && std::ranges::all_of(bands,
                [](const auto& band) { return band.range.lowMHz < band.range.highMHz; }),
        "bands: 160 m to 2 m, low to high, each with a low and a high edge");
    const auto band = [&bands](std::string_view name) {
        return *std::ranges::find(bands, name, &AmateurBand::name);
    };
    expect(band("20 m").range.lowMHz == 14.0 && band("20 m").range.highMHz == 14.35
            && band("80 m").range.highMHz == 4.0 && band("40 m").range.highMHz == 7.3
            && band("17 m").range.lowMHz == 18.068 && band("10 m").range.highMHz == 29.7
            && band("6 m").range.highMHz == 54.0 && band("2 m").range.highMHz == 148.0,
        "bands: IARU Region 2 / US edges");
    // Edges are inside, to within the solver's printed precision.
    const FrequencySpan twenty{14.0, 14.35};
    expect(twenty.contains(14.0) && twenty.contains(14.35) && twenty.contains(14.35 + 1.0e-12)
            && twenty.contains(14.2) && !twenty.contains(13.999) && !twenty.contains(14.351),
        "bands: a range holds its edges and nothing beyond them");
    // A 3–50 MHz sweep in 0.25 MHz steps lands in the bands it reaches; 60 m, 30 m, 17 m and
    // 12 m lie between its steps, and 160 m and 2 m outside it.
    std::vector<double> sweep;
    for (auto step = 0; step <= 188; ++step) sweep.push_back(3.0 + 0.25 * step);
    std::vector<std::string_view> names;
    for (const auto& found : bandsWithPoints(sweep)) names.push_back(found.name);
    expect(names == std::vector<std::string_view>{"80 m", "40 m", "20 m", "15 m", "10 m", "6 m"},
        "bands: only those holding a solved frequency are offered");
    const std::vector<double> lone{7.1};
    expect(bandsWithPoints(lone).size() == 1 && bandsWithPoints({}).empty(),
        "bands: one point is enough for a band, none gives none");
}

void testSmithView()
{
    using namespace necwb::analysis;
    const auto close = [](double first, double second) { return std::abs(first - second) < 1.0e-9; };
    // The whole chart is scale 1 about the centre; nothing zooms out past it or pans away.
    const auto whole = clampSmithView({{0.4, -0.3}, 0.5});
    expect(whole.scale == 1.0 && whole.center == std::complex<double>{},
        "Smith view: never more than the whole chart");
    const auto edge = clampSmithView({{5.0, -5.0}, 2.0});
    expect(close(edge.center.real(), 0.5) && close(edge.center.imag(), -0.5),
        "Smith view: a zoomed view stays inside the whole chart");
    expect(clampSmithView({{}, 1000.0}).scale == SmithMaxZoom, "Smith view: zoom is limited");
    // Zooming keeps the point under the pointer where it is.
    const std::complex<double> anchor{0.3, 0.2};
    const auto zoomed = zoomSmithView({}, anchor, 2.0);
    const auto onScreen = [](const SmithView& view, std::complex<double> reflection) {
        return (reflection - view.center) * view.scale;
    };
    expect(zoomed.scale == 2.0 && std::abs(onScreen(zoomed, anchor) - onScreen({}, anchor)) < 1.0e-9,
        "Smith view: zoom keeps its anchor in place");
    const auto back = zoomSmithView(zoomed, {-0.5, 0.5}, 0.25);
    expect(back.scale == 1.0 && back.center == std::complex<double>{},
        "Smith view: zooming out stops at the whole chart");
    // Fit: the bounding box with its margin, its centre the box's.
    const std::vector<std::complex<double>> cluster{{0.1, 0.1}, {0.3, 0.0}, {0.2, -0.1}};
    const auto fitted = fitSmithView(cluster, 0.1);
    expect(close(fitted.center.real(), 0.2) && close(fitted.center.imag(), 0.0)
            && close(fitted.scale, 1.0 / (0.1 * 1.2)),
        "Smith view: Fit frames the bounding box with a margin");
    // A lone point keeps a small neighbourhood; a full trace gets the whole chart.
    const std::vector<std::complex<double>> lone{{0.5, 0.5}};
    const auto loneView = fitSmithView(lone);
    expect(std::isfinite(loneView.scale) && loneView.scale > 1.0 && loneView.scale <= SmithMaxZoom
            && close(loneView.center.real(), 0.5),
        "Smith view: Fit of a lone point zooms in only so far");
    const std::vector<std::complex<double>> full{{-1.0, 0.0}, {1.0, 0.0}, {0.0, 0.9}, {0.0, -0.9}};
    expect(sameSmithView(fitSmithView(full), {}),
        "Smith view: Fit never goes past the whole chart when the traces fill it");
    expect(sameSmithView(fitSmithView({}), {}), "Smith view: Fit of nothing is the whole chart");
    expect(!sameSmithView(fitted, {}) && sameSmithView(fitted, fitSmithView(cluster, 0.1)),
        "Smith view: views compare by centre and scale");
}


void testTransmissionLineMath()
{
    using namespace necwb::analysis;
    constexpr auto c = 299'792'458.0;
    const auto close = [](std::complex<double> first, std::complex<double> second,
                           double tolerance) { return std::abs(first - second) <= tolerance; };
    const auto lossless = LineSpec{50.0, 0.66, 0.0, 0.0};
    const auto wavelength = 0.66 * c / 14.0e6;
    const std::complex<double> load{120.0, -35.0};

    // A half wave repeats the load, a quarter wave inverts it about Z0.
    const auto half = inputImpedance(lineTwoPort(lossless, wavelength / 2.0, 14.0), load);
    expect(half && close(*half, load, 1.0e-6), "Line: a lossless half wave repeats the load");
    const auto quarter = inputImpedance(lineTwoPort(lossless, wavelength / 4.0, 14.0), load);
    expect(quarter && close(*quarter, 2500.0 / load, 1.0e-6),
        "Line: a lossless quarter wave gives Z0²/Z");
    // An eighth-wave stub: shorted it is +jZ0, open it is −jZ0 (B/D and A/C of its two-port).
    const auto stub = lineTwoPort(lossless, wavelength / 8.0, 14.0);
    const auto shorted = inputImpedance(stub, 0.0);
    expect(shorted && close(*shorted, {0.0, 50.0}, 1.0e-6), "Line: a shorted λ/8 stub is +jZ0");
    expect(close(stub.a / stub.c, {0.0, -50.0}, 1.0e-6), "Line: an open λ/8 stub is −jZ0");
    // A 300 Ω line λ/4 long at 7 MHz: shorted, nearly open; open, nearly a short.
    const auto quarterStub = lineTwoPort(LineSpec{300.0, 0.9, 0.0, 0.0}, 0.9 * c / 7.0e6 / 4.0, 7.0);
    const auto quarterShorted = inputImpedance(quarterStub, 0.0);
    expect((!quarterShorted || std::abs(*quarterShorted) > 1.0e6)
            && std::abs(quarterStub.a / quarterStub.c) < 1.0e-6,
        "Line: a shorted λ/4 stub is an open, an open one a short");

    // A matched line keeps Z = its own Zc, which is complex when lossy, and loses its rated loss.
    const auto* rg58 = necwb::model::findFeedLinePreset("RG-58");
    const auto rg58Spec = rg58 ? lineSpec(rg58->characteristicImpedanceOhms, rg58->velocityFactor,
                                     rg58->loss, rg58->secondLoss)
                               : LineSpec{};
    const auto zc = characteristicImpedance(rg58Spec, 3.5);
    const auto hundredFeet = lineTwoPort(rg58Spec, 30.48, 3.5);
    const auto matched = inputImpedance(hundredFeet, zc);
    const auto matchedLoss = powerLossDb(hundredFeet, zc);
    const auto rated = matchedLossDbPer100Feet(rg58Spec, 3.5);
    expect(matched && close(*matched, zc, 1.0e-9) && zc.imag() < -0.5 && std::abs(zc - 50.0) < 2.0,
        "Line: a matched line keeps its complex Zc, a little capacitive at HF");
    expect(matchedLoss && std::abs(*matchedLoss - rated) < 0.01 * rated,
        "Line: a matched line loses its rated loss");
    // Mismatch adds loss: SWR 5 into 100 ft of RG-58 at 14 MHz loses more than matched.
    const auto mismatched = powerLossDb(lineTwoPort(rg58Spec, 30.48, 14.0), 250.0);
    expect(mismatched && *mismatched > matchedLossDbPer100Feet(rg58Spec, 14.0) + 0.5,
        "Line: a mismatched line loses more than its matched loss");

    // Published matched loss, dB/100 ft: Belden 8240, 9258 and 8267 at 10 and 50 MHz (the fit
    // uses 10 and 100), Times Microwave LMR-400 and LMR-240 at 10 and 30 MHz.
    struct Published {
        const char* name;
        double frequencyMHz;
        double dbPer100Feet;
    };
    for (const auto& published : {Published{"RG-58", 10.0, 1.1}, Published{"RG-58", 50.0, 2.5},
             Published{"RG-8X", 10.0, 0.9}, Published{"RG-8X", 50.0, 2.1},
             Published{"RG-213", 10.0, 0.55}, Published{"RG-213", 50.0, 1.3},
             Published{"LMR-400", 10.0, 0.39}, Published{"LMR-400", 30.0, 0.7},
             Published{"LMR-240", 10.0, 0.77}, Published{"LMR-240", 30.0, 1.3}}) {
        const auto* preset = necwb::model::findFeedLinePreset(published.name);
        const auto spec = preset ? lineSpec(preset->characteristicImpedanceOhms,
                                       preset->velocityFactor, preset->loss, preset->secondLoss)
                                 : LineSpec{};
        // Through the whole line model: 100 ft terminated in its own Zc.
        const auto line = lineTwoPort(spec, 30.48, published.frequencyMHz);
        const auto loss = powerLossDb(line, characteristicImpedance(spec, published.frequencyMHz));
        expect(preset && loss && std::abs(*loss - published.dbPer100Feet)
                    <= 0.05 * published.dbPer100Feet + 0.02,
            "Line: preset loss matches the published figure within 5 %");
    }

    // One loss point is all √f; two split it.
    const auto oneRoot = lineSpec(50.0, 0.66, {10.0, 1.0});
    expect(std::abs(matchedLossDbPer100Feet(oneRoot, 40.0) - 2.0) < 1.0e-12,
        "Line: one loss point scales as √f");
    const auto split = lineSpec(50.0, 0.66, {10.0, 1.1}, necwb::model::LineLossPoint{100.0, 3.8});
    expect(std::abs(matchedLossDbPer100Feet(split, 10.0) - 1.1) < 1.0e-12
            && std::abs(matchedLossDbPer100Feet(split, 100.0) - 3.8) < 1.0e-12
            && split.linearCoefficient > 0.0,
        "Line: two loss points fix both terms");
    // Points that would need a negative term drop it.
    const auto falling = lineSpec(50.0, 0.66, {10.0, 2.0}, necwb::model::LineLossPoint{100.0, 3.0});
    expect(falling.linearCoefficient == 0.0
            && std::abs(matchedLossDbPer100Feet(falling, 10.0) - 2.0) < 1.0e-12,
        "Line: a fit with a negative f term keeps √f only");
}

// Where a measured impedance is shown, for each place it was measured and each plane shown,
// before and after the chain is tuned: at its own plane it never moves; at the other plane it
// goes through the current chain. The model at the feedpoint never moves either. Expected
// values by hand: a lossless 4:1 balun divides the impedance by 4 toward the radio, a 9:1 by 9.
void testFeedPlanesAfterTuning()
{
    using necwb::analysis::FeedPlanes;
    using necwb::analysis::ReferencePlane;
    const auto close = [](std::optional<std::complex<double>> value, std::complex<double> expected) {
        return value && std::abs(*value - expected) < 1.0e-9;
    };
    const std::complex<double> measured{50.0, 0.0};
    const std::complex<double> model{60.0, 20.0};
    for (const auto ratio : {4.0, 9.0}) {
        necwb::model::FeedChain chain;
        chain.match.push_back(necwb::model::makeBalun(ratio, 0.0, necwb::model::MatchPlace::Feedpoint));
        const auto planes = [&chain](ReferencePlane shown, ReferencePlane measuredAt) {
            return FeedPlanes{chain, shown, measuredAt};
        };
        const auto tuned = ratio == 4.0 ? std::string(" before tuning") : std::string(" after tuning");
        const auto check = [&](ReferencePlane shown, ReferencePlane at, std::complex<double> expected,
                               const char* what) {
            expect(close(planes(shown, at).measured(14.1, 50.0, measured), expected),
                (std::string("Feed planes: measured ") + what + tuned).c_str());
        };
        check(ReferencePlane::Feedpoint, ReferencePlane::Feedpoint, measured,
            "at the feedpoint, shown there, is unchanged");
        check(ReferencePlane::Radio, ReferencePlane::Radio, measured,
            "at the radio, shown there, is unchanged");
        check(ReferencePlane::Feedpoint, ReferencePlane::Radio, measured * ratio,
            "at the radio, shown at the feedpoint, is de-embedded through the current chain");
        check(ReferencePlane::Radio, ReferencePlane::Feedpoint, measured / ratio,
            "at the feedpoint, shown at the radio, goes through the current chain");
        expect(close(planes(ReferencePlane::Feedpoint, ReferencePlane::Radio).model(14.1, 50.0, model),
                   model)
                && close(planes(ReferencePlane::Radio, ReferencePlane::Feedpoint).model(14.1, 50.0, model),
                    model / ratio),
            ("Feed planes: the model is as solved at the feedpoint and through the chain at the radio"
                + tuned).c_str());
    }
}

void testFeedChainMath()
{
    using namespace necwb::analysis;
    using necwb::model::FeedChain;
    using necwb::model::MatchPlace;
    using necwb::model::makeBalun;
    using necwb::model::FeedLine;
    const auto close = [](std::complex<double> first, std::complex<double> second,
                           double tolerance) { return std::abs(first - second) <= tolerance; };

    // An ideal 4:1 balun alone: 200 Ω at the feedpoint is 50 Ω at the radio, and back.
    const FeedChain balunOnly{std::nullopt, std::nullopt, {makeBalun(4.0)}};
    const auto radio = impedanceAtPlane(balunOnly, 14.0, 50.0, {200.0, 40.0},
        ReferencePlane::Feedpoint, ReferencePlane::Radio);
    expect(radio && close(*radio, {50.0, 10.0}, 1.0e-9), "Feed: a 4:1 balun divides Z by 4");
    const auto back = impedanceAtPlane(balunOnly, 14.0, 50.0, {50.0, 10.0},
        ReferencePlane::Radio, ReferencePlane::Feedpoint);
    expect(back && close(*back, {200.0, 40.0}, 1.0e-9), "Feed: de-embedding a balun multiplies by 4");
    const auto lossless = feedChainLossDb(balunOnly, 14.0, 50.0, {200.0, 40.0});
    expect(lossless && std::abs(*lossless) < 1.0e-9, "Feed: an ideal balun loses nothing");
    // Its loss is a matched pad: 1 dB into a matched load.
    FeedChain lossy = balunOnly;
    necwb::model::findBalun(lossy)->lossDb = 1.0;
    const auto padLoss = feedChainLossDb(lossy, 14.0, 50.0, 200.0);
    const auto padded = impedanceAtPlane(lossy, 14.0, 50.0, 200.0, ReferencePlane::Feedpoint,
        ReferencePlane::Radio);
    expect(padLoss && std::abs(*padLoss - 1.0) < 1.0e-9 && padded && close(*padded, 50.0, 1.0e-9),
        "Feed: a balun's loss is matched loss at its radio side");

    // Forward then back returns the feedpoint impedance, with a lossy line and either balun place.
    FeedLine coax;
    coax.type = "RG-213";
    coax.lengthMeters = 20.0;
    for (const auto place : {MatchPlace::Feedpoint, MatchPlace::Radio}) {
        const FeedChain chain{coax, std::nullopt, {makeBalun(4.0, 0.3, place)}};
        const std::complex<double> feedpoint{180.0, -90.0};
        const auto atRadio = impedanceAtPlane(chain, 7.1, 50.0, feedpoint,
            ReferencePlane::Feedpoint, ReferencePlane::Radio);
        const auto atFeedpoint = atRadio ? impedanceAtPlane(chain, 7.1, 50.0, *atRadio,
                                               ReferencePlane::Radio, ReferencePlane::Feedpoint)
                                         : std::nullopt;
        expect(atRadio && atFeedpoint && close(*atFeedpoint, feedpoint, 1.0e-7),
            "Feed: de-embedding undoes moving to the radio");
    }
    // A balun at the radio end transforms after the line: 450 Ω line, matched at 450 Ω, then
    // 9:1 at the tuner is 50 Ω at the radio.
    FeedLine ladder;
    ladder.type = "450-ladder";
    ladder.lengthMeters = 15.0;
    const FeedChain tuner{ladder, std::nullopt, {makeBalun(9.0, 0.0, MatchPlace::Radio)}};
    const auto zc = characteristicImpedance(*lineSpec(ladder), 14.0);
    const auto atTuner = impedanceAtPlane(tuner, 14.0, 50.0, zc, ReferencePlane::Feedpoint,
        ReferencePlane::Radio);
    expect(atTuner && close(*atTuner, zc / 9.0, 1.0e-6),
        "Feed: a balun at the radio end transforms what the line gives");
    // An unknown line type has no two-port.
    FeedLine unknown;
    unknown.type = "RG-999";
    expect(!feedChainTwoPort(FeedChain{unknown, std::nullopt, {}}, 14.0, 50.0),
        "Feed: an unknown line type cannot be worked out");

    // The source fed: the named one, else the lowest.
    std::vector<FeedpointResult> feedpoints(2);
    feedpoints[0].wireTag = 3;
    feedpoints[0].segment = 5;
    feedpoints[1].wireTag = 1;
    feedpoints[1].segment = 9;
    expect(fedSource(FeedChain{}, feedpoints) == std::pair{1, 9},
        "Feed: without a named source the lowest tag and segment is fed");
    expect(fedSource(FeedChain{std::nullopt, std::pair{3, 5}, {}}, feedpoints)
            == std::pair{3, 5},
        "Feed: the named source is fed");
    expect(fedSource(FeedChain{std::nullopt, std::pair{7, 1}, {}}, feedpoints)
            == std::pair{1, 9},
        "Feed: a named source the run does not have falls back to the lowest");

    // The views' planes: the model moves to the radio, a measured file to the plane shown.
    FeedPlanes planes{balunOnly, ReferencePlane::Radio, ReferencePlane::Radio};
    const auto modelAtRadio = planes.model(14.0, 50.0, 200.0);
    const auto measuredAtRadio = planes.measured(14.0, 50.0, 50.0);
    expect(planes.atRadio() && modelAtRadio && close(*modelAtRadio, 50.0, 1.0e-9)
            && measuredAtRadio && close(*measuredAtRadio, 50.0, 1.0e-9),
        "Planes: at the radio, the model moves and a file measured there stays");
    planes.shown = ReferencePlane::Feedpoint;
    const auto modelAtFeedpoint = planes.model(14.0, 50.0, 200.0);
    const auto measuredAtFeedpoint = planes.measured(14.0, 50.0, 50.0);
    expect(!planes.atRadio() && modelAtFeedpoint && close(*modelAtFeedpoint, 200.0, 1.0e-9)
            && measuredAtFeedpoint && close(*measuredAtFeedpoint, 200.0, 1.0e-9),
        "Planes: at the feedpoint, a file measured at the radio is de-embedded");
    const FeedPlanes none{std::nullopt, ReferencePlane::Radio, ReferencePlane::Radio};
    const auto unchanged = none.measured(14.0, 50.0, 50.0);
    expect(!none.hasChain() && !none.atRadio() && unchanged && close(*unchanged, 50.0, 0.0),
        "Planes: without a chain every impedance shows as it is");
}

void testMatchNetwork()
{
    using namespace necwb::analysis;
    using necwb::model::FeedChain;
    using necwb::model::FeedLine;
    using necwb::model::MatchElement;
    using necwb::model::MatchKind;
    using necwb::model::MatchPlace;
    const auto close = [](std::complex<double> first, std::complex<double> second,
                           double tolerance) { return std::abs(first - second) <= tolerance; };
    const auto omega = 2.0 * std::numbers::pi * 14.0e6;
    const auto part = [](MatchKind kind, double value, MatchPlace place = MatchPlace::Feedpoint) {
        MatchElement element;
        element.kind = kind;
        element.value = value;
        element.place = place;
        return element;
    };
    const auto through = [](const MatchElement& element, std::complex<double> load) {
        const auto network = matchElementTwoPort(element, 14.0);
        return network ? inputImpedance(*network, load) : std::nullopt;
    };

    // Series and shunt parts, with Q as a series loss.
    auto inductor = part(MatchKind::SeriesInductor, 1.0e-6);
    const auto seriesL = through(inductor, {50.0, 0.0});
    expect(seriesL && close(*seriesL, {50.0, omega * 1.0e-6}, 1.0e-9),
        "Match: a series inductor adds jωL");
    inductor.q = 100.0;
    const auto lossyL = through(inductor, {50.0, 0.0});
    expect(lossyL && close(*lossyL, {50.0 + omega * 1.0e-6 / 100.0, omega * 1.0e-6}, 1.0e-9),
        "Match: an inductor's Q adds X/Q in series");
    const auto shuntC = through(part(MatchKind::ShuntCapacitor, 100.0e-12), {50.0, 0.0});
    expect(shuntC && close(*shuntC, 1.0 / std::complex<double>(1.0 / 50.0, omega * 100.0e-12), 1.0e-9),
        "Match: a shunt capacitor adds jωC to the admittance");
    const auto seriesR = through(part(MatchKind::SeriesResistor, 10.0), {50.0, 5.0});
    const auto shuntR = through(part(MatchKind::ShuntResistor, 50.0), {50.0, 0.0});
    expect(seriesR && close(*seriesR, {60.0, 5.0}, 1.0e-9) && shuntR && close(*shuntR, 25.0, 1.0e-9),
        "Match: series and shunt resistors");
    const auto transformed = through(part(MatchKind::Transformer, 4.0), {200.0, 40.0});
    expect(transformed && close(*transformed, {50.0, 10.0}, 1.0e-9),
        "Match: a 4:1 transformer divides Z by 4");
    expect(!matchElementTwoPort(part(MatchKind::SeriesCapacitor, 0.0), 14.0),
        "Match: a part of zero value cannot be worked out");

    // Stubs on a lossless 50 Ω line at 14 MHz: a shorted quarter wave is open, a shorted eighth
    // wave is +j50.
    FeedLine ideal;
    ideal.type = necwb::model::CustomLineType;
    ideal.characteristicImpedanceOhms = 50.0;
    ideal.velocityFactor = 1.0;
    const auto wavelength = 299'792'458.0 / 14.0e6;
    auto stub = part(MatchKind::ShortStub, 0.0);
    stub.line = ideal;
    stub.line.lengthMeters = wavelength / 4.0;
    const auto quarter = through(stub, {50.0, 0.0});
    expect(quarter && close(*quarter, 50.0, 1.0e-6), "Match: a shorted quarter-wave stub is open");
    stub.line.lengthMeters = wavelength / 8.0;
    const auto eighth = through(stub, {50.0, 0.0});
    expect(eighth && close(*eighth, 1.0 / std::complex<double>(0.02, -0.02), 1.0e-6),
        "Match: a shorted eighth-wave stub adds −j/Z0");
    stub.kind = MatchKind::OpenStub;
    const auto open = through(stub, {50.0, 0.0});
    expect(open && close(*open, 1.0 / std::complex<double>(0.02, 0.02), 1.0e-6),
        "Match: an open eighth-wave stub adds +j/Z0");

    // An L network turning 12.5 Ω into 50 Ω: series L at the antenna, shunt C toward the radio.
    const auto q = std::sqrt(50.0 / 12.5 - 1.0);
    FeedChain network;
    network.match = {part(MatchKind::SeriesInductor, q * 12.5 / omega),
        part(MatchKind::ShuntCapacitor, q / 50.0 / omega)};
    const auto matched = impedanceAtPlane(network, 14.0, 50.0, 12.5, ReferencePlane::Feedpoint,
        ReferencePlane::Radio);
    expect(matched && close(*matched, 50.0, 1.0e-9), "Match: an L network matches 12.5 Ω to 50 Ω");
    // The same parts at the radio end, behind a line, keep their order.
    FeedLine coax;
    coax.type = "RG-213";
    coax.lengthMeters = 10.0;
    FeedChain atRadio = network;
    atRadio.line = coax;
    for (auto& element : atRadio.match) element.place = MatchPlace::Radio;
    const auto parts = electricalSequence(atRadio);
    expect(parts.size() == 3 && parts[0] == ChainStep{ChainStep::Kind::Slice, 0, 0.0, 10.0}
            && parts[1] == ChainStep{ChainStep::Kind::Part, 0}
            && parts[2] == ChainStep{ChainStep::Kind::Part, 1},
        "Match: radio parts follow the line, from the antenna toward the radio");

    // The path: from the feedpoint to the radio impedance, one segment per part, the series
    // inductor on constant R.
    const auto path = chainPath(network, 14.0, 50.0, 12.5, 16);
    expect(path.size() == 2 && path[0].impedances.size() == 17 && close(path[0].impedances.front(), 12.5, 1e-12)
            && close(path[1].impedances.back(), *matched, 1.0e-9)
            && path[1].impedances.front() == path[0].impedances.back()
            && std::ranges::all_of(path[0].impedances,
                [](auto impedance) { return std::abs(impedance.real() - 12.5) < 1.0e-9; }),
        "Match: the path runs from the feedpoint through each part to the radio");
    FeedChain withLine;
    withLine.line = coax;
    withLine.match = {part(MatchKind::ShuntCapacitor, 50.0e-12, MatchPlace::Radio)};
    const auto linePath = chainPath(withLine, 14.0, 50.0, {30.0, 20.0});
    const auto radio = impedanceAtPlane(withLine, 14.0, 50.0, {30.0, 20.0},
        ReferencePlane::Feedpoint, ReferencePlane::Radio);
    expect(linePath.size() == 2 && linePath[0].step.kind == ChainStep::Kind::Slice && radio
            && close(linePath.back().impedances.back(), *radio, 1.0e-9),
        "Match: a line's path ends where the chain does");

    // Dragging: the inverse finds the value that reaches a target, for every kind.
    const std::complex<double> before{20.0, -15.0};
    for (const auto kind : {MatchKind::SeriesInductor, MatchKind::ShuntInductor,
             MatchKind::SeriesCapacitor, MatchKind::ShuntCapacitor, MatchKind::SeriesResistor,
             MatchKind::ShuntResistor, MatchKind::Transformer}) {
        const auto value = kind == MatchKind::SeriesInductor || kind == MatchKind::ShuntInductor ? 0.4e-6
            : kind == MatchKind::SeriesCapacitor || kind == MatchKind::ShuntCapacitor ? 300.0e-12
            : kind == MatchKind::Transformer ? 2.25 : 40.0;
        const auto element = part(kind, value);
        const auto target = through(element, before);
        auto moved = element;
        moved.value *= 1.7;
        const auto found = target ? elementForImpedance(moved, 14.0, before, *target) : std::nullopt;
        expect(found && std::abs(found->value - value) < 1.0e-9 * value,
            "Match: dragging to a part's own result gives back its value");
    }
    for (const auto kind : {MatchKind::SeriesLine, MatchKind::OpenStub, MatchKind::ShortStub}) {
        auto element = part(kind, 0.0);
        element.line = ideal;
        element.line.lengthMeters = 0.3 * wavelength;
        const auto target = through(element, before);
        auto moved = element;
        moved.line.lengthMeters = 0.26 * wavelength;
        const auto found = target ? elementForImpedance(moved, 14.0, before, *target) : std::nullopt;
        expect(found && std::abs(found->line.lengthMeters - 0.3 * wavelength) < 1.0e-9,
            "Match: dragging a line or stub gives back its length");
    }
    // Lengths repeat every half wave: the one nearest the present length is kept.
    auto longLine = part(MatchKind::SeriesLine, 0.0);
    longLine.line = ideal;
    longLine.line.lengthMeters = 0.8 * wavelength;
    const auto farTarget = through(longLine, before);
    longLine.line.lengthMeters = 0.75 * wavelength;
    const auto far = farTarget ? elementForImpedance(longLine, 14.0, before, *farTarget) : std::nullopt;
    expect(far && std::abs(far->line.lengthMeters - 0.8 * wavelength) < 1.0e-9,
        "Match: a long line keeps its half-wave turns");
    expect(!elementForImpedance(part(MatchKind::SeriesInductor, 1.0e-6), 14.0, before,
               before - std::complex<double>(0.0, 10.0))
            && !elementForImpedance(part(MatchKind::SeriesResistor, 10.0), 14.0, before, before - 5.0),
        "Match: a part cannot be dragged the way it cannot go");

    // Stubs stay defined down to length 0: an open one adds nothing, a shorted one shorts.
    const std::complex<double> antenna{30.0, -20.0};
    for (const auto& type : {std::string{necwb::model::CustomLineType}, std::string{"RG-213"}}) {
        auto zeroStub = part(MatchKind::OpenStub, 0.0, MatchPlace::Radio);
        zeroStub.line = ideal;
        zeroStub.line.type = type;
        zeroStub.line.lengthMeters = 0.0;
        const auto openNetwork = matchElementTwoPort(zeroStub, 14.0);
        expect(openNetwork && openNetwork->c == 0.0 && openNetwork->a == 1.0
                && openNetwork->d == 1.0 && openNetwork->b == 0.0,
            "Match: an open stub of length 0 adds no admittance");
        FeedChain stubChain;
        stubChain.line = coax;
        stubChain.match = {zeroStub};
        FeedChain lineOnly;
        lineOnly.line = coax;
        const auto withStub = impedanceAtPlane(stubChain, 14.0, 50.0, antenna,
            ReferencePlane::Feedpoint, ReferencePlane::Radio);
        const auto withoutStub = impedanceAtPlane(lineOnly, 14.0, 50.0, antenna,
            ReferencePlane::Feedpoint, ReferencePlane::Radio);
        const auto stubLoss = feedChainLossDb(stubChain, 14.0, 50.0, antenna);
        const auto lineLoss = feedChainLossDb(lineOnly, 14.0, 50.0, antenna);
        expect(withStub && withoutStub && close(*withStub, *withoutStub, 1.0e-12) && stubLoss
                && lineLoss && std::abs(*stubLoss - *lineLoss) < 1.0e-12
                && chainPath(stubChain, 14.0, 50.0, antenna).size() == 2,
            "Match: an open stub of length 0 leaves the chain unchanged");
        zeroStub.line.lengthMeters = 1.0e-9;
        stubChain.match = {zeroStub};
        const auto tinyOpen = impedanceAtPlane(stubChain, 14.0, 50.0, antenna,
            ReferencePlane::Feedpoint, ReferencePlane::Radio);
        expect(tinyOpen && close(*tinyOpen, *withoutStub, 1.0e-6),
            "Match: a very short open stub is continuous with length 0");

        // Shorted: the radio sees 0 Ω and a full reflection, with no loss figure and no way
        // back to the feedpoint, but the chain and its path are still worked out.
        zeroStub.kind = MatchKind::ShortStub;
        zeroStub.line.lengthMeters = 0.0;
        stubChain.match = {zeroStub};
        const auto shorted = impedanceAtPlane(stubChain, 14.0, 50.0, antenna,
            ReferencePlane::Feedpoint, ReferencePlane::Radio);
        expect(shorted && *shorted == 0.0
                && std::isinf(standingWaveRatio(*shorted, 50.0))
                && !feedChainLossDb(stubChain, 14.0, 50.0, antenna)
                && !impedanceAtPlane(stubChain, 14.0, 50.0, 50.0, ReferencePlane::Radio,
                    ReferencePlane::Feedpoint),
            "Match: a shorted stub of length 0 shorts the radio end");
        const auto shortedPath = chainPath(stubChain, 14.0, 50.0, antenna);
        expect(shortedPath.size() == 2 && shortedPath.back().impedances.back() == 0.0
                && close(shortedPath.back().impedances.front(), *withoutStub, 1.0e-12),
            "Match: a shorted stub's path runs from the line's end to the short");
        zeroStub.line.lengthMeters = 1.0e-9;
        stubChain.match = {zeroStub};
        const auto tinyShort = impedanceAtPlane(stubChain, 14.0, 50.0, antenna,
            ReferencePlane::Feedpoint, ReferencePlane::Radio);
        expect(tinyShort && std::abs(*tinyShort) < 1.0e-6,
            "Match: a very short shorted stub is continuous with length 0");
    }
    // An open lossless quarter-wave stub is a short too, and dragging an open stub to add no
    // susceptance takes it to length 0, which still works.
    auto quarterOpen = part(MatchKind::OpenStub, 0.0);
    quarterOpen.line = ideal;
    quarterOpen.line.lengthMeters = wavelength / 4.0;
    const auto quarterShort = through(quarterOpen, antenna);
    expect(quarterShort && std::abs(*quarterShort) < 1.0e-9,
        "Match: an open quarter-wave stub shorts the line");
    auto dragged = part(MatchKind::OpenStub, 0.0);
    dragged.line = ideal;
    dragged.line.lengthMeters = 0.01 * wavelength;
    const auto shortest = elementForImpedance(dragged, 14.0, antenna, antenna);
    const auto atShortest = shortest ? through(*shortest, antenna) : std::nullopt;
    expect(shortest && shortest->line.lengthMeters == 0.0 && atShortest
            && close(*atShortest, antenna, 1.0e-12),
        "Match: dragging an open stub to its shortest length keeps the chain");
}

void testMatchNetworkComments()
{
    using namespace necwb::nec;
    const std::string bare = "GW 1 1 0 0 0 1 0 0 .001\nGE 0\nEX 0 1 1 0 1 0\nEN\n";
    const std::string lines = "CM NECWB match feedpoint series-l 1.2uH q=200\n"
                              "CM NECWB match feedpoint shunt-c 120pF\n"
                              "CM NECWB match feedpoint series-c 2.2nF q=1000\n"
                              "CM NECWB match feedpoint shunt-l 470nH\n"
                              "CM NECWB match radio series-r 10ohm\n"
                              "CM NECWB match radio shunt-r 1000ohm\n"
                              "CM NECWB match radio transformer 2.25:1\n"
                              "CM NECWB match radio line RG-213 length=3.2m\n"
                              "CM NECWB match radio open-stub custom z0=50 vf=0.66 length=1.5m\n"
                              "CM NECWB match radio short-stub custom z0=450 vf=0.91 "
                              "loss=0.08dB/100ft@10MHz length=12ft\n";
    const auto deck = lines + "CE\n" + bare;
    const auto read = readFeedChain(NecParser{}.parse(deck));
    expect(read.chain && read.issues.empty() && read.chain->match.size() == 10
            && read.lineNumbers.size() == 10,
        "Match lines: every kind reads");
    const auto& match = read.chain->match;
    expect(std::abs(match[0].value - 1.2e-6) < 1e-18 && match[0].q == 200.0
            && std::abs(match[1].value - 120e-12) < 1e-21 && !match[1].q
            && match[4].place == necwb::model::MatchPlace::Radio && match[6].value == 2.25
            && match[7].line.type == "RG-213" && match[9].line.lengthInFeet
            && match[9].line.loss.dbPer100Feet == 0.08 && match[8].line.loss.dbPer100Feet == 0.0,
        "Match lines: values, units, Q, places and lines");
    expect(withFeedChain(deck, *read.chain) == deck, "Match lines: rewriting changes nothing");
    expect(withFeedChain(deck, std::nullopt) == bare
            && withFeedChain(withFeedChain(bare, *read.chain), std::nullopt) == bare,
        "Match lines: removing the network gives back the deck");
    expect(necwb::analysis::solverDeckIdentity(deck) == necwb::analysis::solverDeckIdentity(bare),
        "Match lines: they leave the deck's identity alone");
    const auto bad = readFeedChain(NecParser{}.parse(
        "CM NECWB match tuner shunt-c 1pF\nCM NECWB match feedpoint pi 1pF\n"
        "CM NECWB match feedpoint shunt-c 1uH\nCM NECWB match feedpoint series-r 5ohm q=3\n"
        "CM NECWB match radio line custom z0=50 vf=1\nCM NECWB match radio series-l\nCE\nEN\n"));
    expect(bad.issues.size() == 6 && bad.chain && bad.chain->match.empty(),
        "Match lines: each unreadable line is reported");
}

void testFeedChainComments()
{
    using namespace necwb::nec;
    const std::string deck = "CM 40 m dipole\n"
                             "CM NECWB feed balun 4:1 at=radio loss=0.2dB\n"
                             "CM NECWB feed line custom z0=450 vf=0.91 length=66ft\n"
                             "CM NECWB feed loss 0.08dB/100ft@10MHz 0.27dB/100ft@100MHz\n"
                             "CM NECWB feed source 1 11\n"
                             "CE\nGW 1 21 0 -10 10 0 10 10 .001\nGE 0\nEX 0 1 11 0 1 0\n"
                             "FR 0 1 0 0 7.1 0\nEN\n";
    const auto document = NecParser{}.parse(deck);
    const auto read = readFeedChain(document);
    expect(read.chain && read.issues.empty() && read.lineNumbers.size() == 4,
        "Feed lines: a full chain reads without issues");
    const auto& chain = *read.chain;
    expect(necwb::model::findBalun(chain) && necwb::model::findBalun(chain)->value == 4.0 && necwb::model::findBalun(chain)->lossDb == 0.2
            && necwb::model::findBalun(chain)->place == necwb::model::MatchPlace::Radio,
        "Feed lines: the balun's ratio, loss and place");
    expect(chain.line && chain.line->type == "custom" && chain.line->lengthInFeet
            && std::abs(chain.line->lengthMeters - 66.0 * 0.3048) < 1.0e-12
            && chain.line->characteristicImpedanceOhms == 450.0 && chain.line->velocityFactor == 0.91
            && chain.line->loss.dbPer100Feet == 0.08 && chain.line->secondLoss
            && chain.line->secondLoss->frequencyMHz == 100.0,
        "Feed lines: a custom line with its two loss points");
    expect(chain.source == std::pair{1, 11}, "Feed lines: the named source");
    expect(NecSetupConverter{}.convert(document).feedChain == read.chain,
        "Feed lines: the setup carries the chain");
    // Written back, the chain reads the same.
    const auto rewritten = withFeedChain(deck, chain);
    expect(rewritten == deck, "Feed lines: rewriting the same chain changes nothing");
    // The solver never sees them, and they do not change the deck's identity.
    const auto plain = std::string("CM 40 m dipole\nCE\nGW 1 21 0 -10 10 0 10 10 .001\nGE 0\n"
                                   "EX 0 1 11 0 1 0\nFR 0 1 0 0 7.1 0\nEN\n");
    expect(necwb::analysis::solverDeckIdentity(deck) == necwb::analysis::solverDeckIdentity(plain)
            && necwb::analysis::normalizeSolverDeck(deck).find("NECWB") == std::string::npos,
        "Feed lines: no solver sees them and they leave the deck's identity alone");
    // Removing the chain removes the lines and only them.
    expect(withFeedChain(deck, std::nullopt) == plain
            && withFeedChain(deck, necwb::model::FeedChain{}) == plain,
        "Feed lines: no chain removes them");
    // A new chain goes before CE; a deck with no opening block gets one.
    necwb::model::FeedChain preset;
    preset.line = necwb::model::FeedLine{};
    preset.line->type = "RG-213";
    preset.line->lengthMeters = 20.0;
    expect(withFeedChain(plain, preset)
            == "CM 40 m dipole\nCM NECWB feed line RG-213 length=20m\nCE\n" + plain.substr(18),
        "Feed lines: a new chain ends the opening comment block");
    const std::string bare = "GW 1 1 0 0 0 1 0 0 .001\nGE 0\nEX 0 1 1 0 1 0\nEN\n";
    const auto withBlock = withFeedChain(bare, preset);
    expect(withBlock == "CM NECWB feed line RG-213 length=20m\nCE\n" + bare,
        "Feed lines: a deck without an opening block gets one");
    // The block Workbench adds leaves the deck's identity alone, and goes when the chain does.
    expect(necwb::analysis::solverDeckIdentity(withBlock) == necwb::analysis::solverDeckIdentity(bare),
        "Feed lines: adding the opening block keeps the deck's identity");
    expect(withFeedChain(withBlock, std::nullopt) == bare,
        "Feed lines: removing the chain removes the block it added");
    // A block with a comment of its own keeps its CE, in the identity and the deck.
    const std::string commented = "CM note\nCE\n" + bare;
    expect(necwb::analysis::solverDeckIdentity(commented) != necwb::analysis::solverDeckIdentity(bare)
            && withFeedChain(withFeedChain(commented, preset), std::nullopt) == commented,
        "Feed lines: a block with its own comments keeps its CE");
    // Other NECWB lines are not feed lines, and are not the solver's either.
    expect(!readFeedChain(NecParser{}.parse("CM NECWB tuner 1 2\nCE\nEN\n")).chain
            && isWorkbenchComment("cm necwb match") && !isWorkbenchComment("CM necwbx")
            && !isWorkbenchComment("CM 40 m NECWB"),
        "Feed lines: other NECWB lines are Workbench's but not the feed's");

    // Lines that cannot be read are reported, with the rest kept.
    const auto bad = readFeedChain(NecParser{}.parse(
        "CM NECWB feed balun four\nCM NECWB feed line RG-999 length=3m\n"
        "CM NECWB feed line RG-58 length=10\nCM NECWB feed loss 1@10MHz\nCM NECWB feed tuner\n"
        "CE\nEN\n"));
    expect(bad.issues.size() == 5 && bad.chain && !necwb::model::findBalun(*bad.chain) && !bad.chain->line,
        "Feed lines: each unreadable line is reported");
    const auto custom = readFeedChain(NecParser{}.parse(
        "CM NECWB feed line custom z0=75 vf=0.8 length=5m\nCE\nEN\n"));
    expect(custom.issues.size() == 1 && custom.issues[0].message.find("needs its loss")
            != std::string::npos,
        "Feed lines: a custom line without its loss is reported");
    const auto checked = NecModelChecker{}.check(NecParser{}.parse(
        "CM NECWB feed source 2 1\nCM NECWB feed balun 2\nCE\nGW 1 3 0 0 0 1 0 0 .001\nGE 0\n"
        "EX 0 1 2 0 1 0\nFR 0 1 0 0 14 0\nEN\n"));
    expect(std::ranges::count_if(checked.diagnostics, [](const auto& diagnostic) {
               return diagnostic.category == "Feed system" && diagnostic.lineNumber == 1
                   && diagnostic.message.find("no EX card") != std::string::npos;
           }) == 1,
        "Feed lines: a source no EX card excites is reported on its line");
}

// A feed or match line Workbench cannot read, as one written by a newer version, is never
// changed or dropped when the Feed page writes the chain; the other lines change as little as
// they can, a line that says the same keeping its own text.
// Lines written by hand, in another order or more than once: an edit changes only the line that
// says what changed, and leaves the rest as they were written, in place.
void testFeedChainHandWritten()
{
    using namespace necwb::nec;
    using necwb::model::MatchKind;
    using necwb::model::MatchPlace;
    const std::string tail = "CE\nGW 1 21 0 -10 10 0 10 10 .001\nGE 0\nEX 0 1 11 0 1 0\nEN\n";
    const std::string shunt = "cm necwb match RADIO shunt-c 120pf\n";
    const std::string unknown = "CM NECWB feed tuner auto\n";
    const std::string balun = "CM NECWB feed balun 4:1 at=feedpoint\n";
    const std::string line = "CM NECWB feed line RG-213 length=66ft\n";
    const auto read = [](const std::string& deck) { return readFeedChain(NecParser{}.parse(deck)); };

    // Matching part first, then an unknown line, then the feed items.
    const auto deck = shunt + unknown + balun + line + tail;
    auto chain = *read(deck).chain;
    expect(withFeedChain(deck, chain) == deck, "Feed hand-written: the same chain changes nothing");
    auto ratio = chain;
    necwb::model::findBalun(ratio)->value = 9.0;
    expect(withFeedChain(deck, ratio)
            == shunt + unknown + "CM NECWB feed balun 9:1 at=feedpoint\n" + line + tail,
        "Feed hand-written: a new balun ratio changes the balun line only");
    auto ahead = chain;
    ahead.match.insert(ahead.match.begin(),
        {MatchKind::SeriesInductor, MatchPlace::Radio, 1.2e-6, std::nullopt, {}});
    const auto aheadDeck = withFeedChain(deck, ahead);
    expect(aheadDeck == "CM NECWB match radio series-l 1.2uH\n" + shunt + unknown + balun + line + tail
            && read(aheadDeck).chain == ahead,
        "Feed hand-written: a part added ahead of another goes before it, in the chain's order");
    auto behind = chain;
    behind.match.push_back({MatchKind::SeriesInductor, MatchPlace::Radio, 1.2e-6, std::nullopt, {}});
    expect(withFeedChain(deck, behind)
            == shunt + "CM NECWB match radio series-l 1.2uH\n" + unknown + balun + line + tail,
        "Feed hand-written: a part added behind another goes after it");
    auto noLine = chain;
    noLine.line.reset();
    // Moved to the radio end it goes first there, as the Feed page puts it.
    auto radioBalun = *necwb::model::findBalun(noLine);
    radioBalun.place = MatchPlace::Radio;
    std::erase_if(noLine.match, isBalun);
    noLine.match.insert(noLine.match.begin(), radioBalun);
    expect(withFeedChain(deck, noLine) == shunt + unknown + "CM NECWB feed balun 4:1 at=radio\n" + tail,
        "Feed hand-written: removing one item and changing another leaves the rest in place");

    // The same part twice, an unknown line between: the one changed is the one rewritten.
    const auto twice = "CM NECWB match radio shunt-c 120pF\n" + unknown
        + "CM NECWB match radio shunt-c 0.12nF\n" + tail;
    auto pair = *read(twice).chain;
    expect(withFeedChain(twice, pair) == twice,
        "Feed hand-written: equal parts, each spelled its own way, are kept as written");
    auto second = pair;
    second.match[1].value = 150e-12;
    expect(withFeedChain(twice, second) == "CM NECWB match radio shunt-c 120pF\n" + unknown
            + "CM NECWB match radio shunt-c 150pF\n" + tail,
        "Feed hand-written: changing the second of two equal parts rewrites the second");
    auto firstChanged = pair;
    firstChanged.match[0].value = 150e-12;
    expect(withFeedChain(twice, firstChanged) == "CM NECWB match radio shunt-c 150pF\n" + unknown
            + "CM NECWB match radio shunt-c 0.12nF\n" + tail,
        "Feed hand-written: changing the first of two equal parts rewrites the first");
    auto one = pair;
    one.match.pop_back();
    const auto oneDeck = withFeedChain(twice, one);
    expect(read(oneDeck).chain == one && oneDeck.find(unknown) != std::string::npos,
        "Feed hand-written: removing one of two equal parts leaves one, and the unknown line");

    // A feed item declared twice: the last one counts, so an edit rewrites that one, and the
    // first is left as written; removing the item removes both.
    const auto declaredTwice = balun + unknown + "CM NECWB feed balun 9:1\n" + line + tail;
    auto last = *read(declaredTwice).chain;
    expect(necwb::model::findBalun(last) && necwb::model::findBalun(last)->value == 9.0 && withFeedChain(declaredTwice, last) == declaredTwice,
        "Feed hand-written: a balun declared twice reads the last, and writing it changes nothing");
    auto sixteen = last;
    necwb::model::findBalun(sixteen)->value = 16.0;
    const auto sixteenDeck = withFeedChain(declaredTwice, sixteen);
    expect(sixteenDeck == balun + unknown + "CM NECWB feed balun 16:1 at=feedpoint\n" + line + tail
            && read(sixteenDeck).chain == sixteen,
        "Feed hand-written: the balun declared last is the one rewritten");
    auto none = last;
    std::erase_if(none.match, isBalun);
    expect(withFeedChain(declaredTwice, none) == unknown + line + tail,
        "Feed hand-written: removing a balun declared twice removes both lines");

    // A loss line for a preset line has no effect and is reported; an edit leaves it as it is,
    // and a custom line takes it over.
    const std::string loss = "CM NECWB feed loss 1.1dB/100ft@10MHz\n";
    const auto stray = balun + line + loss + tail;
    const auto strayRead = read(stray);
    auto presetEdit = *strayRead.chain;
    necwb::model::findBalun(presetEdit)->value = 9.0;
    const auto presetDeck = withFeedChain(stray, presetEdit);
    expect(strayRead.issues.size() == 1 && withFeedChain(stray, *strayRead.chain) == stray
            && presetDeck == "CM NECWB feed balun 9:1 at=feedpoint\n" + line + loss + tail
            && read(presetDeck).issues.size() == 1,
        "Feed hand-written: a loss line a preset line ignores is kept, and still reported");
    auto custom = *strayRead.chain;
    custom.line->type = necwb::model::CustomLineType;
    custom.line->characteristicImpedanceOhms = 75.0;
    custom.line->loss = {2.0, 10.0};
    const auto customDeck = withFeedChain(stray, custom);
    const auto customRead = read(customDeck);
    expect(customRead.issues.empty() && customRead.chain == custom
            && customDeck.find(loss) == std::string::npos && customDeck.find(balun) == 0,
        "Feed hand-written: a custom line rewrites the ignored loss line instead of adding one");
}

void testFeedChainUnknownLines()
{
    using namespace necwb::nec;
    using necwb::model::MatchKind;
    using necwb::model::MatchPlace;
    const std::string tail = "CE\nGW 1 21 0 -10 10 0 10 10 .001\nGE 0\nEX 0 1 11 0 1 0\nEN\n";
    const std::string balun = "CM NECWB feed balun 4:1 at=feedpoint\n";
    const std::string line = "CM NECWB feed line RG-213 length=66ft\n";
    // A kind a later Workbench might write, which this one cannot read.
    const std::string newer = "CM NECWB match 10ft choke 5kohm\n";
    // Readable, but not as Workbench writes it: kept while it says the same.
    const std::string shunt = "cm necwb match RADIO shunt-c 120pf\n";
    const std::string unknown = "CM NECWB feed tuner auto\n";
    const auto deck = "CM dipole\n" + balun + line + newer + shunt + unknown + tail;
    const auto read = readFeedChain(NecParser{}.parse(deck));
    expect(read.chain && read.issues.size() == 2 && read.lineNumbers.size() == 5
            && read.readLines.size() == 3 && read.chain->match.size() == 2,
        "Feed unknown lines: the unreadable lines are reported and left out of the chain");
    auto chain = *read.chain;

    expect(withFeedChain(deck, chain) == deck,
        "Feed unknown lines: writing the same chain changes nothing, its own spelling included");
    auto noBalun = chain;
    std::erase_if(noBalun.match, isBalun);
    expect(withFeedChain(deck, noBalun) == "CM dipole\n" + line + newer + shunt + unknown + tail,
        "Feed unknown lines: removing the balun removes its line only");
    auto changed = chain;
    changed.match[0].value = 150e-12;
    expect(withFeedChain(deck, changed) == "CM dipole\n" + balun + line + newer
                + "CM NECWB match radio shunt-c 150pF\n" + unknown + tail,
        "Feed unknown lines: a changed part is replaced where it stands");
    auto added = chain;
    added.match.push_back({MatchKind::SeriesInductor, MatchPlace::Radio, 1.2e-6, std::nullopt, {}});
    expect(withFeedChain(deck, added) == "CM dipole\n" + balun + line + newer + shunt
                + "CM NECWB match radio series-l 1.2uH\n" + unknown + tail,
        "Feed unknown lines: a new part goes after its neighbour, before the unknown line");
    auto first = chain;
    first.match.insert(first.match.begin(),
        {MatchKind::SeriesInductor, MatchPlace::Feedpoint, 1.2e-6, std::nullopt, {}});
    expect(withFeedChain(deck, first) == "CM dipole\n" + balun + line + newer
                + "CM NECWB match feedpoint series-l 1.2uH\n" + shunt + unknown + tail,
        "Feed unknown lines: a part added ahead of the first goes right before it");
    expect(withFeedChain(deck, std::nullopt) == "CM dipole\n" + newer + unknown + tail,
        "Feed unknown lines: removing the chain keeps the lines it cannot read, and the CE");
    // Removing a line before an unknown one keeps the unknown one where it was among the rest.
    const auto ordered = balun + line + unknown + "CM NECWB match radio shunt-c 120pF\n" + tail;
    auto withoutBalun = *readFeedChain(NecParser{}.parse(ordered)).chain;
    std::erase_if(withoutBalun.match, isBalun);
    expect(withFeedChain(ordered, withoutBalun)
            == line + unknown + "CM NECWB match radio shunt-c 120pF\n" + tail,
        "Feed unknown lines: the order around an unknown line is kept");
    // The lines left still read the same, the unknown ones still reported.
    const auto again = readFeedChain(NecParser{}.parse(withFeedChain(deck, added)));
    expect(again.chain && again.chain->match.size() == 3 && again.issues.size() == 2,
        "Feed unknown lines: written, the deck reads back the chain and the same issues");

    // Only unreadable lines: a new chain goes before the first of them, and they stay.
    const auto onlyNewer = "CM dipole\n" + newer + unknown + tail;
    necwb::model::FeedChain preset;
    preset.line = necwb::model::FeedLine{};
    preset.line->lengthMeters = 20.0;
    expect(withFeedChain(onlyNewer, preset)
            == "CM dipole\nCM NECWB feed line RG-213 length=20m\n" + newer + unknown + tail,
        "Feed unknown lines: with nothing readable, new lines go before the unreadable ones");
    expect(withFeedChain(onlyNewer, std::nullopt) == onlyNewer,
        "Feed unknown lines: with nothing readable, no chain changes nothing");

    // CR LF decks keep their line endings through every kind of edit.
    const std::string crlf = "CM dipole\r\nCM NECWB feed balun 4:1 at=feedpoint\r\n"
                             "CM NECWB match 10ft choke 5kohm\r\n"
                             "CM NECWB match radio shunt-c 120pF\r\nCE\r\nEN\r\n";
    auto crlfChain = *readFeedChain(NecParser{}.parse(crlf)).chain;
    std::erase_if(crlfChain.match, isBalun);
    crlfChain.match[0].value = 150e-12;
    crlfChain.match.push_back({MatchKind::SeriesInductor, MatchPlace::Radio, 1.2e-6, std::nullopt, {}});
    expect(withFeedChain(crlf, crlfChain) == "CM dipole\r\n"
                "CM NECWB match 10ft choke 5kohm\r\n"
                "CM NECWB match radio shunt-c 150pF\r\nCM NECWB match radio series-l 1.2uH\r\n"
                "CE\r\nEN\r\n",
        "Feed unknown lines: CR LF line endings are kept");
}

// The electrical order of positioned parts (docs/design/feed-chain-order.md): one main line cut
// into slices at each part along it, endpoint parts as before, and every #37/#38 deck in the
// order chainParts gave it: feedpoint parts in list order, the feedpoint balun, the line, the
// radio balun, the radio parts in list order.
// The Feed page's physical list (PR B): rows in electrical order with the antenna, slices and
// radio, labels by family in that order, and edits by id that move parts only among those at the
// same place, the balun included, each order surviving the deck.
void testFeedChainEdits()
{
    using namespace necwb::analysis;
    using namespace necwb::nec;
    using namespace necwb::model;
    const std::string tail = "CE\nGW 1 21 0 -10 10 0 10 10 .001\nGE 0\nEX 0 1 11 0 1 0\nEN\n";
    const auto read = [](const std::string& deck) { return *readFeedChain(NecParser{}.parse(deck)).chain; };
    // The worked example of docs/design/feed-chain-order.md §2.1.
    const std::string example = "CM NECWB feed balun 4:1 at=feedpoint loss=0.2dB\n"
                                "CM NECWB feed line RG-213 length=66ft\n"
                                "CM NECWB match feedpoint series-l 1.2uH q=200\n"
                                "CM NECWB match 10ft open-stub RG-213 length=2.4ft\n"
                                "CM NECWB match 25ft shunt-c 120pF\n"
                                "CM NECWB match radio transformer 2:1\n" + tail;
    auto chain = read(example);
    const auto rowsText = [](const FeedChain& shown) {
        std::string text;
        for (const auto& row : networkRows(shown)) {
            switch (row.kind) {
            case NetworkRow::Kind::Antenna: text += "ANT "; break;
            case NetworkRow::Kind::Radio: text += "RADIO"; break;
            case NetworkRow::Kind::Slice:
                text += std::to_string(static_cast<int>(std::lround(row.fromMeters / 0.3048))) + "-"
                    + std::to_string(static_cast<int>(std::lround(row.toMeters / 0.3048))) + " ";
                break;
            case NetworkRow::Kind::Part:
                text += row.label + (row.warning.empty() ? " " : "! ");
                break;
            }
        }
        return text;
    };
    expect(rowsText(chain) == "ANT L1 B2 0-10 OS3 10-25 C4 25-66 T5 RADIO",
        "Feed list: the worked example's rows in electrical order, labelled by family");
    const auto labels = partLabels(chain);
    expect(labels.size() == 5 && labels[0] == "L1" && labels[4] == "B2" && labels[1] == "OS3"
            && labels[3] == "T5",
        "Feed list: labels by index in match, numbered in electrical order");
    const auto id = [&chain](std::string_view label) {
        const auto labels = partLabels(chain);
        return chain.match[static_cast<std::size_t>(std::ranges::find(labels, label) - labels.begin())].id;
    };
    // ↑ and ↓ only among parts at the same place.
    expect(moveNeighbour(chain, id("B2"), -1) && !moveNeighbour(chain, id("B2"), 1)
            && !moveNeighbour(chain, id("OS3"), -1) && !moveNeighbour(chain, id("OS3"), 1)
            && !moveNeighbour(chain, id("L1"), -1) && !moveNeighbour(chain, id("T5"), 1),
        "Feed list: a part moves only past one at the same place");
    // The balun moved ahead of the series L: the ordered spelling, and it reads back so.
    const auto balunId = id("B2");
    const auto seriesL = id("L1");
    expect(movePart(chain, balunId, -1) && rowsText(chain) == "ANT B1 L2 0-10 OS3 10-25 C4 25-66 T5 RADIO"
            && chain.match[*partIndex(chain, balunId)].kind == MatchKind::Balun,
        "Feed list: the balun moves ahead of a feedpoint part, keeping its id");
    const auto moved = withFeedChain(example, chain);
    expect(moved.find("feed balun") == std::string::npos
            && moved.find("CM NECWB match feedpoint balun 4:1 loss=0.2dB\nCM NECWB match feedpoint series-l")
                != std::string::npos
            && read(moved) == chain,
        "Feed list: a reordered balun is written in the ordered spelling and reads back");
    // Moved back: the deck now spells the balun as a match line, which an edit keeps (§4.3).
    const auto back = movePart(chain, balunId, 1) ? withFeedChain(moved, chain) : std::string{};
    expect(back.find("CM NECWB match feedpoint series-l 1.2uH q=200\nCM NECWB match feedpoint balun 4:1 "
                     "loss=0.2dB\nCM NECWB match 10ft") != std::string::npos
            && read(back) == chain && rowsText(chain).starts_with("ANT L1 B2 0-10"),
        "Feed list: moved back, the balun keeps its ordered spelling, after the series L");
    // Moving changes no other line: the stub, shunt C and transformer stay where they were.
    expect(moved.find("CM NECWB match feedpoint series-l 1.2uH q=200\nCM NECWB match 10ft open-stub "
                      "RG-213 length=2.4ft\nCM NECWB match 25ft shunt-c 120pF\nCM NECWB match radio "
                      "transformer 2:1\n") != std::string::npos,
        "Feed list: a move leaves the other match lines in their order");
    // Two parts at the same distance swap, and the order is saved.
    auto shuntL = MatchElement{};
    shuntL.kind = MatchKind::ShuntInductor;
    shuntL.value = 2e-6;
    const auto shuntC = id("C4");
    const auto at = insertPart(chain, shuntC, shuntL);
    expect(chain.match[at].place == MatchPlace::Along && chain.match[at].distanceMeters
            == chain.match[*partIndex(chain, shuntC)].distanceMeters
            && rowsText(chain) == "ANT L1 B2 0-10 OS3 10-25 C4 L5 25-66 T6 RADIO",
        "Feed list: + puts the new part right after the selected one, at its distance");
    const auto before = chain;
    expect(movePart(chain, shuntC, 1) && !(chain == before)
            && rowsText(chain) == "ANT L1 B2 0-10 OS3 10-25 L4 C5 25-66 T6 RADIO"
            && read(withFeedChain(example, chain)) == chain,
        "Feed list: parts at one distance swap, and the order reads back");
    // Nothing selected: last at the feedpoint end, after the balun.
    auto seriesC = MatchElement{};
    seriesC.kind = MatchKind::SeriesCapacitor;
    seriesC.value = 100e-12;
    const auto last = insertPart(chain, std::nullopt, seriesC);
    expect(chain.match[last].place == MatchPlace::Feedpoint
            && rowsText(chain).starts_with("ANT L1 B2 C3 0-10"),
        "Feed list: + with nothing selected adds last at the feedpoint end");
    // One balun.
    expect(!canAddBalun(chain) && canAddBalun(read("CM NECWB feed line RG-213 length=1m\n" + tail)),
        "Feed list: a second balun cannot be added");
    // Place changes go next to the line; along keeps the distance.
    expect(setPartPlace(chain, seriesL, MatchPlace::Radio)
            && rowsText(chain) == "ANT B1 C2 0-10 OS3 10-25 L4 C5 25-66 L6 T7 RADIO"
            && !setPartPlace(chain, seriesL, MatchPlace::Radio),
        "Feed list: a part moved to the radio end goes first there");
    // Removal by id; the remaining ids stay.
    const auto ids = [](const FeedChain& shown) {
        std::vector<std::uint64_t> all;
        for (const auto& part : shown.match) all.push_back(part.id);
        return all;
    };
    auto removed = chain;
    expect(removePart(removed, balunId) && removed.match.size() == chain.match.size() - 1
            && !partIndex(removed, balunId) && ids(removed).size() == ids(chain).size() - 1
            && !removePart(removed, balunId),
        "Feed list: a part is removed by id");
    // A warning on its row; no line: no slices, parts along it collapse and warn.
    auto past = chain;
    past.match[*partIndex(past, shuntC)].distanceMeters = 80 * 0.3048;
    expect(rowsText(past).find("C6! RADIO") == std::string::npos && rowsText(past).find("!") != std::string::npos,
        "Feed list: a part past the line's end is warned about on its row");
    auto lineless = chain;
    lineless.line.reset();
    expect(rowsText(lineless) == "ANT B1 C2 OS3! L4! C5! L6 T7 RADIO",
        "Feed list: without a line there are no slices and parts along it warn");
    // A drag changes one part: that is the part it selects.
    auto dragged = chain;
    dragged.match[*partIndex(dragged, shuntC)].value *= 1.5;
    expect(changedPart(chain, dragged) == shuntC && !changedPart(chain, chain),
        "Feed list: the part a chart drag changed is found by id");
}

// A part the deck gives a value it cannot have stays a part: read, listed with a warning,
// reported by Model Check, written back unchanged, and refused by the calculation, so the feed
// system cannot be worked out. Two reads of one deck share ids through adoptPartIds.
void testFeedChainBadValues()
{
    using namespace necwb::analysis;
    using namespace necwb::nec;
    using namespace necwb::model;
    const std::string tail = "CE\nGW 1 21 0 -10 10 0 10 10 .001\nGE 0\nEX 0 1 11 0 1 0\nEN\n";
    const auto read = [](const std::string& deck) { return readFeedChain(NecParser{}.parse(deck)); };
    const std::array<std::pair<const char*, const char*>, 13> bad{{
        {"CM NECWB match feedpoint balun 0:1", "ratio must be above 0"},
        {"CM NECWB match feedpoint balun -2:1", "ratio must be above 0"},
        {"CM NECWB feed balun 0:1 at=feedpoint", "ratio must be above 0"},
        {"CM NECWB match feedpoint balun 4:1 loss=-1dB", "loss must be 0 dB or more"},
        {"CM NECWB match radio transformer 0:1", "ratio must be above 0"},
        {"CM NECWB match feedpoint series-l 0uH", "value must be above 0"},
        {"CM NECWB match feedpoint shunt-c -5pF", "value must be above 0"},
        {"CM NECWB match feedpoint series-r 0ohm", "value must be above 0"},
        {"CM NECWB match feedpoint shunt-l 1uH q=0", "Q must be above 0"},
        {"CM NECWB match 1m open-stub RG-213 length=-1m", "length must be 0 or more"},
        {"CM NECWB match radio line custom z0=0 vf=0.66 length=1m", "Z0 must be above 0"},
        {"CM NECWB match radio short-stub custom z0=50 vf=1.5 length=1m", "VF must be above 0 and at most 1"},
        {"CM NECWB match radio short-stub custom z0=50 vf=0 length=1m", "VF must be above 0 and at most 1"},
    }};
    for (const auto& [line, problem] : bad) {
        const auto deck = "CM NECWB feed line RG-213 length=10m\n" + std::string(line) + "\n" + tail;
        const auto got = read(deck);
        const auto issue = std::ranges::find_if(got.issues, [&](const auto& found) {
            return found.lineNumber == 2 && found.message.find(problem) != std::string::npos
                && found.message.find("cannot be worked out") != std::string::npos;
        });
        const auto rows = got.chain ? networkRows(*got.chain) : std::vector<NetworkRow>{};
        const auto row = std::ranges::find(rows, NetworkRow::Kind::Part, &NetworkRow::kind);
        const auto ok = got.chain && got.chain->match.size() == 1 && issue != got.issues.end()
            && row != rows.end() && row->warning.find(problem) != std::string::npos
            && !feedChainTwoPort(*got.chain, 14.2, 50.0)
            && !impedanceAtPlane(*got.chain, 14.2, 50.0, {50.0, 0.0}, ReferencePlane::Feedpoint,
                ReferencePlane::Radio)
            && withFeedChain(deck, got.chain) == deck && read(withFeedChain(deck, got.chain)).chain == got.chain;
        if (!ok) std::fprintf(stderr, "bad value: %s\n", line);
        expect(ok, "Feed values: a part with a value it cannot have is kept, listed, warned about, "
                   "written back unchanged and stops the chain being worked out");
    }
    // A value that is not a number at all is still unreadable, kept as written (#40).
    const auto unreadable = read("CM NECWB match feedpoint shunt-c lots\n" + tail);
    expect((!unreadable.chain || unreadable.chain->match.empty()) && unreadable.issues.size() == 1,
        "Feed values: a value that is not a number leaves the line unreadable");
    // Edited to something usable, the part works out again.
    auto fixed = *read("CM NECWB feed line RG-213 length=10m\nCM NECWB match feedpoint balun 0:1\n" + tail).chain;
    fixed.match[0].value = 4.0;
    expect(feedChainTwoPort(fixed, 14.2, 50.0).has_value() && partWarnings(fixed).empty(),
        "Feed values: a part given a usable value works out");

    // Two reads of one deck: equal networks, different ids; adoptPartIds shares them.
    const std::string deck = "CM NECWB feed line RG-213 length=66ft\nCM NECWB match 25ft shunt-c 120pF\n"
                             "CM NECWB match feedpoint series-l 1uH\nCM NECWB match radio transformer 2:1\n" + tail;
    auto first = *read(deck).chain;
    const auto second = *read(deck).chain;
    const auto idsInOrder = [](const FeedChain& chain) {
        std::vector<std::uint64_t> ids;
        for (const auto index : electricalOrder(chain)) ids.push_back(chain.match[index].id);
        return ids;
    };
    expect(first == second && idsInOrder(first) != idsInOrder(second) && adoptPartIds(first, second)
            && idsInOrder(first) == idsInOrder(second) && !adoptPartIds(first, second),
        "Feed ids: a second read of the same network hands its ids over");
    auto other = second;
    other.match[0].value *= 2.0;
    const auto before = idsInOrder(first);
    auto kept = first;
    expect(!adoptPartIds(kept, other) && idsInOrder(kept) == before,
        "Feed ids: a different network hands over nothing");
}

void testFeedChainOrder()
{
    using namespace necwb::analysis;
    using namespace necwb::nec;
    using necwb::model::FeedChain;
    using necwb::model::FeedLine;
    using necwb::model::MatchElement;
    using necwb::model::MatchKind;
    using necwb::model::MatchPlace;
    const std::string tail = "CE\nGW 1 21 0 -10 10 0 10 10 .001\nGE 0\nEX 0 1 11 0 1 0\nEN\n";
    const auto read = [](const std::string& deck) { return readFeedChain(NecParser{}.parse(deck)); };
    // A step as text: "line", "B" for the balun, else the kind and value of the part.
    const auto describe = [](const FeedChain& chain) {
        std::vector<std::string> steps;
        for (const auto& step : electricalSequence(chain)) {
            if (step.kind == ChainStep::Kind::Slice) {
                steps.push_back("line");
                continue;
            }
            const auto& part = chain.match[step.index];
            steps.push_back(part.kind == MatchKind::Balun ? std::string("B")
                                                         : std::to_string(part.value));
        }
        return steps;
    };

    // Every legacy combination, written as #37/#38 wrote it, its radio parts listed first.
    auto legacyCases = 0;
    auto legacyOrdered = true;
    auto legacyKept = true;
    for (const auto feedpointParts : {0, 1, 2}) {
        for (const auto balun : {0, 1, 2}) {
            for (const auto line : {false, true}) {
                for (const auto radioParts : {0, 1, 2}) {
                    std::string deck = "CM legacy\n";
                    std::vector<std::string> expected;
                    if (balun != 0)
                        deck += std::string("CM NECWB feed balun 4:1 at=")
                            + (balun == 1 ? "feedpoint" : "radio") + "\n";
                    if (line) deck += "CM NECWB feed line RG-213 length=66ft\n";
                    for (auto index = 0; index < radioParts; ++index)
                        deck += "CM NECWB match radio series-r " + std::to_string(20 + index) + "ohm\n";
                    for (auto index = 0; index < feedpointParts; ++index)
                        deck += "CM NECWB match feedpoint series-r " + std::to_string(10 + index) + "ohm\n";
                    for (auto index = 0; index < feedpointParts; ++index)
                        expected.push_back(std::to_string(10.0 + index));
                    if (balun == 1) expected.push_back("B");
                    if (line) expected.push_back("line");
                    if (balun == 2) expected.push_back("B");
                    for (auto index = 0; index < radioParts; ++index)
                        expected.push_back(std::to_string(20.0 + index));
                    deck += tail;
                    const auto result = read(deck);
                    if (!result.chain) continue;
                    ++legacyCases;
                    legacyOrdered = legacyOrdered && result.issues.empty()
                        && describe(*result.chain) == expected;
                    legacyKept = legacyKept && withFeedChain(deck, *result.chain) == deck;
                }
            }
        }
    }
    expect(legacyCases == 53 && legacyOrdered,
        "Feed order: every #37/#38 combination keeps its electrical order");
    expect(legacyKept, "Feed order: every #37/#38 deck writes back byte for byte");
    // A feedpoint balun read before the feedpoint parts still follows them.
    const auto balunFirst = read("CM NECWB feed balun 4:1 at=feedpoint\n"
                                 "CM NECWB match feedpoint series-r 10ohm\n" + tail);
    expect(balunFirst.chain && describe(*balunFirst.chain) == std::vector<std::string>{
               std::to_string(10.0), "B"},
        "Feed order: the legacy feedpoint balun is last at the feedpoint wherever its line is");

    // The worked example: one 66 ft RG-213 line, an open stub at 10 ft, a shunt C at 25 ft.
    const auto example = "CM NECWB feed balun 4:1 at=feedpoint loss=0.2dB\n"
                         "CM NECWB feed line RG-213 length=66ft\n"
                         "CM NECWB match feedpoint series-l 1.2uH q=200\n"
                         "CM NECWB match 10ft open-stub RG-213 length=2.4ft\n"
                         "CM NECWB match 25ft shunt-c 120pF\n"
                         "CM NECWB match radio transformer 2:1\n" + tail;
    const auto exampleRead = read(example);
    const auto foot = 0.3048;
    const auto sameMeters = [](double first, double second) { return std::abs(first - second) < 1.0e-12; };
    const auto sequence = exampleRead.chain ? electricalSequence(*exampleRead.chain)
                                            : std::vector<ChainStep>{};
    const auto slice = [&](std::size_t at, double from, double to) {
        return at < sequence.size() && sequence[at].kind == ChainStep::Kind::Slice
            && sameMeters(sequence[at].fromMeters, from * foot) && sameMeters(sequence[at].toMeters, to * foot);
    };
    const auto partAt = [&](std::size_t at, MatchKind kind) {
        return at < sequence.size() && sequence[at].kind == ChainStep::Kind::Part
            && exampleRead.chain->match[sequence[at].index].kind == kind;
    };
    expect(exampleRead.issues.empty() && sequence.size() == 8 && partAt(0, MatchKind::SeriesInductor)
            && partAt(1, MatchKind::Balun) && slice(2, 0.0, 10.0) && partAt(3, MatchKind::OpenStub)
            && slice(4, 10.0, 25.0) && partAt(5, MatchKind::ShuntCapacitor) && slice(6, 25.0, 66.0)
            && partAt(7, MatchKind::Transformer),
        "Feed order: parts along the line cut it into slices between them");
    expect(exampleRead.chain && withFeedChain(example, *exampleRead.chain) == example
            && feedChainLines(*exampleRead.chain).size() == 6,
        "Feed order: positioned parts write back as they were written");
    const auto& stubPart = exampleRead.chain->match[1];
    expect(stubPart.place == MatchPlace::Along && stubPart.distanceInFeet
            && sameMeters(stubPart.distanceMeters, 10.0 * foot) && stubPart.line.lengthInFeet,
        "Feed order: a distance is read in its unit");

    // Ids: a new one for each part, kept by copies, never compared.
    MatchElement first;
    MatchElement second;
    auto copy = first;
    expect(first.id != second.id && copy.id == first.id && first == second,
        "Feed ids: new parts differ, copies keep theirs, and ids are not compared");
    const auto again = read(withFeedChain(example, *exampleRead.chain));
    expect(again.chain && *again.chain == *exampleRead.chain
            && again.chain->match[0].id != exampleRead.chain->match[0].id,
        "Feed ids: a chain written and read back is equal, with new ids");
    // Equality is electrical: other places in another list order are equal, the same place not.
    FeedChain listed;
    // The series L at the feedpoint and the transformer at the radio.
    listed.match = {exampleRead.chain->match[3], exampleRead.chain->match[0]};
    FeedChain reversed;
    reversed.match = {exampleRead.chain->match[0], exampleRead.chain->match[3]};
    auto samePlace = reversed;
    samePlace.match[1].place = MatchPlace::Feedpoint;
    auto swapped = samePlace;
    std::swap(swapped.match[0], swapped.match[1]);
    expect(listed == reversed && !(samePlace == swapped),
        "Feed equality: list order counts only among parts at the same place");
    // A distance counts only along the line.
    auto atFeedpoint = exampleRead.chain->match[0];
    auto movedAway = atFeedpoint;
    movedAway.distanceMeters = 5.0;
    expect(atFeedpoint == movedAway, "Feed equality: an endpoint part has no distance");

    // Parts at the same distance keep list order; the balun is ordered like any other part.
    FeedLine ideal;
    ideal.type = necwb::model::CustomLineType;
    ideal.characteristicImpedanceOhms = 50.0;
    ideal.velocityFactor = 1.0;
    ideal.loss = {10.0, 0.0};
    ideal.lengthMeters = 10.0;
    MatchElement stub;
    stub.kind = MatchKind::OpenStub;
    stub.place = MatchPlace::Along;
    stub.distanceMeters = 4.0;
    stub.line = ideal;
    stub.line.lengthMeters = 1.3;
    auto balunAt4 = necwb::model::makeBalun(4.0, 0.0, MatchPlace::Along);
    balunAt4.distanceMeters = 4.0;
    FeedChain stubFirst;
    stubFirst.line = ideal;
    stubFirst.match = {stub, balunAt4};
    FeedChain balunFirst2 = stubFirst;
    std::swap(balunFirst2.match[0], balunFirst2.match[1]);
    const auto radioZ = [](const FeedChain& chain) {
        return impedanceAtPlane(chain, 14.2, 50.0, {120.0, -40.0}, ReferencePlane::Feedpoint,
            ReferencePlane::Radio);
    };
    const auto stubThenBalun = radioZ(stubFirst);
    const auto balunThenStub = radioZ(balunFirst2);
    expect(stubThenBalun && balunThenStub && std::abs(*stubThenBalun - *balunThenStub) > 1.0,
        "Feed order: a stub before the balun differs from one after it at the same distance");
    expect(!(stubFirst == balunFirst2), "Feed order: the two orders are different chains");
    const auto orderDeck = [&](const FeedChain& chain) { return withFeedChain("CM order\nCE\nEN\n", chain); };
    const auto stubFirstDeck = orderDeck(stubFirst);
    const auto balunFirstDeck = orderDeck(balunFirst2);
    expect(stubFirstDeck.find("CM NECWB match 4m open-stub") < stubFirstDeck.find("CM NECWB match 4m balun 4:1")
            && balunFirstDeck.find("CM NECWB match 4m balun 4:1") < balunFirstDeck.find("CM NECWB match 4m open-stub")
            && read(stubFirstDeck).chain == stubFirst && read(balunFirstDeck).chain == balunFirst2,
        "Feed order: same-place order, the balun's included, is written and read back");
    // The legacy spelling only where it says the right order.
    FeedChain legacySpelled;
    auto feedpointStub = stub;
    feedpointStub.place = MatchPlace::Feedpoint;
    legacySpelled.match = {feedpointStub, necwb::model::makeBalun(4.0)};
    FeedChain orderedSpelled;
    orderedSpelled.match = {necwb::model::makeBalun(4.0), feedpointStub};
    const auto legacyLines = feedChainLines(legacySpelled);
    const auto orderedLines = feedChainLines(orderedSpelled);
    expect(legacyLines.size() == 2 && legacyLines[0] == "CM NECWB feed balun 4:1 at=feedpoint"
            && orderedLines.size() == 2 && orderedLines[0] == "CM NECWB match feedpoint balun 4:1"
            && read(orderDeck(orderedSpelled)).chain == orderedSpelled,
        "Feed order: a balun ahead of a feedpoint part is written as a match line, in order");
    FeedChain radioOrdered;
    auto radioStub = stub;
    radioStub.place = MatchPlace::Radio;
    auto radioBalun = necwb::model::makeBalun(9.0, 0.5, MatchPlace::Radio);
    radioOrdered.match = {radioStub, radioBalun};
    const auto radioLines = feedChainLines(radioOrdered);
    FeedChain radioLegacy;
    radioLegacy.match = {radioBalun, radioStub};
    expect(radioLines.back() == "CM NECWB match radio balun 9:1 loss=0.5dB"
            && feedChainLines(radioLegacy).front() == "CM NECWB feed balun 9:1 at=radio loss=0.5dB",
        "Feed order: at the radio end the legacy spelling is first, the match spelling anywhere");
    // A balun written as a match line stays one while it can, even where the feed spelling would
    // do; a hand-written one is not respelled by an unrelated edit.
    const auto handOrdered = "CM NECWB match feedpoint series-r 10ohm\nCM NECWB match feedpoint balun 4:1\n"
                             "CM NECWB feed line RG-213 length=66ft\n" + tail;
    auto handChain = *read(handOrdered).chain;
    handChain.line->lengthMeters = 30.0;
    handChain.line->lengthInFeet = false;
    expect(withFeedChain(handOrdered, handChain)
            == "CM NECWB match feedpoint series-r 10ohm\nCM NECWB match feedpoint balun 4:1\n"
               "CM NECWB feed line RG-213 length=30m\n" + tail,
        "Feed order: a balun written as a match line keeps its spelling through another edit");

    // Two balun lines: the last counts; with a match one involved, the other is reported and kept.
    const auto twoBaluns = "CM NECWB match feedpoint balun 9:1\nCM NECWB feed tuner auto\n"
                           "CM NECWB feed balun 4:1 at=radio\nCM NECWB feed line RG-213 length=66ft\n" + tail;
    const auto twoRead = read(twoBaluns);
    auto twoChain = *twoRead.chain;
    twoChain.line->lengthMeters = 10.0;
    twoChain.line->lengthInFeet = false;
    expect(twoRead.issues.size() == 2 && twoRead.issues[1].lineNumber == 1
            && necwb::model::findBalun(twoChain)->value == 4.0
            && std::ranges::count_if(twoChain.match, isBalun) == 1
            && withFeedChain(twoBaluns, twoChain)
                == "CM NECWB match feedpoint balun 9:1\nCM NECWB feed tuner auto\n"
                   "CM NECWB feed balun 4:1 at=radio\nCM NECWB feed line RG-213 length=10m\n" + tail,
        "Feed order: of two baluns the last counts, and the other is reported and kept");
    // Removing the balun leaves none to count: the overridden lines go with it.
    auto noBaluns = *twoRead.chain;
    std::erase_if(noBaluns.match, isBalun);
    const auto noBalunsDeck = withFeedChain(twoBaluns, noBaluns);
    const auto noBalunsRead = read(noBalunsDeck);
    expect(noBalunsDeck == "CM NECWB feed tuner auto\nCM NECWB feed line RG-213 length=66ft\n" + tail
            && noBalunsRead.chain && !necwb::model::findBalun(*noBalunsRead.chain)
            && noBalunsRead.issues.size() == 1,
        "Feed order: removing the balun removes the match-spelled balun it overrode");
    const auto oldOverridden = "CM NECWB feed balun 4:1 at=feedpoint\nCM NECWB feed tuner auto\n"
                               "CM NECWB match feedpoint balun 9:1\n" + tail;
    auto oldChain = *read(oldOverridden).chain;
    std::erase_if(oldChain.match, isBalun);
    const auto oldDeck = withFeedChain(oldOverridden, oldChain);
    const auto oldRead = read(oldDeck);
    expect(necwb::model::findBalun(*read(oldOverridden).chain)->value == 9.0
            && oldDeck.find("balun") == std::string::npos
            && (!oldRead.chain || !necwb::model::findBalun(*oldRead.chain)),
        "Feed order: removing the balun removes the old-style balun line it overrode");
    const auto twoOld = "CM NECWB feed balun 4:1\nCM NECWB feed balun 9:1\nCM NECWB feed line RG-213 length=1m\n" + tail;
    auto twoOldChain = *read(twoOld).chain;
    std::erase_if(twoOldChain.match, isBalun);
    const auto twoOldRead = read(withFeedChain(twoOld, twoOldChain));
    expect(twoOldRead.chain && !necwb::model::findBalun(*twoOldRead.chain),
        "Feed order: removing a balun written twice the old way leaves none");
    // The balun that counts written above the one it overrides: still the one that counts.
    auto movedBalun = *twoRead.chain;
    auto* counting = necwb::model::findBalun(movedBalun);
    counting->place = MatchPlace::Along;
    counting->distanceMeters = 3.0;
    const auto movedDeck = withFeedChain(twoBaluns, movedBalun);
    const auto movedRead = read(movedDeck);
    expect(movedRead.chain && *movedRead.chain == movedBalun
            && movedDeck.find("balun 9:1") != std::string::npos && movedRead.issues.size() == 2,
        "Feed order: a balun moved below the one it overrides keeps that one, still reported");
    // Written above the one it overrides, which would then count: that one goes.
    const auto above = "CM NECWB match radio shunt-c 10pF\nCM NECWB match feedpoint balun 9:1\n"
                       "CM NECWB feed balun 4:1 at=radio\n" + tail;
    auto aboveChain = *read(above).chain;
    auto* aboveBalun = necwb::model::findBalun(aboveChain);
    aboveBalun->place = MatchPlace::Along;
    aboveBalun->distanceMeters = 3.0;
    const auto aboveDeck = withFeedChain(above, aboveChain);
    const auto aboveRead = read(aboveDeck);
    expect(aboveRead.chain && *aboveRead.chain == aboveChain
            && aboveDeck.find("balun 9:1") == std::string::npos,
        "Feed order: a balun written above the one it overrides removes that one");
}

// The place grammar and the length rules: a distance is kept as written whatever the line's
// length; past the end it is worked out at the end, and without a line at the feedpoint end,
// with a warning naming where.
void testFeedChainPositions()
{
    using namespace necwb::analysis;
    using namespace necwb::nec;
    using necwb::model::FeedChain;
    using necwb::model::MatchKind;
    using necwb::model::MatchPlace;
    const std::string tail = "CE\nGW 1 21 0 -10 10 0 10 10 .001\nGE 0\nEX 0 1 11 0 1 0\nFR 0 1 0 0 14.2 0\nEN\n";
    const auto read = [](const std::string& deck) { return readFeedChain(NecParser{}.parse(deck)); };

    const auto places = read("CM NECWB feed line RG-213 length=20m\n"
                             "CM NECWB match FEEDPOINT shunt-c 10pF\nCM NECWB match 10FT shunt-c 20pF\n"
                             "CM NECWB match 3.2m shunt-c 30pF\nCM NECWB match 0ft shunt-c 40pF\n"
                             "CM NECWB match Radio shunt-c 50pF\n"
                             "CM NECWB match 12.34567890123ft shunt-c 60pF\n" + tail);
    const auto& parts = places.chain->match;
    expect(places.issues.empty() && parts.size() == 6 && parts[0].place == MatchPlace::Feedpoint
            && parts[1].place == MatchPlace::Along && parts[1].distanceInFeet
            && std::abs(parts[1].distanceMeters - 3.048) < 1.0e-12
            && parts[2].place == MatchPlace::Along && !parts[2].distanceInFeet
            && parts[2].distanceMeters == 3.2 && parts[3].place == MatchPlace::Along
            && parts[3].distanceMeters == 0.0 && parts[4].place == MatchPlace::Radio,
        "Feed places: feedpoint, radio and distances in ft or m, in any case");
    const auto lines = feedChainLines(*places.chain);
    expect(lines.size() == 7 && lines[2] == "CM NECWB match 10ft shunt-c 20pF"
            && lines[3] == "CM NECWB match 3.2m shunt-c 30pF" && lines[4] == "CM NECWB match 0ft shunt-c 40pF"
            && lines[6] == "CM NECWB match 12.3456789ft shunt-c 60pF",
        "Feed places: a distance is written in its own unit, to 10 significant digits");

    const auto bad = read("CM NECWB match 10 shunt-c 1pF\nCM NECWB match -2ft shunt-c 1pF\n"
                          "CM NECWB match tenft shunt-c 1pF\nCM NECWB feed balun 4:1 at=10ft\n"
                          "CM NECWB match radio balun\nCM NECWB match radio balun 4:1 q=3\n" + tail);
    const auto message = [&bad](std::size_t index) {
        return index < bad.issues.size() ? bad.issues[index].message : std::string{};
    };
    expect(bad.issues.size() == 6 && bad.chain && bad.chain->match.empty()
            && message(0) == "Match part: unknown place \"10\"; expected feedpoint, radio or a distance "
                             "such as 10ft or 3m"
            && message(1) == "Match part: a distance along the line must be 0 or more, in ft or m"
            && message(3).find("CM NECWB match 10ft balun 4:1") != std::string::npos
            && message(4).find("ratio") != std::string::npos
            && message(5).find("loss=") != std::string::npos,
        "Feed places: bad places, a feed balun along the line and bad balun lines are refused");
    const auto balunLine = read("CM NECWB match 7.5m balun 4:1 loss=0.25dB\nCM NECWB match radio balun 1:1\n" + tail);
    const auto* balun = balunLine.chain ? necwb::model::findBalun(*balunLine.chain) : nullptr;
    expect(balun && balun->value == 1.0 && balun->lossDb == 0.0 && balunLine.chain->match.size() == 1
            && balunLine.issues.size() == 1 && balunLine.issues[0].lineNumber == 1,
        "Feed places: a balun as a match line, with or without loss");

    // Past the end: worked out at the end, kept as written, and warned about with both.
    const auto past = "CM NECWB feed line RG-213 length=66ft\nCM NECWB match 80ft shunt-c 120pF\n"
                      "CM NECWB match 70ft shunt-c 10pF\n" + tail;
    const auto pastRead = read(past);
    auto atEnd = *pastRead.chain;
    atEnd.match[0].distanceMeters = atEnd.match[1].distanceMeters = 66.0 * 0.3048;
    const auto sequence = electricalSequence(*pastRead.chain);
    const auto pastZ = impedanceAtPlane(*pastRead.chain, 14.2, 50.0, {70.0, 30.0},
        ReferencePlane::Feedpoint, ReferencePlane::Radio);
    const auto endZ = impedanceAtPlane(atEnd, 14.2, 50.0, {70.0, 30.0}, ReferencePlane::Feedpoint,
        ReferencePlane::Radio);
    expect(pastRead.issues.size() == 2 && pastRead.issues[0].lineNumber == 2
            && pastRead.issues[0].message
                == "Shunt C at 80 ft is past the end of the 66 ft line: worked out at 66 ft"
            && sequence.size() == 3 && sequence[1].index == 1 && sequence[2].index == 0
            && pastZ && endZ && std::abs(*pastZ - *endZ) < 1.0e-12
            && withFeedChain(past, *pastRead.chain) == past,
        "Feed positions: past the end is worked out at the end, in order, kept and warned about");
    // No line, or a line of length 0: everything along collapses to 0, nothing is rewritten.
    auto noLine = *pastRead.chain;
    noLine.line.reset();
    const auto noLineDeck = withFeedChain(past, noLine);
    const auto noLineRead = read(noLineDeck);
    expect(noLineDeck == "CM NECWB match 80ft shunt-c 120pF\nCM NECWB match 70ft shunt-c 10pF\n" + tail
            && noLineRead.issues.size() == 2
            && noLineRead.issues[0].message == "Shunt C at 80 ft has no line to sit on: worked out at "
                                               "the feedpoint end, after the feedpoint parts"
            && electricalSequence(noLine).size() == 2,
        "Feed positions: removing the line keeps the parts along it and warns");
    auto zeroLine = *pastRead.chain;
    zeroLine.line->lengthMeters = 0.0;
    const auto zeroSequence = electricalSequence(zeroLine);
    expect(necwb::model::partWarnings(zeroLine).size() == 2 && zeroSequence.size() == 3
            && zeroSequence[2].kind == ChainStep::Kind::Slice && zeroSequence[2].toMeters == 0.0,
        "Feed positions: a line of length 0 still appears once, after the parts collapsed onto it");
    // A line with nothing along it is one slice, and a zero-length one is still there.
    FeedChain plain;
    plain.line = necwb::model::FeedLine{};
    expect(electricalSequence(plain).size() == 1, "Feed positions: a line of length 0 is one step");
    // Moving a part leaves the solver's deck alone.
    const auto moved = withFeedChain(past, [&] {
        auto chain = *pastRead.chain;
        chain.match[0].distanceMeters = 3.0;
        chain.match[0].distanceInFeet = false;
        return chain;
    }());
    expect(moved != past && solverDeckIdentity(moved) == solverDeckIdentity(past),
        "Feed positions: moving a part leaves the solver input alone");
}

// Shorted shunt stubs on a lossless 50 Ω line (VF 1, so λ = c/f), placed where the line's
// admittance crosses g = 1. Every expected value was worked out by hand
// (docs/design/feed-chain-order.md §12.1) and is written here as a number.
void testSingleStubMatch()
{
    using namespace necwb::analysis;
    using necwb::model::FeedChain;
    using necwb::model::FeedLine;
    using necwb::model::MatchElement;
    using necwb::model::MatchKind;
    using necwb::model::MatchPlace;
    constexpr auto frequency = 14.2;
    constexpr auto wavelength = 21.112144929577465;
    FeedLine ideal;
    ideal.type = necwb::model::CustomLineType;
    ideal.characteristicImpedanceOhms = 50.0;
    ideal.velocityFactor = 1.0;
    ideal.loss = {10.0, 0.0};
    ideal.lengthMeters = 0.5 * wavelength;
    const auto matched = [&](std::complex<double> load, double d, double l, std::complex<double> y,
                             const char* what) {
        MatchElement stub;
        stub.kind = MatchKind::ShortStub;
        stub.place = MatchPlace::Along;
        stub.distanceMeters = d * wavelength;
        stub.line = ideal;
        stub.line.lengthMeters = l * wavelength;
        FeedChain chain;
        chain.line = ideal;
        chain.match = {stub};
        const auto path = chainPath(chain, frequency, 50.0, load);
        // Before the stub: the slice up to it, or the load itself at d = 0.
        const auto before = d > 0.0 ? path.front().impedances.back() : load;
        const auto admittance = 50.0 / before;
        const auto radio = impedanceAtPlane(chain, frequency, 50.0, load, ReferencePlane::Feedpoint,
            ReferencePlane::Radio);
        const auto gamma = radio ? std::abs((*radio - 50.0) / (*radio + 50.0)) : 1.0;
        const auto swr = (1.0 + gamma) / (1.0 - gamma);
        expect(std::abs(admittance.real() - 1.0) < 1.0e-8 && std::abs(admittance - y) < 1.0e-7,
            (std::string("Single stub: ") + what + ", the stub sits on g = 1").c_str());
        expect(radio && std::abs(*radio - 50.0) < 1.0e-6 && swr < 1.000001,
            (std::string("Single stub: ") + what + ", 50 + j0 Ω, SWR 1").c_str());
    };
    // 100 Ω: y = 0.5, g = 1 at βd = arctan(±√2).
    matched(100.0, 0.15204336199, 0.15204336199, {1.0, 0.70710678119}, "100 Ω, first solution");
    matched(100.0, 0.34795663801, 0.34795663801, {1.0, -0.70710678119}, "100 Ω, second solution");
    // 25 − j25 Ω: y = 1 + j1, on g = 1 already at d = 0; then at βd = arctan 2.
    matched({25.0, -25.0}, 0.0, 0.125, {1.0, 1.0}, "25 − j25 Ω at the feedpoint end of the line");
    matched({25.0, -25.0}, 0.17620819117, 0.375, {1.0, -1.0}, "25 − j25 Ω, second solution");

    // Lossy RG-213 (0.6608 dB/100 ft, Zc 50.0008 − j0.2488 Ω at 14.2 MHz): the lossless
    // positions no longer match exactly. Expected values from an independent RLGC calculation
    // of the preset's figures.
    const std::array lossy{std::pair{0.15204336199, std::complex<double>{49.70500, 0.19836}},
        std::pair{0.34795663801, std::complex<double>{48.59753, -0.96627}}};
    const std::array lossySwr{1.0071563, 1.0351523};
    for (std::size_t solution = 0; solution < lossy.size(); ++solution) {
        const auto [d, expected] = lossy[solution];
        FeedLine coax;
        coax.type = "RG-213";
        coax.lengthInFeet = true;
        coax.lengthMeters = 66.0 * 0.3048;
        MatchElement stub;
        stub.kind = MatchKind::ShortStub;
        stub.place = MatchPlace::Along;
        stub.distanceMeters = d * 0.66 * wavelength;
        stub.line = coax;
        stub.line.lengthMeters = d * 0.66 * wavelength;
        FeedChain chain;
        chain.line = coax;
        chain.match = {stub};
        const auto path = chainPath(chain, frequency, 50.0, 100.0);
        const auto after = path.size() == 3 ? path[1].impedances.back() : std::complex<double>{};
        const auto gamma = std::abs((after - 50.0) / (after + 50.0));
        const auto swr = (1.0 + gamma) / (1.0 - gamma);
        expect(std::abs(after - expected) < 1.0e-4 && std::abs(swr - lossySwr[solution]) < 1.0e-6,
            "Single stub: on lossy RG-213 the lossless solution leaves a small mismatch");
    }
}

// Dragging a part along the main line (PR C): its limits are its neighbours, a tie keeps the
// electrical order by moving only the dragged part in the list, the track follows the real
// lossy line, and projection follows its phase without jumping turns.
void testPartPositionDrag()
{
    using namespace necwb::analysis;
    using necwb::model::FeedChain;
    using necwb::model::FeedLine;
    using necwb::model::MatchElement;
    using necwb::model::MatchKind;
    using necwb::model::MatchPlace;
    constexpr auto frequency = 14.2;
    constexpr auto foot = 0.3048;
    const auto along = [](MatchKind kind, double meters) {
        MatchElement part;
        part.kind = kind;
        part.value = 100.0e-12;
        part.place = MatchPlace::Along;
        part.distanceMeters = meters;
        part.distanceInFeet = true;
        part.line.type = "RG-213";
        part.line.lengthMeters = 0.5;
        return part;
    };
    FeedLine coax;
    coax.type = "RG-213";
    coax.lengthInFeet = true;
    coax.lengthMeters = 66.0 * foot;
    // Listed: C at 25 ft, open stub at 10 ft, series L at the feedpoint, shunt C at 40 ft.
    FeedChain chain;
    chain.line = coax;
    chain.match = {along(MatchKind::ShuntCapacitor, 25.0 * foot), along(MatchKind::OpenStub, 10.0 * foot),
        along(MatchKind::SeriesInductor, 0.0), along(MatchKind::ShuntCapacitor, 40.0 * foot)};
    chain.match[2].place = MatchPlace::Feedpoint;
    chain.match[2].value = 1.0e-6;
    const auto c25 = chain.match[0].id;
    const auto stub = chain.match[1].id;
    const auto c40 = chain.match[3].id;
    const auto limits = necwb::model::positionLimits(chain, c25);
    expect(limits && std::abs(limits->first - 10.0 * foot) < 1e-12
            && std::abs(limits->second - 40.0 * foot) < 1e-12,
        "Position drag: limits are the neighbours along the line");
    const auto stubLimits = necwb::model::positionLimits(chain, stub);
    const auto lastLimits = necwb::model::positionLimits(chain, c40);
    expect(stubLimits && stubLimits->first == 0.0 && std::abs(stubLimits->second - 25.0 * foot) < 1e-12
            && lastLimits && std::abs(lastLimits->second - 66.0 * foot) < 1e-12,
        "Position drag: 0 and the line's end bound the first and last parts");
    expect(!necwb::model::positionLimits(chain, chain.match[2].id),
        "Position drag: a part at an end has no position to drag");
    auto noLine = chain;
    noLine.line.reset();
    expect(!necwb::model::positionLimits(noLine, c25), "Position drag: no line, no position drag");

    // C25 (listed first) dragged down onto the stub at 10 ft: list order alone would put it
    // ahead of the stub, so it moves in the list right after the stub; nothing else moves.
    auto tied = chain;
    necwb::model::setPartDistance(tied, c25, 10.0 * foot);
    const auto ids = [](const FeedChain& c) {
        std::vector<std::uint64_t> order;
        for (const auto index : necwb::model::electricalOrder(c)) order.push_back(c.match[index].id);
        return order;
    };
    expect(ids(tied) == ids(chain) && tied.match[0].id == stub && tied.match[1].id == c25
            && tied.match[2].id == chain.match[2].id && tied.match[3].id == c40,
        "Position drag: a tie with the neighbour keeps the electrical order, only the dragged part moved");
    // The stub dragged up onto C25: already listed after it, so it would cross; it moves before it.
    auto tiedUp = chain;
    necwb::model::setPartDistance(tiedUp, stub, 25.0 * foot);
    expect(ids(tiedUp) == ids(chain) && tiedUp.match[0].id == stub && tiedUp.match[1].id == c25,
        "Position drag: a tie toward the radio keeps the order too");
    // C40 onto C25: listed after it already, so the tie is in order and the list stays.
    auto inOrder = chain;
    necwb::model::setPartDistance(inOrder, c40, 25.0 * foot);
    expect(ids(inOrder) == ids(chain) && inOrder.match[3].id == c40,
        "Position drag: a tie already in order moves nothing in the list");
    auto plain = chain;
    necwb::model::setPartDistance(plain, c25, 30.0 * foot);
    expect(plain.match[0].id == c25 && plain.match[0].distanceInFeet
            && plain.match[0].distanceMeters == 30.0 * foot,
        "Position drag: a distance keeps its unit and its list place");

    // A drag's values are rounded as the deck shows them: 0.01 ft or 0.001 m, 4 significant digits.
    using necwb::model::roundedLength;
    using necwb::model::roundedValue;
    expect(std::abs(roundedLength(6.996871309 * foot, true) / foot - 7.0) < 1.0e-12
            && std::abs(roundedLength(34.98413544 * foot, true) / foot - 34.98) < 1.0e-12
            && roundedLength(2.13456, false) == 2.135 && roundedLength(0.0, true) == 0.0,
        "Drag rounding: distances to 0.01 ft or 0.001 m");
    expect(roundedValue(51.23456e-12) == 51.23e-12 && roundedValue(1.234567e-6) == 1.235e-6
            && roundedValue(4.0) == 4.0 && roundedValue(123456.0) == 123500.0,
        "Drag rounding: values to 4 significant digits");
    auto roundedStub = along(MatchKind::OpenStub, 0.0);
    roundedStub.line.lengthInFeet = true;
    roundedStub.line.lengthMeters = 2.345678 * foot;
    auto roundedC = along(MatchKind::ShuntCapacitor, 0.0);
    roundedC.value = 120.4567e-12;
    expect(std::abs(necwb::model::roundedForDrag(roundedStub).line.lengthMeters / foot - 2.35) < 1.0e-12
            && necwb::model::roundedForDrag(roundedC).value == 120.5e-12
            && necwb::model::roundedForDrag(roundedC).id == roundedC.id,
        "Drag rounding: a stub's length, a part's value, the same part");

    // The track is the impedance before the part as the chain works it out at that distance.
    const std::complex<double> feedpoint{72.0, 31.0};
    const auto track = positionTrack(chain, c25, frequency, 50.0, feedpoint);
    auto trackMatches = track.has_value() && track->distances.size() > 64;
    for (const auto meters : {10.0 * foot, 17.5 * foot, 40.0 * foot}) {
        auto moved = chain;
        necwb::model::setPartDistance(moved, c25, meters);
        const auto path = chainPath(moved, frequency, 50.0, feedpoint);
        const auto index = *necwb::model::partIndex(moved, c25);
        const auto segment = std::ranges::find_if(path, [&](const auto& s) {
            return s.step.kind == ChainStep::Kind::Part && s.step.index == index;
        });
        const auto reflection = track ? trackReflection(*track, meters) : std::nullopt;
        const auto expected = segment != path.end()
            ? reflectionCoefficient(segment->impedances.front(), 50.0) : std::nullopt;
        trackMatches = trackMatches && reflection && expected
            && std::abs(*reflection - *expected) < 1.0e-9;
    }
    expect(trackMatches, "Position drag: the track is the real chain's impedance before the part");

    // A 10-wavelength lossy line: a pointer walked along the track in small steps is followed
    // without a jump to another turn of the spiral, and walked back.
    FeedChain longLine;
    longLine.line = coax;
    const auto halfWave = 0.5 * 0.66 * 299'792'458.0 / (frequency * 1.0e6);
    longLine.line->lengthMeters = 20.0 * halfWave;
    longLine.match = {along(MatchKind::ShuntCapacitor, 0.0)};
    const auto id = longLine.match[0].id;
    const auto spiral = positionTrack(longLine, id, frequency, 50.0, {150.0, -40.0});
    auto continuous = spiral.has_value();
    auto x = 0.0;
    auto step = 0.0;
    if (spiral) {
        step = spiral->distances[1] - spiral->distances[0];
        for (auto meters = 0.0; continuous && meters <= spiral->toMeters; meters += step / 3.0) {
            const auto next = projectPosition(*spiral, x, *trackReflection(*spiral, meters));
            continuous = std::abs(next - x) <= step && std::abs(next - meters) < step;
            x = next;
        }
        for (auto meters = spiral->toMeters; continuous && meters >= 0.0; meters -= step / 3.0) {
            const auto next = projectPosition(*spiral, x, *trackReflection(*spiral, meters));
            continuous = std::abs(next - x) <= step && std::abs(next - meters) < step;
            x = next;
        }
    }
    expect(continuous, "Position drag: projection on a 10-wavelength lossy line never jumps a turn");
    // A pointer at the point half a wavelength on (nearly the same Γ) does not take the part there.
    if (spiral) {
        const auto start = 8.0 * halfWave;
        const auto far = projectPosition(*spiral, start, *trackReflection(*spiral, start + halfWave));
        expect(std::abs(far - start) < 0.5 * halfWave + step,
            "Position drag: the search stays within a quarter wavelength each way");
        expect(projectPosition(*spiral, 0.0, {0.9, 0.9}) >= 0.0
                && projectPosition(*spiral, spiral->toMeters, {0.9, 0.9}) <= spiral->toMeters,
            "Position drag: projection stays within the limits");
    }

    // A line matched to the chart: Γ hardly moves along it, so dragging is off there.
    FeedLine matchedLine;
    matchedLine.type = necwb::model::CustomLineType;
    matchedLine.characteristicImpedanceOhms = 50.0;
    matchedLine.velocityFactor = 0.66;
    matchedLine.loss = {10.0, 0.0};
    matchedLine.lengthMeters = 20.0;
    FeedChain matchedChain;
    matchedChain.line = matchedLine;
    matchedChain.match = {along(MatchKind::ShuntCapacitor, 5.0)};
    const auto flat = positionTrack(matchedChain, matchedChain.match[0].id, frequency, 50.0, 50.2);
    const auto round = positionTrack(matchedChain, matchedChain.match[0].id, frequency, 50.0, 100.0);
    expect(flat && positionSpan(*flat, 5.0) < 0.01 && round
            && std::abs(positionSpan(*round, 5.0) - 2.0 / 3.0) < 0.01,
        "Position drag: the span over half a wavelength tells a matched line from a mismatched one");
}

// A matched pad terminated off its own impedance dissipates more than its nominal loss, and not
// a little: a 6 dB pad matched to 50 Ω, into 500 Ω (or 5 Ω), takes 10.6198314 dB (worked out by
// hand from the pad's chain matrix). The balun's pad is matched by its place, not its load.
void testBalunMismatch()
{
    using namespace necwb::analysis;
    using necwb::model::FeedChain;
    using necwb::model::FeedLine;
    using necwb::model::MatchPlace;
    const auto loss = [](const FeedChain& chain, double reference, std::complex<double> antenna) {
        return feedChainLossDb(chain, 14.2, reference, antenna).value_or(-1.0);
    };
    const FeedChain one{std::nullopt, std::nullopt, {necwb::model::makeBalun(1.0, 6.0)}};
    expect(std::abs(loss(one, 50.0, 50.0) - 6.0) < 1.0e-9
            && std::abs(loss(one, 50.0, 500.0) - 10.6198314410) < 1.0e-8
            && std::abs(loss(one, 50.0, 5.0) - 10.6198314410) < 1.0e-8,
        "Balun mismatch: a 6 dB pad into a 10:1 mismatch takes 10.62 dB");
    const FeedChain four{std::nullopt, std::nullopt, {necwb::model::makeBalun(4.0, 6.0)}};
    expect(std::abs(loss(four, 50.0, 2000.0) - 10.6198314410) < 1.0e-8,
        "Balun mismatch: the pad sees the antenna through the balun's ratio");
    // Along a lossless 50 Ω line, the pad is matched to the line, not the chart's 75 Ω.
    FeedLine ideal;
    ideal.type = necwb::model::CustomLineType;
    ideal.characteristicImpedanceOhms = 50.0;
    ideal.velocityFactor = 1.0;
    ideal.loss = {10.0, 0.0};
    ideal.lengthMeters = 10.0;
    auto along = necwb::model::makeBalun(1.0, 6.0, MatchPlace::Along);
    const FeedChain onLine{ideal, std::nullopt, {along}};
    expect(std::abs(loss(onLine, 75.0, 500.0) - 10.6198314410) < 1.0e-8
            && balunPadImpedance(onLine, along, 75.0) == 50.0,
        "Balun mismatch: along the line the pad is matched to the line's Z0");
    auto atRadio = along;
    atRadio.place = MatchPlace::Radio;
    expect(balunPadImpedance(FeedChain{ideal, std::nullopt, {atRadio}}, atRadio, 75.0) == 75.0
            && balunPadImpedance(FeedChain{std::nullopt, std::nullopt, {along}}, along, 75.0) == 75.0,
        "Balun mismatch: at the radio end, or with no line, the pad is matched to the reference");
}

// Splitting the main line changes nothing: k slices, with parts that do nothing between them,
// give the whole line's two-port, lossless and lossy; and a distributed chain goes forward and
// back to where it started.
void testFeedChainSlices()
{
    using namespace necwb::analysis;
    using necwb::model::FeedChain;
    using necwb::model::FeedLine;
    using necwb::model::MatchElement;
    using necwb::model::MatchKind;
    using necwb::model::MatchPlace;
    FeedLine ideal;
    ideal.type = necwb::model::CustomLineType;
    ideal.characteristicImpedanceOhms = 50.0;
    ideal.velocityFactor = 1.0;
    ideal.loss = {10.0, 0.0};
    FeedLine coax;
    coax.type = "RG-213";
    auto exact = true;
    for (auto line : {ideal, coax}) {
        line.lengthMeters = 30.0;
        const auto whole = lineTwoPort(*lineSpec(line), 30.0, 21.0);
        for (const auto k : {1, 2, 7}) {
            FeedChain chain;
            chain.line = line;
            for (auto cut = 1; cut < k; ++cut) {
                MatchElement nothing;
                nothing.kind = MatchKind::OpenStub;
                nothing.place = MatchPlace::Along;
                nothing.distanceMeters = 30.0 * cut / k;
                nothing.line = ideal;
                chain.match.push_back(nothing);
            }
            const auto split = feedChainTwoPort(chain, 21.0, 50.0);
            const auto near = [](std::complex<double> a, std::complex<double> b) {
                return std::abs(a - b) <= 1.0e-12 * std::max(1.0, std::abs(b));
            };
            exact = exact && split && electricalSequence(chain).size() == static_cast<std::size_t>(2 * k - 1)
                && near(split->a, whole.a) && near(split->b, whole.b) && near(split->c, whole.c)
                && near(split->d, whole.d);
        }
    }
    expect(exact, "Feed slices: k slices of a line are the line, lossless and lossy");

    // The worked example's shape, forward to the radio and back, and measured data moved back.
    FeedChain chain;
    coax.lengthMeters = 66.0 * 0.3048;
    chain.line = coax;
    MatchElement seriesL{MatchKind::SeriesInductor, MatchPlace::Feedpoint, 1.2e-6, 200.0, {}};
    MatchElement openStub{MatchKind::OpenStub, MatchPlace::Along, 0.0, std::nullopt, coax};
    openStub.line.lengthMeters = 2.4 * 0.3048;
    openStub.distanceMeters = 10.0 * 0.3048;
    MatchElement shuntC{MatchKind::ShuntCapacitor, MatchPlace::Along, 120e-12, std::nullopt, {}};
    shuntC.distanceMeters = 25.0 * 0.3048;
    MatchElement transformer{MatchKind::Transformer, MatchPlace::Radio, 2.0, std::nullopt, {}};
    chain.match = {seriesL, necwb::model::makeBalun(4.0, 0.2), openStub, shuntC, transformer};
    const std::complex<double> feedpoint{180.0, -90.0};
    const auto radio = impedanceAtPlane(chain, 14.2, 50.0, feedpoint, ReferencePlane::Feedpoint,
        ReferencePlane::Radio);
    const auto back = radio ? impedanceAtPlane(chain, 14.2, 50.0, *radio, ReferencePlane::Radio,
                                  ReferencePlane::Feedpoint)
                            : std::nullopt;
    const auto path = chainPath(chain, 14.2, 50.0, feedpoint);
    const FeedPlanes planes{chain, ReferencePlane::Feedpoint, ReferencePlane::Radio};
    const auto measured = radio ? planes.measured(14.2, 50.0, *radio) : std::nullopt;
    expect(radio && back && std::abs(*back - feedpoint) < 1.0e-7 && path.size() == 8
            && std::abs(path.back().impedances.back() - *radio) < 1.0e-9 && measured
            && std::abs(*measured - feedpoint) < 1.0e-7,
        "Feed slices: a distributed chain goes to the radio and back, and de-embeds a measurement");
    const auto lossDb = feedChainLossDb(chain, 14.2, 50.0, feedpoint);
    expect(lossDb && *lossDb > 0.2, "Feed slices: the distributed chain loses at least its balun's loss");
}

void testTouchstoneParsing()
{
    using namespace necwb::analysis;
    const auto close = [](double first, double second, double tolerance = 1.0e-9) {
        return std::abs(first - second) <= tolerance;
    };
    const auto closeComplex = [&close](std::complex<double> first, std::complex<double> second) {
        return close(first.real(), second.real()) && close(first.imag(), second.imag());
    };

    // Real and imaginary, in MHz, with comments on their own lines and after data.
    const auto ri = parseTouchstoneS1p("! NanoVNA export\n# MHz S RI R 50\n"
                                       "14.0 0.2 -0.1 ! first\n\n14.35  -0.05 0.3\r\n");
    expect(ri.file && ri.error.empty() && ri.file->points.size() == 2
            && close(ri.file->points[0].frequencyMHz, 14.0)
            && closeComplex(ri.file->points[0].reflection, {0.2, -0.1})
            && closeComplex(ri.file->points[1].reflection, {-0.05, 0.3}),
        "Touchstone: RI in MHz with comments and CRLF");
    // Magnitude and angle in degrees, in Hz; the options in any order and any case.
    const auto ma = parseTouchstoneS1p("# r 50 ma s hz\n14000000 0.5 90\n");
    expect(ma.file && close(ma.file->points[0].frequencyMHz, 14.0)
            && closeComplex(ma.file->points[0].reflection, {0.0, 0.5}),
        "Touchstone: MA in Hz, options in any order");
    // Decibels and angle, in kHz: −6.0206 dB is |Γ| 0.5.
    const auto db = parseTouchstoneS1p("#kHz S DB R 50\n7100 -6.020599913279624 180\n");
    expect(db.file && close(db.file->points[0].frequencyMHz, 7.1)
            && closeComplex(db.file->points[0].reflection, {-0.5, 0.0}),
        "Touchstone: DB in kHz");
    // No units, format or reference given: GHz, MA and 50 Ω.
    const auto defaults = parseTouchstoneS1p("#\n0.144 0 0\n");
    expect(defaults.file && close(defaults.file->points[0].frequencyMHz, 144.0)
            && defaults.file->referenceImpedanceOhms == 50.0,
        "Touchstone: GHz, MA and 50 Ω by default");
    // Only the first option line counts.
    const auto twice = parseTouchstoneS1p("# MHz S RI R 50\n# GHz S MA R 75\n1 0 0\n2 0.1 0\n");
    expect(twice.file && twice.file->referenceImpedanceOhms == 50.0
            && close(twice.file->points[1].frequencyMHz, 2.0),
        "Touchstone: later option lines are ignored");

    // A 75 Ω file: Γ 0 there is 75 Ω, which sits at Γ 0.2 on a 50 Ω chart.
    const auto seventyFive = parseTouchstoneS1p("# MHz S RI R 75\n14 0 0\n");
    const auto impedances = seventyFive.file ? measuredImpedances(*seventyFive.file)
                                             : std::vector<MeasuredImpedance>{};
    const auto onFifty = impedances.empty() ? std::nullopt
                                            : reflectionCoefficient(impedances[0].impedance, 50.0);
    expect(seventyFive.file && seventyFive.file->referenceImpedanceOhms == 75.0
            && impedances.size() == 1 && closeComplex(impedances[0].impedance, {75.0, 0.0})
            && onFifty && closeComplex(*onFifty, {0.2, 0.0}),
        "Touchstone: a 75 Ω file is renormalized to the chart's Z0 through its impedance");
    // An ideal open has no impedance and is left out; a short and |Γ| > 1 are kept.
    const auto ends = parseTouchstoneS1p("# MHz S RI R 50\n1 1 0\n2 -1 0\n3 2 0\n");
    const auto endImpedances = ends.file ? measuredImpedances(*ends.file)
                                         : std::vector<MeasuredImpedance>{};
    expect(endImpedances.size() == 2 && closeComplex(endImpedances[0].impedance, {})
            && endImpedances[1].impedance.real() < 0.0,
        "Touchstone: an ideal open is left out, a short and a negative resistance kept");

    // Refused with the reason.
    const auto refused = [](std::string_view text, std::string_view part) {
        const auto parse = parseTouchstoneS1p(text);
        return !parse.file && parse.error.find(part) != std::string::npos;
    };
    expect(refused("# MHz Z RI R 50\n14 50 0\n", "Z-parameters"),
        "Touchstone: Z-parameter files are refused");
    expect(refused("# MHz Y RI R 50\n14 0.02 0\n", "Y-parameters"),
        "Touchstone: Y-parameter files are refused");
    expect(refused("[Version] 2.0\n# MHz S RI R 50\n", "Touchstone 2"),
        "Touchstone: Touchstone 2 files are refused");
    expect(refused("# MHz S RI R 50\n14 0.1 0.2 0.3 0.4\n", "Line 2: expected a frequency"),
        "Touchstone: a two-port line is refused with its line number");
    expect(refused("# MHz S RI R 50\n14 0.1\n", "Line 2"),
        "Touchstone: a short line is refused");
    expect(refused("# MHz S RI R 50\n14 0.1 abc\n", "\"abc\" is not a number"),
        "Touchstone: a value that is not a number is refused");
    expect(refused("# MHz S RI R 50\n14 0 0\n13 0 0\n", "Line 3: frequencies must increase"),
        "Touchstone: falling frequencies are refused");
    expect(refused("# MHz S RI R 0\n14 0 0\n", "positive reference"),
        "Touchstone: a reference that is not positive is refused");
    expect(refused("# MHz S RI R\n14 0 0\n", "positive reference"),
        "Touchstone: R without a value is refused");
    expect(refused("# MHz S XY R 50\n", "unknown option"),
        "Touchstone: an unknown option is refused");

    // Converted values must stay finite: a unit or dB conversion can overflow a value that
    // was finite as written.
    expect(refused("# MHz S MA R 50\n14 -0.5 0\n", "Line 2: the magnitude is negative"),
        "Touchstone: a negative MA magnitude is refused with its line number");
    expect(refused("# GHz S RI R 50\n1e306 0 0\n", "Line 2: the frequency is out of range"),
        "Touchstone: a frequency that overflows in MHz is refused");
    expect(refused("# MHz S DB R 50\n14 7000 0\n", "Line 2: the magnitude is out of range"),
        "Touchstone: a dB magnitude that overflows is refused");
    expect(refused("# MHz S MA R 50\n14 0.5 1.5e308\n", "Line 2: the angle is out of range"),
        "Touchstone: an angle that overflows in radians is refused");
    expect(refused("# MHz S RI R 50\n14 nan 0\n", "Line 2: \"nan\" is not a number")
            && refused("# MHz S RI R 50\n14 0 inf\n", "Line 2: \"inf\" is not a number")
            && refused("# MHz S RI R 50\n14 0 1e999\n", "Line 2: \"1e999\" is not a number"),
        "Touchstone: NaN, infinity and an out-of-range number are refused");
    const auto huge = parseTouchstoneS1p("# MHz S MA R 50\n14 1e300 45\n");
    expect(huge.file && std::isfinite(huge.file->points[0].reflection.real())
            && std::isfinite(huge.file->points[0].reflection.imag()),
        "Touchstone: a large but finite reflection is kept finite");

    // LF, CR LF and CR alone all end a line, and line numbers count each of them.
    for (const auto& [newline, name] : {std::pair{"\n", "LF"}, std::pair{"\r\n", "CRLF"},
             std::pair{"\r", "CR"}}) {
        const auto join = [newline](std::initializer_list<std::string_view> lines) {
            std::string text;
            for (const auto line : lines) text.append(line).append(newline);
            return text;
        };
        const auto parse = parseTouchstoneS1p(join({"! export", "# MHz S RI R 75", "", "14 0.1 0.2",
            "14.1 0.3 -0.4 ! last"}));
        expect(parse.file && parse.file->referenceImpedanceOhms == 75.0
                && parse.file->points.size() == 2
                && close(parse.file->points[1].frequencyMHz, 14.1)
                && closeComplex(parse.file->points[1].reflection, {0.3, -0.4}),
            (std::string("Touchstone: ") + name + " line endings are read").c_str());
        expect(refused(join({"# MHz S RI R 50", "", "14 0 0", "13 0 0"}),
                   "Line 4: frequencies must increase"),
            (std::string("Touchstone: ") + name + " line endings keep the line numbers").c_str());
    }
    const auto unterminated = parseTouchstoneS1p("# MHz S RI R 50\r14 0.1 0\r\n15 0.2 0");
    expect(unterminated.file && unterminated.file->points.size() == 2,
        "Touchstone: mixed line endings and no final newline are read");
    expect(refused("14 0 0\n# MHz S RI R 50\n", "must come before"),
        "Touchstone: an option line after the data is refused");
    expect(refused("! only comments\n# MHz S RI R 50\n", "no data points"),
        "Touchstone: a file without data is refused");
}

void testOverlayFeedpointMatching()
{
    using necwb::analysis::FeedpointResult;
    const std::vector<FeedpointResult> current{{14.0, 1, 6}, {14.1, 1, 6}, {14.0, 2, 3}};
    const std::vector<FeedpointResult> reference{{14.0, 1, 6}, {14.05, 1, 6}, {14.1, 1, 7},
        {14.0, 2, 3}, {14.1, 2, 3}};
    const auto matched = necwb::analysis::matchingReferenceFeedpoints(current, reference);
    expect(matched.size() == 2 && matched[0].wireTag == 1 && matched[0].frequencyMHz == 14.0
            && matched[1].wireTag == 2 && matched[1].segment == 3,
        "overlay feedpoints match by source and frequency");
    expect(necwb::analysis::matchingReferenceFeedpoints({}, reference).empty(),
        "no current feedpoints, no overlay");
}

void testModelBounds()
{
    using necwb::model::AntennaModel;
    using necwb::model::Point3D;
    using necwb::model::modelBounds;

    expect(!modelBounds(AntennaModel{}), "an empty model has no bounds");

    // A curved wire's path counts, not only its ends.
    AntennaModel wires;
    necwb::model::Wire arc{1, {0.0, 0.0, 0.0}, {2.0, 0.0, 0.0}, 5, 0.001, 1};
    arc.path = {{0.0, 0.0, 0.0}, {1.0, 0.0, 3.0}, {2.0, 0.0, 0.0}};
    wires.addWire(arc);
    wires.addWire({2, {-1.0, -4.0, 1.0}, {0.5, 2.0, 1.0}, 5, 0.001, 2});
    const auto wireBounds = modelBounds(wires);
    expect(wireBounds && wireBounds->minimum == Point3D{-1.0, -4.0, 0.0}
            && wireBounds->maximum == Point3D{2.0, 2.0, 3.0},
        "wire bounds cover every path point");

    AntennaModel patches;
    patches.addSurfacePatch({necwb::model::SurfacePatchKind::Arbitrary,
        {{-2.0, 1.0, 5.0}, {3.0, 1.0, 5.0}, {3.0, 6.0, 7.0}}, 1});
    const auto patchBounds = modelBounds(patches);
    expect(patchBounds && patchBounds->minimum == Point3D{-2.0, 1.0, 5.0}
            && patchBounds->maximum == Point3D{3.0, 6.0, 7.0},
        "patch bounds cover every corner");

    auto mixed = wires;
    mixed.addSurfacePatch({necwb::model::SurfacePatchKind::Arbitrary,
        {{-2.0, 1.0, 5.0}, {3.0, 1.0, 5.0}, {3.0, 6.0, 7.0}}, 3});
    const auto mixedBounds = modelBounds(mixed);
    expect(mixedBounds && mixedBounds->minimum == Point3D{-2.0, -4.0, 0.0}
            && mixedBounds->maximum == Point3D{3.0, 6.0, 7.0},
        "mixed bounds cover wires and patches");
}

void testModelSummaries()
{
    necwb::model::AntennaModel model;
    model.addWire({1, {-5.0, 0.0, 10.0}, {0.0, 0.0, 10.0}, 11, 0.001, 3});
    model.addWire({2, {0.0, 0.0, 10.0}, {5.0, 0.0, 10.0}, 9, 0.001, 4});
    necwb::model::ModelSetup setup;
    setup.frequency = necwb::model::FrequencyDefinition{0, 3, 14.0, 0.1, 6};
    setup.ground = necwb::model::GroundDefinition{
        necwb::model::GroundType::SommerfeldNorton};
    setup.executionRequest = necwb::model::ExecutionRequest{0, 11};
    setup.excitations = {{0, 2, 5, 1.0, 0.0, 7}};
    setup.loads = {{0, 1, 1, 11, 50.0, 0.0, 0.0, 8}};
    setup.transmissionLines = {{1, 11, 2, 1, 50.0, 2.0, 0.0, 0.0, 0.0, 0.0, 9}};
    setup.radiationPatterns = {{19, 37, 0.0, 0.0, 5.0, 10.0, 10}};
    const auto document = necwb::nec::NecParser{}.parse(
        "CM summary model\nSY half=5\nGW 1 11 -5 0 10 0 0 10 .001\n"
        "GW 2 9 0 0 10 5 0 10 .001\nGE 0\nFR 0 3 0 0 14 .1\n"
        "EX 0 2 5 0 1 0\nLD 0 1 1 11 50 0 0\nTL 1 11 2 1 50 2\n"
        "RP 0 19 37 1000 0 0 5 10\nXQ\nEN\n\n");
    const auto modelSummary = necwb::model::summarizeModel(model, setup, document);
    expect(modelSummary.wireCount == 2 && modelSummary.segmentCount == 20
            && modelSummary.sources.size() == 1 && modelSummary.sources[0].wireTag == 2
            && modelSummary.sources[0].segment == 5 && modelSummary.loadCount == 1
            && modelSummary.transmissionLineCount == 1,
        "model summary counts geometry and retains source location");
    expect(modelSummary.frequency && modelSummary.frequency->startMHz == 14.0
            && modelSummary.frequency->endMHz == 14.2
            && modelSummary.frequency->pointCount == 3,
        "model summary retains the authored frequency sweep");
    expect(modelSummary.groundType == necwb::model::GroundType::SommerfeldNorton
            && modelSummary.symbolCount == 1
            && modelSummary.radiationRequests.size() == 1
            && modelSummary.radiationRequests[0].thetaCount == 19
            && modelSummary.radiationRequests[0].phiCount == 37
            && modelSummary.executionRequestCount == 1
            && modelSummary.cardCount == 12,
        "model summary counts variables, requests, and nonblank deck cards");
    const auto severalVariables = necwb::model::summarizeModel({}, {},
        necwb::nec::NecParser{}.parse("SY a=1, b=2\nSY c=a*b\nEN\n"));
    expect(severalVariables.symbolCount == 3 && severalVariables.cardCount == 3,
        "model summary counts each variable on a multi-variable SY card");

    const auto emptySummary = necwb::analysis::summarizeResults({}, 14.0);
    expect(!emptySummary.selectedFeedpoint && !emptySummary.minimumSwr
            && !emptySummary.peakGain,
        "result summary represents an empty analysis without placeholder values");

    necwb::analysis::AnalysisResult singleFrequency;
    singleFrequency.feedpoints = {{7.1, 1, 11, {}, {}, {50.0, 0.0}, 0.5}};
    singleFrequency.radiation = {
        {7.1, 0.0, 0.0, 0.0, 0.0, -5.0, 0.0, 0.0,
            necwb::analysis::PolarizationSense::Unknown, 0},
        {7.1, 90.0, 0.0, 0.0, 0.0, 6.2, 0.0, 0.0,
            necwb::analysis::PolarizationSense::Unknown, 0},
    };
    const auto singleSummary = necwb::analysis::summarizeResults(singleFrequency, 7.1);
    expect(singleSummary.selectedFeedpoint && singleSummary.minimumSwr
            && singleSummary.selectedFeedpoint->frequencyMHz == 7.1
            && singleSummary.selectedFeedpoint->swr == 1.0
            && singleSummary.minimumSwr->frequencyMHz == 7.1,
        "result summary reports one-frequency impedance and minimum SWR consistently");
    expect(singleSummary.peakGain && singleSummary.peakGain->frequencyMHz == 7.1
            && singleSummary.peakGain->gainDb == 6.2
            && singleSummary.peakGain->datasetKind
                == necwb::analysis::RadiationDatasetKind::ElevationCut,
        "result summary identifies peak gain and its elevation cut");
    expect(singleSummary.selectedGain && singleSummary.selectedGain->frequencyMHz == 7.1
            && singleSummary.selectedGain->gainDb == 6.2,
        "selected-frequency gain matches the radiation peak at that frequency");

    necwb::analysis::AnalysisResult sweep;
    sweep.feedpoints = {
        {14.0, 1, 6, {}, {}, {50.0, 0.0}},
        {14.2, 1, 6, {}, {}, {75.0, 0.0}},
        {14.0, 2, 6, {}, {}, {150.0, 0.0}},
        {14.2, 2, 6, {}, {}, {100.0, 0.0}},
    };
    sweep.radiation = {
        {14.0, 90.0, 0.0, 0.0, 0.0, 3.0, 0.0, 0.0,
            necwb::analysis::PolarizationSense::Unknown, 2},
        {14.2, 90.0, 0.0, 0.0, 0.0, 4.0, 0.0, 0.0,
            necwb::analysis::PolarizationSense::Unknown, 3},
        {21.0, 45.0, 0.0, 0.0, 0.0, 5.0, 0.0, 0.0,
            necwb::analysis::PolarizationSense::Unknown, 4},
        {21.0, 45.0, 90.0, 0.0, 0.0, 6.0, 0.0, 0.0,
            necwb::analysis::PolarizationSense::Unknown, 4},
        {21.0, 90.0, 0.0, 0.0, 0.0, 7.0, 0.0, 0.0,
            necwb::analysis::PolarizationSense::Unknown, 4},
        {21.0, 90.0, 90.0, 0.0, 0.0, 8.0, 0.0, 0.0,
            necwb::analysis::PolarizationSense::Unknown, 4},
    };
    const auto sweepSummary = necwb::analysis::summarizeResults(
        sweep, 14.19, necwb::analysis::FeedpointIdentity{2, 6});
    expect(sweepSummary.selectedFeedpoint && sweepSummary.minimumSwr
            && sweepSummary.selectedFeedpoint->frequencyMHz == 14.2
            && sweepSummary.selectedFeedpoint->source
                == necwb::analysis::FeedpointIdentity{2, 6}
            && sweepSummary.minimumSwr->frequencyMHz == 14.2
            && sweepSummary.minimumSwr->source
                == necwb::analysis::FeedpointIdentity{2, 6},
        "result summary keeps selected and minimum SWR values on one source");
    expect(sweepSummary.peakGain && sweepSummary.peakGain->frequencyMHz == 21.0
            && sweepSummary.peakGain->gainDb == 8.0
            && sweepSummary.peakGain->patternIndex == 4
            && sweepSummary.peakGain->datasetKind
                == necwb::analysis::RadiationDatasetKind::FullPattern,
        "result summary labels a peak from another frequency and full pattern dataset");
    expect(!sweepSummary.selectedGain, "selected gain hides a point sample");

    necwb::analysis::AnalysisResult mixedPattern;
    mixedPattern.radiation = {
        {14.0, 0.0, 0.0, 0.0, 0.0, -5.0, 0.0, 0.0, {}, 0},
        {14.0, 90.0, 0.0, 0.0, 0.0, 3.1, 0.0, 0.0, {}, 0},
        {14.35, 55.0, 0.0, 0.0, 0.0, 6.07, 0.0, 0.0, {}, 1},
    };
    const auto fullPatternSummary = necwb::analysis::summarizeResults(mixedPattern, 14.0),
        pointSummary = necwb::analysis::summarizeResults(mixedPattern, 14.35);
    expect(fullPatternSummary.selectedGain && fullPatternSummary.selectedGain->gainDb == 3.1,
        "multi-angle selected gain");
    expect(!pointSummary.selectedGain, "point sample is not a pattern peak");
}

void testOptimizationBaselineFingerprint()
{
    const std::string first =
        "CM first formatting\n"
        "GW 1 11 0 0 0 1.0 0 0 .001\n"
        "GE 0\n"
        "EX 0 1 6 0 1 0\n"
        "FR 0 3 0 0 7.0 .1\n"
        "RP 0 1 1 1000 90 0 0 0\n"
        "EN\n";
    const std::string reformatted =
        "CM different comment\n"
        "GW,1,11,0,0,0,1e0,0,0,1e-3\n"
        "GE 0\n"
        "EX 0 1 6 0 1 0\n"
        "FR 0 1 0 0 14.2 0\n"
        "XQ 0\n"
        "EN\n";
    const std::string changed =
        "GW 1 11 0 0 0 1.1 0 0 .001\n"
        "GE 0\n"
        "EX 0 1 6 0 1 0\n"
        "EN\n";
    const auto fingerprint = necwb::analysis::optimizationModelFingerprint(first);
    expect(!fingerprint.empty() && fingerprint.size() == 32,
        "optimization model fingerprints are stable identifiers");
    expect(fingerprint == necwb::analysis::optimizationModelFingerprint(reformatted),
        "optimization fingerprints ignore comments, formatting, and execution requests");
    expect(fingerprint != necwb::analysis::optimizationModelFingerprint(changed),
        "optimization fingerprints change with solver-effective model values");

    const auto firstResolution = necwb::nec::NecSymbolResolver{}.resolve(
        "SY length=1\nGW 1 11 0 0 0 length 0 0 .001\nGE 0\nEN\n");
    const auto secondResolution = necwb::nec::NecSymbolResolver{}.resolve(
        "SY length=1.1\nGW 1 11 0 0 0 length 0 0 .001\nGE 0\nEN\n");
    expect(firstResolution.ok() && secondResolution.ok()
            && necwb::analysis::optimizationModelFingerprint(firstResolution.generatedDeck)
                != necwb::analysis::optimizationModelFingerprint(secondResolution.generatedDeck),
        "optimization fingerprints include resolved SY values");

    // Solver decks omit the Workbench reference-impedance card, so an analysis of the same
    // model must still match the study.
    const std::string withReference =
        "ZO 75\nGW 1 11 0 0 0 1 0 0 .001\nGE 0\nEX 0 1 6 0 1 0\nFR 0 1 0 0 14.2 0\nEN\n";
    expect(necwb::analysis::optimizationModelFingerprint(withReference)
            == necwb::analysis::optimizationModelFingerprint(
                necwb::analysis::prepareImpedanceInput(withReference)),
        "optimization fingerprints ignore the reference-impedance card removed from solver decks");
}

void testOptimizationBaselineCompatibility()
{
    necwb::analysis::AnalysisResult result;
    result.referenceImpedanceOhms = 50.0;
    result.feedpoints = {
        {.frequencyMHz = 14.0},
        {.frequencyMHz = 14.2},
    };
    result.radiation = {
        {.frequencyMHz = 14.0, .thetaDegrees = 90.0, .phiDegrees = 0.0,
            .patternIndex = 1},
        {.frequencyMHz = 14.0, .thetaDegrees = 90.0, .phiDegrees = 5.0,
            .patternIndex = 1},
    };
    const auto coverage = necwb::analysis::optimizationResultCoverage(result);
    expect(coverage.impedanceFrequenciesMHz.size() == 2
            && coverage.radiation.size() == 1
            && coverage.radiation.front().sampleCount == 2,
        "optimization result coverage indexes impedance and radiation grids");

    const necwb::analysis::OptimizationBaselineDescriptor baseline{
        "model-a", "nec2c", coverage};
    const necwb::analysis::OptimizationBaselineRequirements requirements{
        "model-a", "nec2c", 50.0, {14.0, 14.2}, {14.0}, coverage.radiation};
    expect(necwb::analysis::evaluateOptimizationBaseline(baseline, requirements).compatible(),
        "matching optimization baseline metadata is compatible");
    expect(necwb::analysis::evaluateOptimizationBaseline(std::nullopt, requirements).status
            == necwb::analysis::OptimizationBaselineStatus::Missing,
        "missing optimization baseline is reported");

    auto changedModel = requirements;
    changedModel.modelFingerprint = "model-b";
    expect(necwb::analysis::evaluateOptimizationBaseline(baseline, changedModel).status
            == necwb::analysis::OptimizationBaselineStatus::ModelChanged,
        "changed model invalidates an optimization baseline");
    auto changedBackend = requirements;
    changedBackend.backend = "opennec";
    expect(necwb::analysis::evaluateOptimizationBaseline(baseline, changedBackend).status
            == necwb::analysis::OptimizationBaselineStatus::BackendChanged,
        "changed solver backend invalidates an optimization baseline");
    auto changedImpedance = requirements;
    changedImpedance.referenceImpedanceOhms = 75.0;
    expect(necwb::analysis::evaluateOptimizationBaseline(baseline, changedImpedance).status
            == necwb::analysis::OptimizationBaselineStatus::ReferenceImpedanceChanged,
        "changed reference impedance invalidates SWR baseline coverage");
    auto missingFrequency = requirements;
    missingFrequency.impedanceFrequenciesMHz.push_back(14.3);
    const auto frequencyCompatibility = necwb::analysis::evaluateOptimizationBaseline(
        baseline, missingFrequency);
    expect(frequencyCompatibility.status
            == necwb::analysis::OptimizationBaselineStatus::MissingImpedanceCoverage
            && frequencyCompatibility.missingImpedanceFrequenciesMHz.size() == 1,
        "missing impedance frequency is reported explicitly");
    auto missingRadiationFrequency = requirements;
    missingRadiationFrequency.radiationFrequenciesMHz.push_back(14.2);
    const auto radiationFrequencyCompatibility =
        necwb::analysis::evaluateOptimizationBaseline(
            baseline, missingRadiationFrequency);
    expect(radiationFrequencyCompatibility.status
            == necwb::analysis::OptimizationBaselineStatus::MissingRadiationCoverage
            && radiationFrequencyCompatibility.missingRadiationFrequenciesMHz.size() == 1,
        "missing radiation frequency is reported explicitly");
    auto missingPattern = requirements;
    missingPattern.radiation.front().directionFingerprint = "different-grid";
    const auto patternCompatibility = necwb::analysis::evaluateOptimizationBaseline(
        baseline, missingPattern);
    expect(patternCompatibility.status
            == necwb::analysis::OptimizationBaselineStatus::MissingRadiationCoverage
            && patternCompatibility.missingRadiation.size() == 1
            && patternCompatibility.missingRadiationFrequenciesMHz.empty(),
        "mismatched radiation grid invalidates pattern baseline coverage");

    std::ranges::reverse(result.radiation);
    expect(necwb::analysis::optimizationResultCoverage(result).radiation == coverage.radiation,
        "radiation coverage fingerprints are independent of solver sample order");
}

void testOptimizationPresets()
{
    using namespace necwb::analysis;

    const auto definitions = optimizationPresetDefinitions();
    expect(definitions.size() == 8, "optimization preset catalog includes seven goals and Custom");
    expect(!optimizationPresetObjective(OptimizationPresetId::Custom),
        "Custom does not replace the current objective");

    const OptimizationPresetParameters parameters{75.0, 1.8};
    const auto minimizeSwr = optimizationPresetObjective(
        OptimizationPresetId::MinimizeSwr, parameters);
    expect(minimizeSwr && minimizeSwr->referenceImpedance == 75.0
            && minimizeSwr->swrWeight == 1.0
            && minimizeSwr->swrGoal == OptimizationGoal::Minimize
            && minimizeSwr->swrAggregation == OptimizationAggregation::Maximum
            && minimizeSwr->resistanceWeight == 0.0
            && minimizeSwr->forwardGainWeight == 0.0,
        "minimize SWR preset continuously rewards lower worst-band SWR");

    const auto swr = optimizationPresetObjective(OptimizationPresetId::SwrLimit, parameters);
    expect(swr && swr->referenceImpedance == 75.0 && swr->swrWeight == 1.0
            && swr->swrGoal == OptimizationGoal::GoodEnough && swr->swrTarget == 1.8
            && swr->swrGoodEnoughDirection == GoodEnoughDirection::AtMost
            && swr->swrAggregation == OptimizationAggregation::Maximum
            && swr->resistanceWeight == 0.0 && swr->forwardGainWeight == 0.0,
        "SWR limit preset configures only worst-band SWR compliance");

    const auto match = optimizationPresetObjective(
        OptimizationPresetId::FeedpointMatch, parameters);
    expect(match && match->swrWeight == 0.0 && match->resistanceWeight == 1.0
            && match->resistanceGoal == OptimizationGoal::Target
            && match->resistanceTargetOhms == 75.0
            && match->resistanceAggregation == OptimizationAggregation::Maximum
            && match->reactanceWeight == 1.0
            && match->reactanceGoal == OptimizationGoal::Target
            && match->reactanceTargetOhms == 0.0
            && match->reactanceAggregation == OptimizationAggregation::Maximum,
        "feedpoint match preset targets reference resistance and zero reactance");

    const auto gain = optimizationPresetObjective(OptimizationPresetId::PeakGain, parameters);
    expect(gain && gain->forwardGainWeight == 1.0
            && gain->forwardGainGoal == OptimizationGoal::Maximize
            && gain->forwardGainAggregation == OptimizationAggregation::Minimum
            && gain->directionalEvaluationMode == DirectionalEvaluationMode::StrongestInAzimuthCut,
        "peak gain preset maximizes the weakest frequency in a tracked cut");

    const auto frontToBack = optimizationPresetObjective(
        OptimizationPresetId::FrontToBack, parameters);
    expect(frontToBack && frontToBack->frontToBackWeight == 1.0
            && frontToBack->frontToBackGoal == OptimizationGoal::Maximize
            && frontToBack->frontToBackAggregation == OptimizationAggregation::Minimum,
        "front-to-back preset maximizes the weakest frequency");

    const auto frontToRear = optimizationPresetObjective(
        OptimizationPresetId::FrontToRear, parameters);
    expect(frontToRear && frontToRear->frontToRearWeight == 1.0
            && frontToRear->frontToRearGoal == OptimizationGoal::Maximize
            && frontToRear->frontToRearAggregation == OptimizationAggregation::Minimum,
        "front-to-rear preset maximizes the weakest frequency");

    const auto combined = optimizationPresetObjective(
        OptimizationPresetId::SwrAndGain, parameters);
    expect(combined && combined->swrWeight == 1.0
            && combined->swrGoal == OptimizationGoal::GoodEnough
            && combined->swrTarget == 1.8 && combined->forwardGainWeight == 1.0
            && combined->forwardGainGoal == OptimizationGoal::Maximize
            && combined->forwardGainAggregation == OptimizationAggregation::Minimum,
        "combined preset balances SWR compliance and weakest-frequency gain");

    for (const auto& definition : definitions) {
        if (definition.id == OptimizationPresetId::Custom) continue;
        const auto objective = optimizationPresetObjective(definition.id, parameters);
        const auto directional = objective && (objective->forwardGainWeight > 0.0
            || objective->frontToBackWeight > 0.0 || objective->frontToRearWeight > 0.0);
        expect(directional == definition.requiresDirectionalSetup,
            "preset directional requirement matches enabled criteria");
    }
}

void testUtf8BomParsing()
{
    const std::string source = "\xEF\xBB\xBFGW 1 3 0 0 0 1 0 0 .001\nGE 0\nEN\n";
    const auto document = necwb::nec::NecParser{}.parse(source);
    expect(document.cards().size() == 3
            && document.cards()[0].kind == necwb::nec::NecCardKind::GeometryWire
            && document.cards()[0].mnemonic == "GW",
        "UTF-8 BOM does not hide the first NEC card mnemonic");
    expect(document.cards()[0].fields.size() == 9
            && document.cards()[0].fields[0] == "1",
        "UTF-8 BOM does not alter first-card fields");
    expect(necwb::nec::NecWriter{}.write(document) == source,
        "UTF-8 BOM is preserved by source round trips");
}

void testLegacyFreeFormatParsing()
{
    const std::string source =
        "CM Dipolo per i 40m  ( i2kfx )\n"
        "CM\n"
        "CM\n"
        "CMPP  1 0 0 0 0\n"
        "CE\n"
        "GW 1 21  0 -10.64 0  0  +10.64  0 0.004\n"
        "GE 0\n"
        "FR 0 0 0 0 7.05\n"
        "EX 0 1 11 0 1.0 0.0\n"
        "PT -1\n"
        "RP  0, 1, 1,  1001, 90, 0, 0, 0\n"
        "RP  0, 1, 1,  1001, 90,180, 0, 0\n"
        "RP  0, 1, 361, 1001, 90, 0, 1, 1\n"
        "RP  0, 361, 1, 1001, 0, 0, 1, 1\n"
        "EN\n";
    const auto document = necwb::nec::NecParser{}.parse(source);
    const auto setup = necwb::nec::NecSetupConverter{}.convert(document);
    const auto result = necwb::nec::NecModelChecker{}.check(document);
    expect(document.cards().size() == 15
            && document.cards()[3].kind == necwb::nec::NecCardKind::Comment,
        "NEC card mnemonics use their first two characters");
    expect(document.cards()[10].fields.size() == 8
            && document.cards()[11].fields.size() == 8,
        "free-format NEC fields accept mixed comma and whitespace separators");
    expect(result.errorCount() == 0 && result.model.wireCount() == 1,
        "legacy signed and comma-separated NEC deck passes model checking");
    expect(setup.frequency && setup.frequency->count == 1
            && setup.frequency->startMHz == 7.05,
        "zero FR frequency count uses the NEC-2 single-frequency default");
    expect(setup.radiationPatterns.size() == 4,
        "all comma-separated RP requests convert to structured requests");
    expect(necwb::nec::NecWriter{}.write(document) == source,
        "legacy free-format parsing preserves authored source exactly");
}

void testSourceLineEditing()
{
    const std::string source = "CM note\nGW 1 3 0 0 0 1 0 0 .001\nEN\n";
    const auto replaced = necwb::nec::replaceSourceLine(source, 2, "GW replacement");
    expect(replaced && *replaced == "CM note\nGW replacement\nEN\n",
        "source-line replacement preserves line structure and trailing newline");
    const auto inserted = necwb::nec::insertSourceLine(source, 2, "GE 0");
    expect(inserted && *inserted == "CM note\nGW 1 3 0 0 0 1 0 0 .001\nGE 0\nEN\n",
        "source-line insertion uses a zero-based insertion boundary");
    const auto removed = necwb::nec::removeSourceLine(source, 1);
    expect(removed && *removed == "GW 1 3 0 0 0 1 0 0 .001\nEN\n",
        "source-line deletion preserves remaining lines");
    expect(!necwb::nec::replaceSourceLine(source, 0, "invalid")
            && !necwb::nec::removeSourceLine(source, 99)
            && !necwb::nec::insertSourceLine(source, 99, "invalid"),
        "source-line editing rejects invalid positions");
}

void testSourceDocumentCache()
{
    necwb::nec::NecSourceCache cache;
    const std::string source =
        "SY length=2\nGW 1 3 0 0 0 length 0 0 .001\nGE 0\nEN\n";
    cache.update(source);
    const auto initialRevision = cache.revision();
    expect(cache.document().cards().size() == 4,
        "source cache parses the authored document");
    expect(cache.resolution().ok() && cache.resolvedDocument() != nullptr
            && cache.resolvedDocument()->cards()[1].fields[5] == "2",
        "source cache resolves and parses symbolic source");

    cache.update(source);
    expect(cache.revision() == initialRevision,
        "source cache reuses an unchanged source revision");

    cache.update("SY length=3\nGW 1 3 0 0 0 length 0 0 .001\nGE 0\nEN\n");
    expect(cache.revision() == initialRevision + 1
            && cache.resolvedDocument()->cards()[1].fields[5] == "3",
        "source cache rebuilds after a source edit");

    cache.update("SY length=missing\nGW 1 3 0 0 0 length 0 0 .001\nGE 0\nEN\n");
    expect(!cache.resolution().ok() && cache.resolvedDocument() == nullptr,
        "source cache does not retain a stale resolved document after an error");

    const auto invalidRevision = cache.revision();
    const auto invalidSource = std::string(cache.source());
    cache.invalidate();
    cache.update(invalidSource);
    expect(cache.revision() == invalidRevision + 1,
        "source cache rebuilds an explicitly invalidated revision");
}

void testKnownCardsAreRecognized()
{
    const std::string source = "CM note\nCE\nSY length=1\nGW 1 3 0 0 0 1 0 0 .001\nGS 0 0 1\nGE\nEX\nLD\nGN\nFR\nRP\nTL\nNT\nZ0 50\nZO 75\nEN";
    const auto document = necwb::nec::NecParser{}.parse(source);
    const auto cards = document.cards();
    expect(cards.size() == 16, "all known card lines are parsed");
    expect(cards[0].kind == necwb::nec::NecCardKind::Comment, "CM recognized");
    expect(cards[2].kind == necwb::nec::NecCardKind::Symbol, "SY recognized");
    expect(cards[3].kind == necwb::nec::NecCardKind::GeometryWire, "GW recognized");
    expect(cards[4].kind == necwb::nec::NecCardKind::GeometryScale, "GS recognized");
    expect(cards[13].kind == necwb::nec::NecCardKind::ReferenceImpedance
            && cards[14].kind == necwb::nec::NecCardKind::ReferenceImpedance,
        "canonical Z0 and legacy ZO reference impedance cards are recognized");
    expect(cards[15].kind == necwb::nec::NecCardKind::End, "EN recognized");
}

void testCompleteNec2CardCatalog()
{
    const auto catalog = necwb::nec::necCardCatalog();
    expect(catalog.size() == 37, "catalog contains the complete NEC-2 vocabulary and Workbench extensions");
    std::string source;
    for (const auto& spec : catalog) source += std::string(spec.mnemonic) + '\n';
    source += "ZZ 1\n";
    const auto document = necwb::nec::NecParser{}.parse(source);
    expect(document.cards().size() == catalog.size() + 1,
        "catalog deck retains every standard and extension card");
    for (std::size_t index = 0; index < catalog.size(); ++index) {
        expect(document.cards()[index].kind != necwb::nec::NecCardKind::Unknown,
            "every catalog card is recognized");
    }
    expect(document.cards().back().kind == necwb::nec::NecCardKind::Unknown,
        "uncatalogued extensions remain distinguishable and preserved");
    expect(necwb::nec::NecWriter{}.write(document) == source,
        "recognized card coverage does not alter source round trips");
    expect(necwb::nec::findNecCardSpec("GA")->kind == necwb::nec::NecCardKind::GeometryOther
            && necwb::nec::findNecCardSpec("NE")->kind == necwb::nec::NecCardKind::ControlOther,
        "generated geometry and additional controls have stable semantic groups");

    constexpr std::array structuredCards{
        "GW", "GA", "GH", "SP", "SM", "SC", "GS", "GE", "FR", "GN", "LD", "EX",
        "TL", "NT", "RP", "XQ", "SY", "Z0", "ZO"};
    for (const auto mnemonic : structuredCards) {
        const auto* spec = necwb::nec::findNecCardSpec(mnemonic);
        expect(spec != nullptr
                && spec->support == necwb::nec::NecCardSupport::StructuredEditable,
            "dedicated structured card editors match the catalog support contract");
    }

    constexpr std::array understoodCards{
        "CM", "CE", "GC", "GM", "GX", "GR", "GF", "EK", "KH", "CP", "EN",
        "GD", "NE", "NH", "NX", "PQ", "PT", "WG"};
    for (const auto mnemonic : understoodCards) {
        const auto* spec = necwb::nec::findNecCardSpec(mnemonic);
        expect(spec != nullptr && spec->support == necwb::nec::NecCardSupport::Understood,
            "generic fixed-field cards remain distinguished from dedicated editors");
    }
}

void testSymbolResolution()
{
    const std::string source =
        "CM parameterized dipole\r\nCE\r\n"
        "SY half = 5, Height=2+4\r\n"
        "SY length=half*2, segments=2^4+5\r\n"
        "\r\n"
        "GW 1 segments -half 0 height half 0 Height 0.001\r\n"
        "GE 0\r\n"
        "EX 0 1 (segments+1)/2 0 1 0\r\n"
        "FR 0 1 0 0 7*2.025 0\r\n"
        "EN\r\n";
    const auto resolution = necwb::nec::NecSymbolResolver{}.resolve(source);
    expect(resolution.ok(), "valid symbols and expressions resolve without diagnostics");
    expect(resolution.definitions.size() == 4, "all symbol assignments are retained");
    expect(resolution.definitions[0].name == "half" && resolution.definitions[0].value == 5.0,
        "symbol definitions retain names and evaluated values");
    expect(resolution.definitions[0].expression == "5",
        "plain numeric assignment expressions are retained");
    expect(resolution.definitions[3].name == "segments" && resolution.definitions[3].value == 21.0,
        "later assignments can use arithmetic and earlier symbols");
    const auto scientificLiteral = necwb::nec::NecSymbolResolver{}.resolve(
        "SY radius=1.0e-3, offset=+2.5\n");
    expect(scientificLiteral.ok() && scientificLiteral.definitions.size() == 2,
        "signed and scientific numeric assignments remain available");
    const auto derivedOverride = necwb::nec::NecSymbolResolver{}.resolve(
        "SY FT=0.3048\nSY len=66*FT\nGW 1 11 0 0 0 len 0 0 0.001\nGE 0\n",
        {{"len", 10.0}});
    expect(derivedOverride.ok()
            && derivedOverride.generatedDeck.find("GW 1 11 0 0 0 10 0 0 0.001")
                != std::string::npos,
        "expression-based symbols accept candidate overrides before downstream use");
    expect(resolution.generatedDeck.find("SY ") == std::string::npos,
        "generated numeric deck omits Workbench symbol declarations");

    // Typing an expression into a cell: the names it needs and the value that keeps the cell.
    expect(necwb::nec::undefinedSymbols("len/2 + Half*1e3 - len + w_2", resolution.definitions)
            == std::vector<std::string>{"len", "w_2"},
        "an expression's undefined names are listed once, skipping known names and exponents");
    expect(necwb::nec::symbolValueKeeping("len/2", "len", resolution.definitions, 5.1) == 10.2
            && necwb::nec::symbolValueKeeping("2*len+half", "len", resolution.definitions, 7.0) == 1.0
            && !necwb::nec::symbolValueKeeping("len^2", "len", resolution.definitions, 4.0)
            && !necwb::nec::symbolValueKeeping("len*w", "len", resolution.definitions, 4.0),
        "a new symbol's value keeps a linear expression at the cell's value, and only then");

    const std::string editableSymbols =
        "CM symbols\r\nSY length=10, half=length/2\r\nGW 1 11 -half 0 0 half 0 0 .001\r\nEN\r\n";
    const auto insertedSymbol = necwb::nec::insertSymbolDefinition(
        editableSymbols, "height", "6*0.3048");
    expect(insertedSymbol.find("SY height=6*0.3048\r\nGW") != std::string::npos,
        "new symbol is inserted after existing SY definitions with line endings preserved");
    const auto replacedSymbol = necwb::nec::replaceSymbolDefinition(
        editableSymbols, 2, "half", "halfLength", "length/2+0.1");
    expect(replacedSymbol && replacedSymbol->find(
        "SY length=10, halfLength=length/2+0.1") != std::string::npos,
        "one assignment on a multi-symbol SY line can be replaced");
    const auto removedSymbol = necwb::nec::removeSymbolDefinition(
        editableSymbols, 2, "length");
    expect(removedSymbol && removedSymbol->find("SY half=length/2") != std::string::npos
            && removedSymbol->find("SY length=") == std::string::npos,
        "one assignment on a multi-symbol SY line can be removed");
    const std::string linkedSymbol =
        "CM len stays in comments\r\nSY len=-2.5, other=len*2\r\n"
        "GW 1 11 0 0 len 0 0 -len 1e-3\r\nEX 0 1 6 0 len^2 0\r\nEN\r\n";
    const auto unlinked = necwb::nec::removeSymbolDefinition(linkedSymbol, 2, "LEN");
    expect(unlinked && necwb::nec::symbolReferenceCount(*unlinked, "len") == 4,
        "symbol uses are counted in card fields and other SY expressions, not comments");
    const auto inlined = unlinked
        ? necwb::nec::inlineSymbolReferences(*unlinked, "len", -2.5) : std::string{};
    expect(inlined.find("CM len stays in comments\r\nSY other=-2.5*2\r\n"
               "GW 1 11 0 0 -2.5 0 0 -(-2.5) 1e-3\r\nEX 0 1 6 0 (-2.5)^2 0") != std::string::npos
            && necwb::nec::NecSymbolResolver{}.resolve(inlined).ok(),
        "deleting a used symbol writes its value into each use and keeps the deck resolvable");
    const auto extension = necwb::nec::removeSymbolDefinition("SY len=5\nXX len\nEN\n", 1, "len");
    expect(extension && necwb::nec::symbolReferenceCount(*extension, "len") == 0
            && necwb::nec::inlineSymbolReferences(*extension, "len", 5.0) == "XX len\nEN\n",
        "unrecognized cards are preserved verbatim when a symbol is inlined");
    const std::string fixedCard =
        "CM fixed geometry\r\nGW 1 11 -5 0 6 5 0 6 0.001\r\nGE 0\r\n";
    const auto parameterized = necwb::nec::parameterizeNecCardField(
        fixedCard, 2, 2, "wire_x1");
    expect(parameterized
            && parameterized->find("SY wire_x1=5\r\nGW 1 11 -wire_x1 0 6 5 0 6 0.001")
                != std::string::npos,
        "a negative numeric field becomes a positive SY magnitude with a negated reference");
    const auto parameterizedResolution = parameterized
        ? necwb::nec::NecSymbolResolver{}.resolve(*parameterized)
        : necwb::nec::SymbolResolution{};
    expect(parameterizedResolution.ok()
            && parameterizedResolution.generatedDeck.find(
                "GW 1 11 -5 0 6 5 0 6 0.001") != std::string::npos,
        "a promoted field resolves back to the original numeric NEC card");
    const auto symmetricReference = necwb::nec::symbolReferencePreservingValue(
        "wire_x1", 5.0, 5.0);
    const auto symmetricWire = parameterized
        ? necwb::nec::replaceNecCardFieldExpression(
            *parameterized, 3, 5, symmetricReference)
        : std::optional<std::string>{};
    expect(symmetricWire && symmetricWire->find(
            "SY wire_x1=5\r\nGW 1 11 -wire_x1 0 6 wire_x1 0 6 0.001")
                != std::string::npos,
        "one positive SY magnitude controls opposite signed symmetric wire endpoints");
    const auto detachedSymmetricField = symmetricWire
        ? necwb::nec::replaceNecCardFieldExpression(*symmetricWire, 3, 2, "-5")
        : std::optional<std::string>{};
    expect(detachedSymmetricField && detachedSymmetricField->find(
            "GW 1 11 -5 0 6 wire_x1 0 6 0.001") != std::string::npos,
        "detaching a signed parameter writes the resolved number into the raw GW field");
    expect(necwb::nec::symbolReferencePreservingValue("half_length", 5.0, -5.0)
                == "-half_length"
            && necwb::nec::symbolReferencePreservingValue("half_length", 5.0, 5.0)
                == "half_length"
            && necwb::nec::symbolReferencePreservingValue("offset", 3.0, 4.0)
                == "offset",
        "existing parameters preserve matching direct and opposite field signs");
    expect(!necwb::nec::parameterizeNecCardField(
            "FR 0 1 0 0 start 0\n", 1, 4, "frequency"),
        "an existing symbolic field is not promoted a second time");
    {
        const auto resolved = necwb::nec::NecSymbolResolver{}.resolve(
            "SY W1_SEG=21\nGW 1 W1_SEG 0 0 0 1 0 0 .001\nGE 0\nEN\n");
        const auto converted = necwb::nec::NecModelConverter{}.convert(
            necwb::nec::NecParser{}.parse(resolved.resolvedSource));
        expect(resolved.ok() && converted.model.wireCount() == 1
                && converted.model.wires().front().segments == 21,
            "a variable in a wire's segment count resolves to a whole number of segments");
    }
    const auto commaField = necwb::nec::replaceNecCardFieldExpression(
        "CE\nGW 1,21,-1.87,0.,-1.87,1.87,0.,-1.87,.000814\nGE 0\nEN\n", 2, 2, "W1_X1");
    expect(commaField && commaField->find("GW 1,21,W1_X1,0.,-1.87") != std::string::npos,
        "a comma-separated card field takes a variable name in place");
    const auto relinkedField = necwb::nec::replaceNecCardFieldExpression(
        "SY first=5\nSY second=6\nGW 1 11 first 0 0 10 0 0 .001\n",
        3, 2, "second");
    expect(relinkedField && relinkedField->find(
            "GW 1 11 second 0 0 10 0 0 .001") != std::string::npos,
        "a parameter-controlled field can be linked to a different existing symbol");
    const auto detachedField = relinkedField
        ? necwb::nec::replaceNecCardFieldExpression(*relinkedField, 3, 2, "6")
        : std::optional<std::string>{};
    expect(detachedField && detachedField->find(
            "GW 1 11 6 0 0 10 0 0 .001") != std::string::npos,
        "detaching a parameter replaces the raw NEC card field with its resolved numeric value");
    {
        // Every card keeps an expression as written, and resolves it to the value it stands for.
        const std::string deck =
            "SY len=10, r1=50, v=1, z=75, g=0.02\n"
            "GA 2 9 len/20 0 180 0.001\n"
            "GH 3 40 len/200 len/20 0.1 0.1 0.1 0.1 0.001\n"
            "GW 1 21 0 0 -len/2 0 0 len/2 0.001\n"
            "GS 0 0 len/10\n"
            "GE 0\n"
            "GN 2 0 0 0 len+3 g/4\n"
            "EX 0 1 11 0 v*2 0\n"
            "LD 0 1 1 1 r1 0 0\n"
            "TL 1 5 1 15 z len/4 0 0 0 0\n"
            "NT 1 5 1 15 g 0 -g 0 g 0\n"
            "FR 0 1 0 0 len+4.175 0\n"
            "RP 0 37 2 1000 0 0 len/2 180 0 0\n"
            "Z0 r1\n"
            "EN\n";
        const auto written = necwb::nec::NecParser{}.parse(deck);
        const auto field = [&written](std::size_t line, std::size_t index) {
            return written.cards()[line - 1].fields[index];
        };
        expect(field(2, 2) == "len/20" && field(3, 3) == "len/20" && field(5, 2) == "len/10"
                && field(7, 5) == "g/4" && field(8, 4) == "v*2" && field(9, 4) == "r1"
                && field(10, 5) == "len/4" && field(11, 6) == "-g" && field(12, 4) == "len+4.175"
                && field(13, 6) == "len/2" && field(14, 0) == "r1",
            "GA, GH, GS, GN, EX, LD, TL, NT, FR, RP and Z0 parse an expression field as written");
        const auto resolved = necwb::nec::NecSymbolResolver{}.resolve(deck);
        const auto values = necwb::nec::NecParser{}.parse(resolved.resolvedSource);
        const auto value = [&values](std::size_t line, std::size_t index) {
            return values.cards()[line - 1].fields[index];
        };
        expect(resolved.ok() && value(2, 2) == "0.5" && value(3, 3) == "0.5" && value(5, 2) == "1"
                && value(7, 4) == "13" && value(7, 5) == "0.005" && value(13, 6) == "5"
                && value(14, 0) == "50",
            "GA, GH, GS, GN, RP and Z0 expressions resolve to their values");
        const auto setup = necwb::nec::NecSetupConverter{}.convert(values);
        expect(setup.excitations.size() == 1 && setup.excitations.front().magnitude == 2.0
                && setup.loads.size() == 1 && setup.loads.front().value1 == 50.0
                && setup.transmissionLines.size() == 1
                && setup.transmissionLines.front().characteristicImpedance == 75.0
                && setup.transmissionLines.front().lengthMeters == 2.5
                && setup.networks.size() == 1 && setup.networks.front().y12Real == -0.02
                && setup.frequency && setup.frequency->startMHz == 14.175
                && setup.ground && setup.ground->relativePermittivity == 13.0
                && setup.referenceImpedance && setup.referenceImpedance->ohms == 50.0,
            "EX, LD, TL, NT, FR, GN and Z0 expressions reach the setup as their values");
        // A typed expression goes in as one field, spaces dropped; past the card's last field
        // it follows zeros; it stays as written through the deck.
        const auto typed = necwb::nec::replaceNecCardFieldExpression(deck, 9, 4, "r1 * 2");
        const auto extended = typed
            ? necwb::nec::replaceNecCardFieldExpression(*typed, 8, 7, "len / 5")
            : std::optional<std::string>{};
        expect(extended && extended->find("\nLD 0 1 1 1 r1*2 0 0\n") != std::string::npos
                && extended->find("\nEX 0 1 11 0 v*2 0 0 len/5\n") != std::string::npos
                && !necwb::nec::replaceNecCardFieldExpression(deck, 9, 4, "1,2")
                && !necwb::nec::replaceNecCardFieldExpression(deck, 1, 0, "len"),
            "a typed expression is one field without spaces, reaches past the last field, and never splits on a comma");
        // Changing a variable changes every field that uses it.
        auto changed = *extended;
        changed.replace(changed.find("r1=50"), 5, "r1=60");
        changed.replace(changed.find("v=1"), 3, "v=3");
        const auto again = necwb::nec::NecSetupConverter{}.convert(necwb::nec::NecParser{}.parse(
            necwb::nec::NecSymbolResolver{}.resolve(changed).resolvedSource));
        expect(again.loads.size() == 1 && again.loads.front().value1 == 120.0
                && again.excitations.size() == 1 && again.excitations.front().magnitude == 6.0
                && again.referenceImpedance && again.referenceImpedance->ohms == 60.0,
            "a changed variable updates the evaluated load, source and reference impedance");
    }
    expect(resolution.resolvedSource.find("CE\r\n\r\n\r\n\r\nGW") != std::string::npos,
        "line-preserving resolution replaces each SY declaration with a blank source line");
    expect(resolution.generatedDeck.find("GW 1 21 -5 0 6 5 0 6 0.001") != std::string::npos,
        "symbolic geometry fields become numeric NEC fields");
    expect(resolution.generatedDeck.find("EX 0 1 11 0 1 0") != std::string::npos,
        "integer expressions resolve for segment references");
    expect(resolution.generatedDeck.find("FR 0 1 0 0 14.175 0") != std::string::npos,
        "arithmetic-only fields resolve without a named symbol");
    expect(resolution.generatedDeck.find("\r\n\r\nGW") != std::string::npos,
        "retained blank lines and CRLF endings survive numeric generation");
    expect(!resolution.generatedDeck.empty() && resolution.generatedDeck.ends_with("\r\n"),
        "generated deck preserves the final line ending");
    const auto resolvedDocument = necwb::nec::NecParser{}.parse(resolution.resolvedSource);
    const auto checked = necwb::nec::NecModelChecker{}.check(resolvedDocument);
    expect(checked.errorCount() == 0 && checked.model.wireCount() == 1,
        "resolved deck is valid input for the existing NEC model pipeline");
    expect(checked.model.wires().front().sourceLine == 6,
        "line-preserving resolution keeps semantic objects mapped to parameterized source lines");
    const auto generatedDocument = necwb::nec::NecParser{}.parse(resolution.generatedDeck);
    const auto generatedSetup = necwb::nec::NecSetupConverter{}.convert(generatedDocument);
    expect(generatedSetup.frequency && generatedSetup.frequency->startMHz == 14.175,
        "generated numeric deck converts through the existing setup pipeline");
    const auto solverInput = necwb::analysis::prepareSolverInput(
        resolution.generatedDeck, generatedSetup);
    expect(solverInput.find("SY ") == std::string::npos
            && solverInput.find("FR 0 1 0 0 14.175 0") != std::string::npos,
        "native solver input contains resolved numeric cards and no Workbench symbols");
    const std::string tabbedFourNec2Input =
        "CM G5RV Multiband Antenna\r\n"
        "CE\r\n"
        "GW\t1\t31\t0\t-15\t0\t0\t15\t0\t.003\r\n"
        "GE\t0\r\n"
        "GN\t-1\r\n"
        "EK\r\n"
        "EX\t0\t1\t16\t0\t1.0\t0\t0\t0\r\n"
        "FR\t0\t0\t0\t0\t14.2\t0\r\n"
        "XQ\r\n"
        "EN\r\n";
    const auto fourNec2Input = necwb::analysis::formatSolverInputForBackend(
        tabbedFourNec2Input, "nec2dxs");
    expect(fourNec2Input.find('\t') == std::string::npos
            && fourNec2Input.find("GW 1 31 0 -15 0 0 15 0 .003\r\n")
                != std::string::npos
            && fourNec2Input.find("EX 0 1 16 0 1.0 0 0 0\r\n")
                != std::string::npos
            && fourNec2Input.ends_with("EN\r\n"),
        "4nec2 NEC2dXS input uses canonical space-delimited fields and preserves line endings");
    expect(necwb::analysis::formatSolverInputForBackend(
               tabbedFourNec2Input, "nec2") == tabbedFourNec2Input
            && necwb::analysis::formatSolverInputForBackend(
                tabbedFourNec2Input, "opennec") == tabbedFourNec2Input,
        "backend input formatting leaves NEC2C and OpenNEC decks unchanged");
    const auto overridden = necwb::nec::NecSymbolResolver{}.resolve(source, {{"HALF", 7.5}});
    expect(overridden.ok()
            && overridden.generatedDeck.find("GW 1 21 -7.5 0 6 7.5 0 6 0.001") != std::string::npos,
        "case-insensitive symbol overrides generate optimization candidates");
    const auto impedanceInput = necwb::analysis::prepareImpedanceInput(
        "FR 0 1 0 0 7.1 0\nRP 0 37 36 1000 0 0 5 10\nEN\n");
    expect(impedanceInput.find("RP ") == std::string::npos,
        "impedance-only solver input removes expensive radiation requests");
    expect(impedanceInput.find("XQ 0\nEN") != std::string::npos,
        "impedance-only solver input inserts an execution request before EN");
    const auto existingExecution = necwb::analysis::prepareImpedanceInput(
        "FR 0 1 0 0 7.1 0\r\nXQ 0\r\nEN\r\n");
    expect(existingExecution == "FR 0 1 0 0 7.1 0\r\nXQ 0\r\nEN\r\n",
        "impedance-only input preserves an existing execution request and line endings");
    const std::array explicitFrequencies{21.2, 7.15, 7.0, 7.15,
        std::numeric_limits<double>::quiet_NaN(), -1.0};
    const auto explicitInput = necwb::analysis::prepareExplicitFrequencyInput(
        "FR 0 16 0 0 7 0.02\r\nRP 0 181 1 1000 0 0 1 0 0 0\r\nXQ 0\r\nEN\r\n",
        explicitFrequencies);
    expect(explicitInput ==
            "FR 0 1 0 0 7 0\r\nXQ 0\r\n"
            "FR 0 1 0 0 7.15 0\r\nXQ 0\r\n"
            "FR 0 1 0 0 21.2 0\r\nXQ 0\r\nEN\r\n",
        "explicit-frequency input sorts and deduplicates valid points while replacing old requests");
    const necwb::model::FrequencyDefinition quickSweep{0, 36, 14.0, 0.01, 0};
    const auto quickImpedance = necwb::analysis::prepareFrequencySweepInput(
        "GW 1 11 0 0 0 1 0 0 .001\r\nGE 0\r\nEX 0 1 6 0 1 0\r\n"
        "FR 0 1 0 0 7.1 0\r\nRP 0 19 37 1000 0 0 5 10\r\nEN\r\n",
        quickSweep, false);
    const auto quickImpedanceDocument = necwb::nec::NecParser{}.parse(quickImpedance);
    const auto quickImpedanceSetup = necwb::nec::NecSetupConverter{}.convert(
        quickImpedanceDocument);
    expect(quickImpedanceSetup.frequency && quickImpedanceSetup.frequency->count == 36
            && std::abs(quickImpedanceSetup.frequency->startMHz - 14.0) < 1.0e-12
            && std::abs(quickImpedanceSetup.frequency->step - 0.01) < 1.0e-12
            && quickImpedanceSetup.radiationPatterns.empty()
            && quickImpedanceSetup.executionRequest.has_value()
            && quickImpedance.find("\r\n") != std::string::npos,
        "quick impedance sweep replaces FR, removes RP, inserts XQ, and preserves line endings");
    const auto quickRadiation = necwb::analysis::prepareFrequencySweepInput(
        "FR 0 1 0 0 7.1 0\nXQ 0\nRP 0 19 37 1000 0 0 5 10\nEN\n",
        quickSweep, true);
    const auto quickRadiationDocument = necwb::nec::NecParser{}.parse(quickRadiation);
    const auto quickRadiationSetup = necwb::nec::NecSetupConverter{}.convert(
        quickRadiationDocument);
    expect(quickRadiationSetup.frequency && quickRadiationSetup.frequency->count == 36
            && quickRadiationSetup.radiationPatterns.size() == 1
            && !quickRadiationSetup.executionRequest.has_value()
            && quickRadiation.find("FR 0 36 0 0 14 0.01\nRP") != std::string::npos,
        "quick radiation sweep retains RP while replacing authored FR and XQ requests");

    const auto invalid = necwb::nec::NecSymbolResolver{}.resolve(
        "SY first=missing+1, good=2, GOOD=3, zero=1/0\n"
        "GW 1 unknown 0 0 0 1 0 0 .001\n"
        "XX textual-extension\n");
    expect(!invalid.ok() && invalid.diagnostics.size() == 4,
        "unknown, duplicate, zero-divisor, and unresolved field errors are reported");
    expect(invalid.definitions.size() == 1 && invalid.definitions.front().name == "good",
        "invalid assignments do not hide independent valid definitions");
    expect(invalid.generatedDeck.find("XX textual-extension") != std::string::npos,
        "unsupported card text remains untouched during symbol resolution");
}

void testCardFieldEditingPreservesExpressions()
{
    const std::string wire = "GW  1  11  0  -hlen  height  0  hlen  height  rad";
    const std::array wireReplacement{
        necwb::nec::NecFieldReplacement{1, "29"}};
    const auto updatedWire = necwb::nec::replaceNecCardFields(wire, wireReplacement);
    expect(updatedWire && *updatedWire
            == "GW  1  29  0  -hlen  height  0  hlen  height  rad",
        "field editing changes only the selected GW field");
    expect(necwb::nec::necCardFieldIsNumeric(wire, 0)
            && !necwb::nec::necCardFieldIsNumeric(wire, 3)
            && !necwb::nec::necCardFieldIsNumeric(wire, 8),
        "symbolic GW geometry fields are distinguished from numeric fields");
    expect(necwb::nec::necCardFieldIsNumeric("GW 1 11 +1D-3 0 0 1 0 0 .001", 2),
        "signed Fortran-exponent fields remain numeric");
    // Commas separate fields as spaces do, and the mnemonic is two letters.
    const std::string commaWire = "GW 1,21,-1.87,0.,len,1.87,0.,-1.87,.000814";
    const std::array commaReplacement{necwb::nec::NecFieldReplacement{1, "31"}};
    const auto updatedCommaWire = necwb::nec::replaceNecCardFields(commaWire, commaReplacement);
    expect(necwb::nec::necCardFieldIsNumeric(commaWire, 0)
            && necwb::nec::necCardFieldText(commaWire, 0) == "1"
            && !necwb::nec::necCardFieldIsNumeric(commaWire, 4)
            && necwb::nec::necCardFieldIsNumeric(commaWire, 8)
            && necwb::nec::necCardFieldText("GW1 2 3", 0) == "1"
            && updatedCommaWire && *updatedCommaWire == "GW 1,31,-1.87,0.,len,1.87,0.,-1.87,.000814",
        "comma-separated card fields are read and edited one at a time");

    const std::string line = "TL 1 11 2 9 z0 electrical_len 0 0 0 0";
    const std::array lineReplacements{
        necwb::nec::NecFieldReplacement{1, "15"},
        necwb::nec::NecFieldReplacement{3, "13"}};
    const auto updatedLine = necwb::nec::replaceNecCardFields(line, lineReplacements);
    expect(updatedLine && *updatedLine
            == "TL 1 15 2 13 z0 electrical_len 0 0 0 0",
        "field editing preserves unrelated symbolic TL values");
}

void testWireConversion()
{
    const std::string source = "GW 7 21 -5 0 10 5 0 10 .001\nEN\n";
    const auto document = necwb::nec::NecParser{}.parse(source);
    const auto result = necwb::nec::NecModelConverter{}.convert(document);
    expect(result.issues.empty(), "valid GW has no conversion issues");
    expect(result.model.wireCount() == 1, "valid GW creates one wire");
    const auto& wire = result.model.wires().front();
    expect(wire.tag == 7, "wire tag is converted");
    expect(wire.segments == 21, "wire segments are converted");
    expect(wire.start.x == -5.0 && wire.end.x == 5.0, "wire endpoints are converted");
    expect(wire.radius == 0.001, "wire radius is converted");
    expect(wire.sourceLine == 1, "wire retains source mapping");
}

void testInvalidWireIsDiagnosed()
{
    const std::string source = "GW 1 0 0 0 0 0 0 0 -1\nGW malformed\n";
    const auto result = necwb::nec::NecModelConverter{}.convert(necwb::nec::NecParser{}.parse(source));
    expect(result.model.empty(), "invalid wires do not enter semantic model");
    expect(result.issues.size() == 2, "invalid wires produce diagnostics");
    expect(result.issues[0].lineNumber == 1 && result.issues[1].lineNumber == 2,
        "diagnostics retain source lines");
}

void testGeometryScaleConversion()
{
    const auto document = necwb::nec::NecParser{}.parse(
        "GW 1 3 0 0 0 10 0 0 .1\n"
        "GS 0 0 0.3048\n"
        "GW 2 3 0 0 0 10 0 0 .1\n"
        "GE 0\n");
    const auto result = necwb::nec::NecModelConverter{}.convert(document);
    expect(result.issues.empty() && result.model.wireCount() == 2,
        "valid GS geometry converts without issues");
    expect(std::abs(result.model.wires()[0].end.x - 3.048) < 1.0e-12
            && std::abs(result.model.wires()[0].radius - 0.03048) < 1.0e-12,
        "GS scales preceding wire coordinates and radius to meters");
    expect(result.model.wires()[1].end.x == 10.0 && result.model.wires()[1].radius == 0.1,
        "GS does not scale geometry cards that follow it");

    const auto feetDocument = necwb::nec::NecParser{}.parse(
        "GW 1 3 0 0 0 10 0 0 .1\nGS 0 0 0.3048\nGE 0\n");
    const auto units = necwb::nec::inspectDeckGeometryUnits(feetDocument);
    expect(units.uniform && units.standardUnit == necwb::model::LengthUnit::Foot
            && units.scaleToMeters == 0.3048,
        "a trailing 0.3048 GS card identifies feet deck geometry");

    const necwb::model::Wire physical{3, {0.0, 0.0, 0.0}, {3.048, 0.0, 0.0}, 5,
        0.03048, 1};
    const auto feetSource = necwb::nec::NecWriter{}.writeWireCard(physical, 0.3048)
        + "\nGS 0 0 0.3048\nGE 0\n";
    const auto roundTrip = necwb::nec::NecModelConverter{}.convert(
        necwb::nec::NecParser{}.parse(feetSource));
    expect(roundTrip.issues.empty()
            && std::abs(roundTrip.model.wires().front().end.x - physical.end.x) < 1.0e-12
            && std::abs(roundTrip.model.wires().front().radius - physical.radius) < 1.0e-12,
        "deck-unit wire writing and GS conversion preserve physical geometry");

    const auto invalid = necwb::nec::NecModelChecker{}.check(necwb::nec::NecParser{}.parse(
        "GW 1 3 0 0 0 1 0 0 .001\nGS 0 0 -1\nGE 0\n"));
    expect(std::ranges::any_of(invalid.diagnostics, [](const auto& diagnostic) {
        return diagnostic.message.find("GS requires") != std::string::npos;
    }), "invalid GS scale factors are diagnosed");
}

void testGeneratedWireGeometryConversion()
{
    const auto document = necwb::nec::NecParser{}.parse(
        "GW 1 4 0 0 0 4 0 0 0\n"
        "GC 0 0 2 0.01 0.02\n"
        "GA 2 4 1 0 90 0.01\n"
        "GH 3 8 0.5 1 0.25 0.25 0.25 0.25 0.01\n"
        "GS 0 0 2\n"
        "GE 0\n");
    const auto result = necwb::nec::NecModelConverter{}.convert(document);
    expect(result.issues.empty() && result.model.wireCount() == 3,
        "GC, GA, and GH produce semantic wire geometry");

    const auto* tapered = result.model.wireByTag(1);
    const auto* arc = result.model.wireByTag(2);
    const auto* helix = result.model.wireByTag(3);
    expect(tapered != nullptr && !tapered->editable && tapered->path.size() == 5
            && std::abs(tapered->radius - 0.02) < 1.0e-12
            && std::abs(tapered->endRadius - 0.04) < 1.0e-12
            && std::abs(tapered->path[1].x - 8.0 / 15.0) < 1.0e-12,
        "GC preserves tapered segment boundaries and endpoint radii through GS scaling");
    expect(arc != nullptr && arc->geometryKind == necwb::model::WireGeometryKind::Arc
            && arc->path.size() == 5 && std::abs(arc->start.x - 2.0) < 1.0e-12
            && std::abs(arc->end.z - 2.0) < 1.0e-12,
        "GA expands into scaled chord points in the XZ plane");
    expect(helix != nullptr && helix->geometryKind == necwb::model::WireGeometryKind::Helix
            && helix->path.size() == 9 && std::abs(helix->start.x - 0.5) < 1.0e-12
            && std::abs(helix->end.z - 2.0) < 1.0e-12,
        "GH expands into a scaled helix polyline");
    const auto helixSegment = necwb::model::wireSegmentCenter(*helix, 2);
    expect(helixSegment && std::abs(helixSegment->z - 0.375) < 1.0e-12,
        "attachments resolve against generated curved-wire segment positions");

    const auto invalid = necwb::nec::NecModelConverter{}.convert(necwb::nec::NecParser{}.parse(
        "GW 1 3 0 0 0 1 0 0 0\nGE 0\n"));
    expect(invalid.model.empty() && !invalid.issues.empty(),
        "a zero-radius GW without a following GC card is rejected");

    const auto spiral = necwb::nec::NecModelConverter{}.convert(necwb::nec::NecParser{}.parse(
        "GH 8 40 0.05 0 0.1 0.1 0.2 0.2 0.001\nGE 0\n"));
    expect(spiral.model.empty() && spiral.issues.empty()
            && spiral.model.unrenderedSegments().size() == 1
            && spiral.model.unrenderedSegments()[0].tag == 8
            && spiral.model.unrenderedSegments()[0].segments == 40,
        "valid flat-spiral GH remains preserved without claiming graphical expansion");
}

void testGeometryTransformConversion()
{
    const auto moved = necwb::nec::NecModelConverter{}.convert(necwb::nec::NecParser{}.parse(
        "GW 5 1 0 2 0 0 2 1 .001\n"
        "GW 1 1 1 0 0 2 0 0 .001\n"
        "GM 10 2 0 0 90 0 1 0 1\n"
        "GE 0\n"));
    expect(moved.issues.empty() && moved.model.wireCount() == 4,
        "GM retains earlier tags and adds the requested successive copies");
    expect(moved.model.wires()[0].tag == 5
            && moved.model.wires()[1].tag == 1
            && moved.model.wires()[2].tag == 11
            && moved.model.wires()[3].tag == 21,
        "GM starts at its selected tag and increments generated tags successively");
    expect(std::abs(moved.model.wires()[2].start.x) < 1.0e-12
            && std::abs(moved.model.wires()[2].start.y - 2.0) < 1.0e-12
            && std::abs(moved.model.wires()[3].start.x + 2.0) < 1.0e-12
            && std::abs(moved.model.wires()[3].start.y - 1.0) < 1.0e-12,
        "GM applies rotation then translation to each preceding generated copy");
    expect(!moved.model.wires()[2].editable
            && moved.model.wires()[2].sourceLine == 3,
        "GM-generated geometry remains read-only and maps to the transform card");

    const auto reflected = necwb::nec::NecModelConverter{}.convert(
        necwb::nec::NecParser{}.parse(
            "GW 1 1 1 1 0 2 1 0 .001\nGX 10 110\nGE 0\n"));
    expect(reflected.issues.empty() && reflected.model.wireCount() == 4,
        "GX expands two selected reflection planes");
    expect(reflected.model.wires()[0].tag == 1
            && reflected.model.wires()[1].tag == 11
            && reflected.model.wires()[2].tag == 21
            && reflected.model.wires()[3].tag == 31,
        "GX doubles the tag increment after each Z-Y-X reflection stage");
    expect(reflected.model.wires()[1].start == necwb::model::Point3D{1.0, -1.0, 0.0}
            && reflected.model.wires()[2].start == necwb::model::Point3D{-1.0, 1.0, 0.0}
            && reflected.model.wires()[3].start == necwb::model::Point3D{-1.0, -1.0, 0.0},
        "GX produces every requested coordinate-plane image");

    const auto rotated = necwb::nec::NecModelConverter{}.convert(
        necwb::nec::NecParser{}.parse(
            "GA 1 2 .5 0 90 .001\nGR 10 4\nGE 0\n"));
    expect(rotated.issues.empty() && rotated.model.wireCount() == 4,
        "GR total copy count includes the original structure");
    expect(rotated.model.wires()[1].tag == 11
            && rotated.model.wires()[2].tag == 21
            && rotated.model.wires()[3].tag == 31
            && rotated.model.wires()[1].path.size() == 3,
        "GR increments tags and preserves generated curved paths");
    expect(std::abs(rotated.model.wires()[1].start.x) < 1.0e-12
            && std::abs(rotated.model.wires()[1].start.y - 0.5) < 1.0e-12,
        "GR rotates generated geometry uniformly around the Z axis");

    const auto invalidReflection = necwb::nec::NecModelConverter{}.convert(
        necwb::nec::NecParser{}.parse(
            "GW 1 1 -1 0 0 1 0 0 .001\nGX 10 100\nGE 0\n"));
    expect(invalidReflection.model.wireCount() == 1
            && invalidReflection.issues.size() == 1,
        "GX diagnoses geometry that crosses a selected symmetry plane");
}

void testSurfacePatchConversion()
{
    const auto result = necwb::nec::NecModelConverter{}.convert(
        necwb::nec::NecParser{}.parse(
            "SP 0 0 0 0 0 90 0 4\n"
            "SP 0 1 0 0 1 2 0 1\n"
            "SC 0 0 2 1 1\n"
            "SP 0 2 0 0 2 2 0 2\n"
            "SC 0 0 1 1 2\n"
            "SP 0 3 0 0 3 2 0 3\n"
            "SC 0 0 2 1 3 0 1 3\n"
            "SM 2 1 0 0 4 2 0 4\n"
            "SC 0 0 2 1 4\n"
            "GS 0 0 2\n"
            "GE 0\n"));
    expect(result.issues.empty() && result.model.surfacePatchCount() == 6,
        "SP/SC shapes and SM grids produce separate semantic surface patches");
    expect(result.model.wireCount() == 0 && !result.model.empty(),
        "a patch-only deck is valid semantic geometry without fake wires");
    const auto patches = result.model.surfacePatches();
    expect(patches[0].kind == necwb::model::SurfacePatchKind::Arbitrary
            && patches[0].corners.size() == 4
            && std::abs(patches[0].corners[0].x + 2.0) < 1.0e-12,
        "arbitrary SP center, normal, and area expand into a renderable square");
    expect(patches[1].kind == necwb::model::SurfacePatchKind::Rectangular
            && patches[1].corners.size() == 4
            && patches[1].corners[3] == necwb::model::Point3D{0.0, 2.0, 2.0},
        "rectangular SP infers its fourth corner and follows GS scaling");
    expect(patches[2].kind == necwb::model::SurfacePatchKind::Triangular
            && patches[2].corners.size() == 3,
        "triangular SP preserves three explicit corners");
    expect(patches[3].kind == necwb::model::SurfacePatchKind::Quadrilateral
            && patches[3].corners.size() == 4,
        "quadrilateral SP preserves all four explicit corners");
    expect(patches[4].kind == necwb::model::SurfacePatchKind::GridCell
            && patches[5].kind == necwb::model::SurfacePatchKind::GridCell
            && patches[4].sourceLine == 8 && patches[5].sourceLine == 8,
        "SM subdivides its surface and retains the parent source line");

    const auto transformed = necwb::nec::NecModelConverter{}.convert(
        necwb::nec::NecParser{}.parse(
            "SP 0 1 1 0 0 2 0 0\nSC 0 0 2 1 0\nGR 0 4\nGE 0\n"));
    expect(transformed.issues.empty() && transformed.model.surfacePatchCount() == 4,
        "GR duplicates surface patches around the Z axis");
    expect(std::abs(transformed.model.surfacePatches()[1].corners[0].x) < 1.0e-12
            && std::abs(transformed.model.surfacePatches()[1].corners[0].y - 1.0) < 1.0e-12,
        "surface patch transformations use the same coordinates as wire transformations");

    const auto invalid = necwb::nec::NecModelConverter{}.convert(
        necwb::nec::NecParser{}.parse("SP 0 3 0 0 0 1 0 0\nGE 0\nSC 0 0 1 1 0 0 1 0\n"));
    expect(invalid.model.empty() && invalid.issues.size() == 2,
        "missing and orphaned SC patch continuations are diagnosed");
}

void testValidModelCheck()
{
    const std::string source =
        "GW 1 21 -5 0 10 5 0 10 .001\n"
        "GE 0\n"
        "EX 0 1 11 0 1 0\n"
        "FR 0 1 0 0 14.175 0\n"
        "EN\n";
    const auto document = necwb::nec::NecParser{}.parse(source);
    const auto result = necwb::nec::NecModelChecker{}.check(document);
    expect(result.errorCount() == 0, "valid model has no errors");
    expect(result.warningCount() == 0, "valid model has no warnings");
    expect(result.model.wireCount() == 1, "model check returns semantic geometry");

    const std::string omittedIncrementSource =
        "GW 1 21 -5 0 10 5 0 10 .001\n"
        "GE 0\n"
        "EX 0 1 11 0 1 0\n"
        "FR 0 1 0 0 14.175\n"
        "EN\n";
    const auto omittedIncrementResolution =
        necwb::nec::NecSymbolResolver{}.resolve(omittedIncrementSource);
    const auto omittedIncrementDocument = necwb::nec::NecParser{}.parse(
        omittedIncrementResolution.resolvedSource);
    const auto omittedIncrementResult =
        necwb::nec::NecModelChecker{}.check(omittedIncrementDocument);
    const auto omittedIncrementSetup =
        necwb::nec::NecSetupConverter{}.convert(omittedIncrementDocument);
    expect(omittedIncrementResult.diagnostics.empty(),
        "single-frequency FR silently accepts an omitted increment");
    expect(omittedIncrementSetup.frequency
            && omittedIncrementSetup.frequency->startMHz == 14.175
            && omittedIncrementSetup.frequency->step == 0.0,
        "omitted single-frequency increment converts to zero");
    expect(omittedIncrementResolution.resolvedSource == omittedIncrementSource,
        "symbol resolution preserves the authored FR line without an increment");
    expect(omittedIncrementResolution.generatedDeck.find("FR 0 1 0 0 14.175 0")
            != std::string::npos,
        "generated solver deck supplies zero for an omitted single-frequency increment");

    const auto commaResolution = necwb::nec::NecSymbolResolver{}.resolve(
        "GW 1,21,0,-10.64,0,0,+10.64,0,.004\nGE 0\n"
        "EX 0,1,11,0,1\nFR 0,0,0,0,7.05\nEN\n");
    expect(commaResolution.ok()
            && necwb::nec::NecModelChecker{}.check(necwb::nec::NecParser{}.parse(
                   commaResolution.resolvedSource)).errorCount() == 0,
        "symbol preprocessing preserves valid comma-delimited NEC fields");

    const auto missingSweepIncrement = necwb::nec::NecModelChecker{}.check(
        necwb::nec::NecParser{}.parse(
            "GW 1 21 -5 0 10 5 0 10 .001\nGE 0\nEX 0 1 11 0 1 0\n"
            "FR 0 2 0 0 14.175\nEN\n"));
    expect(missingSweepIncrement.errorCount() == 1,
        "multi-frequency FR still requires an increment");
}

void testStaticModelAdequacyChecks()
{
    const std::string source =
        "GW 1 2 0 0 0 10 0 0 1\n"
        "GE 0\n"
        "EX 0 1 1 0 1 0\n"
        "FR 0 1 0 0 300 0\n"
        "EN\n";
    const auto result = necwb::nec::NecModelChecker{}.check(
        necwb::nec::NecParser{}.parse(source));
    expect(result.errorCount() == 0, "adequacy findings do not block an otherwise valid model");
    expect(std::ranges::any_of(result.diagnostics, [](const auto& diagnostic) {
        return diagnostic.category == "Model adequacy"
            && diagnostic.message.find("0.1 wavelength") != std::string::npos;
    }), "model adequacy warns about electrically long segments");
    expect(std::ranges::any_of(result.diagnostics, [](const auto& diagnostic) {
        return diagnostic.category == "Model adequacy"
            && diagnostic.message.find("segment-length/diameter") != std::string::npos;
    }), "model adequacy warns about thick-wire segment ratios");
    expect(std::ranges::any_of(result.diagnostics, [](const auto& diagnostic) {
        return diagnostic.category == "Model adequacy"
            && diagnostic.message.find("even segment count") != std::string::npos;
    }), "model adequacy warns when a center feed has no center segment");
}

void testCardValidation()
{
    const std::string source =
        "GW 1 3 0 0 0 1 0 0 .001\n"
        "GE 0\n"
        "EX 0 1 bad 0 1 0\n"
        "FR 0 -1 0 0 -14 0\n"
        "ZZ unsupported\n"
        "EX 0 1 2 0 1 0\n"
        "FR 0 1 0 0 14 0\n"
        "EN\n";
    const auto result = necwb::nec::NecModelChecker{}.check(necwb::nec::NecParser{}.parse(source));
    expect(result.errorCount() == 3, "invalid EX and FR values produce errors");
    expect(result.warningCount() == 1, "unknown card produces a warning");
    expect(result.diagnostics.front().lineNumber == 3, "card diagnostic retains source line");
}

void testSharedTagReferences()
{
    // NEC reads EX/LD/TL tag references as the m-th segment among all wires with that tag,
    // and tag 0 as an absolute segment number.
    const std::string deck =
        "GW 1 11 0 -0.5 0 0 0.5 0 0.003\n"
        "GW 1 11 0.2 0.5 0 0.2 -0.5 0 0.003\n"
        "GW 0 5 0.4 -0.3 0 0.4 0.3 0 0.003\n"
        "GE 0\n";
    const auto check = [&deck](const std::string& cards) {
        return necwb::nec::NecModelChecker{}.check(necwb::nec::NecParser{}.parse(
            deck + cards + "FR 0 1 0 0 146 0\nEN\n"));
    };
    const auto shared = check("EX 0 1 17 0 1 0\nLD 0 1 12 22 50 0 0\nTL 1 6 0 25 50 0\n");
    expect(shared.errorCount() == 0,
        "segments past the first wire of a shared tag are valid references");
    expect(check("EX 0 1 23 0 1 0\n").errorCount() == 1
            && check("EX 0 0 28 0 1 0\n").errorCount() == 1
            && check("TL 1 23 1 1 50 0\n").errorCount() == 1,
        "references past every wire with the tag, or past the structure, are rejected");
    expect(check("EX 0 0 27 0 1 0\n").errorCount() == 0,
        "tag 0 refers to an absolute segment number");

    const auto& model = shared.model;
    const auto reference = necwb::model::referencedSegment(model, 1, 17);
    const auto absolute = necwb::model::referencedSegment(model, 0, 24);
    expect(reference && reference->wire == &model.wires()[1] && reference->segment == 6
            && absolute && absolute->wire == &model.wires()[2] && absolute->segment == 2
            && necwb::model::referencedSegmentCount(model, 1) == 22
            && necwb::model::referencedSegmentCount(model, 0) == 27
            && necwb::model::hasSharedWireTags(model),
        "tag references resolve to the wire NEC uses");
    const auto marker = necwb::model::wireSegmentPosition(model, 1, 17);
    expect(marker && std::abs(marker->x - 0.2) < 1.0e-12 && std::abs(marker->y) < 1.0e-12,
        "a source on the second wire of a shared tag is drawn on that wire");
    necwb::model::AntennaModel separateTags;
    separateTags.addWire({1, {0.0, 0.0, 0.0}, {1.0, 0.0, 0.0}, 3, 0.001, 1});
    separateTags.addWire({2, {0.0, 1.0, 0.0}, {1.0, 1.0, 0.0}, 3, 0.001, 2});
    necwb::model::ModelSetup globalLoad;
    globalLoad.loads.push_back({.wireTag = 0});
    necwb::model::ModelSetup rangedGlobalLoad;
    rangedGlobalLoad.loads.push_back({.wireTag = 0, .firstSegment = 2, .lastSegment = 4});
    expect(!necwb::model::hasCrossWireSegmentReferences(separateTags, globalLoad)
            && necwb::model::hasCrossWireSegmentReferences(separateTags, rangedGlobalLoad)
            && necwb::model::hasCrossWireSegmentReferences(model, {}),
        "segment remapping is refused for shared tags and absolute tag-0 ranges");
    expect(necwb::analysis::prepareSegmentationConvergenceInput(
               deck + "EX 0 1 17 0 1 0\nFR 0 1 0 0 146 0\nEN\n", 146.0, 2.0).error
               .find("share a tag") != std::string::npos,
        "convergence testing refuses decks whose tag references it cannot remap");
}

void testUnrenderedSegmentNumbering()
{
    // NEC numbers a flat spiral's segments even though Workbench does not draw it, so the
    // GW after a 40-segment spiral holds segments 41-43.
    const std::string deck =
        "GH 8 40 0.05 0 0.1 0.1 0.2 0.2 0.001\n"
        "GW 1 3 0 -1 3 0 1 3 0.001\n"
        "GE 0\n";
    const auto check = [&deck](const std::string& cards) {
        return necwb::nec::NecModelChecker{}.check(necwb::nec::NecParser{}.parse(
            deck + cards + "FR 0 1 0 0 146 0\nEN\n"));
    };
    const auto spiralFirst = check("EX 0 0 42 0 1 0\n");
    expect(spiralFirst.errorCount() == 0
            && check("EX 0 8 40 0 1 0\n").errorCount() == 0
            && check("EX 0 0 44 0 1 0\n").errorCount() == 1,
        "absolute and spiral-tag references count the undrawn spiral's segments");
    expect(std::ranges::count_if(spiralFirst.diagnostics, [](const auto& diagnostic) {
        return diagnostic.message.find("Flat-spiral GH") != std::string::npos
            && diagnostic.lineNumber == 1;
    }) == 1, "a flat spiral is flagged as unreliable in many solvers");

    const auto& model = spiralFirst.model;
    const auto marker = necwb::model::wireSegmentPosition(model, 0, 42);
    expect(necwb::model::referencedSegmentCount(model, 0) == 43
            && marker && std::abs(marker->y) < 1.0e-12 && std::abs(marker->z - 3.0) < 1.0e-12
            && !necwb::model::wireSegmentPosition(model, 8, 5)
            && !necwb::model::hasSharedWireTags(model),
        "a tag-0 marker after a spiral lands on the drawn wire, and none is drawn on the spiral");
    const necwb::analysis::WireSegmentIndex index(model);
    const auto located = index.locate(1, 41);
    expect(located && located->wireIndex == 0 && located->segment == 1
            && !index.locate(1, 1) && !index.locate(8, 5),
        "the current index skips the spiral's segments before the first drawn wire");

    // GM and GX copy the spiral along with the wire, so the copies keep NEC's order.
    const auto copied = necwb::nec::NecModelConverter{}.convert(necwb::nec::NecParser{}.parse(
        "GH 8 10 0.05 0 0.1 0.1 0.2 0.2 0.001\n"
        "GW 1 3 1 -1 3 1 1 3 0.001\n"
        "GM 10 1 0 0 0 0 0 1\n"
        "GX 100 100\n"
        "GE 0\n"));
    const auto blocks = copied.model.segmentBlocks();
    const std::array expectedTags{8, 1, 18, 11, 108, 101, 118, 111};
    expect(copied.issues.empty() && copied.model.wireCount() == 4 && blocks.size() == 8
            && std::ranges::equal(blocks, expectedTags, {}, &necwb::model::SegmentBlock::tag)
            && necwb::model::referencedSegmentCount(copied.model, 0) == 52,
        "copied spirals keep their place and tag in NEC's segment order");
    const auto copiedWire = necwb::analysis::WireSegmentIndex(copied.model).locate(111, 51);
    expect(copiedWire && copiedWire->wireIndex == 3 && copiedWire->segment == 2,
        "segments after copied spirals map to the right drawn wire");

    const auto sharedWithSpiral = necwb::nec::NecModelConverter{}.convert(
        necwb::nec::NecParser{}.parse("GH 1 10 0.05 0 0.1 0.1 0.2 0.2 0.001\n"
                                      "GW 1 3 0 -1 3 0 1 3 0.001\nGE 0\n"));
    expect(necwb::model::hasSharedWireTags(sharedWithSpiral.model),
        "a spiral sharing a wire's tag counts as a shared tag");
}

void testGenericKnownCardValidation()
{
    const auto valid = necwb::nec::NecModelChecker{}.check(necwb::nec::NecParser{}.parse(
        "GA 1 9 1 0 180 .001\nGE 0\nPT 0 0 0 0\nEN\n"));
    expect(valid.errorCount() == 0,
        "recognized NEC-2 geometry and control cards accept correctly typed fixed fields");

    const auto invalid = necwb::nec::NecModelChecker{}.check(necwb::nec::NecParser{}.parse(
        "GA 1 9 bad 0 180 .001\nGE 0\nPT bad 0 0 0\nEN\n"));
    expect(invalid.errorCount() == 2,
        "recognized generic cards diagnose integer and floating-point field errors");
}

void testGeometryCardOrdering()
{
    const auto misplaced = necwb::nec::NecModelChecker{}.check(necwb::nec::NecParser{}.parse(
        "GN 2 0 0 0 13 0.005 0 0 0 0\n"
        "EX 0 1 1 0 1 0\n"
        "FR 0 1 0 0 14.175 0\n"
        "GW 1 11 -4.8768 0 6.096 4.8768 0 6.096 0.001\n"
        "XQ 0\nRP 0 37 36 1000 0 0 5 10 0 0\nEN\n"));
    expect(std::ranges::any_of(misplaced.diagnostics, [](const auto& diagnostic) {
        return diagnostic.message.find("GW geometry cards must precede") != std::string::npos;
    }), "geometry checker rejects GW cards after control cards");
    expect(std::ranges::any_of(misplaced.diagnostics, [](const auto& diagnostic) {
        return diagnostic.message.find("before GE") != std::string::npos;
    }), "geometry checker reports a missing GE boundary before control cards");

    const auto missingEnd = necwb::nec::NecModelChecker{}.check(necwb::nec::NecParser{}.parse(
        "GW 1 11 -1 0 0 1 0 0 .001\n"));
    expect(std::ranges::any_of(missingEnd.diagnostics, [](const auto& diagnostic) {
        return diagnostic.message.find("requires a GE card") != std::string::npos;
    }), "geometry checker requires GE after the final GW card");
}

void testDeckStructureValidation()
{
    const auto missingCommentEnd = necwb::nec::NecModelChecker{}.check(
        necwb::nec::NecParser{}.parse(
            "CMPP 3,0,0,0,0\n"
            "GW 1 41 -10 0 0 10 0 0 .001\nGE 0\n"
            "EX 0 1 21 0 1 0\nFR 0 1 0 0 28 0\nEN\n"));
    expect(missingCommentEnd.errorCount() == 1
            && missingCommentEnd.diagnostics.front().message.find("before CE")
                != std::string::npos,
        "a leading CM comment block requires CE before geometry");

    const auto missingEnd = necwb::nec::NecModelChecker{}.check(
        necwb::nec::NecParser{}.parse(
            "GW 1 41 -10 0 0 10 0 0 .001\nGE 0\n"
            "EX 0 1 21 0 1 0\nFR 0 1 0 0 28 0\n"));
    expect(missingEnd.errorCount() == 1
            && missingEnd.diagnostics.front().message.find("final EN")
                != std::string::npos,
        "a complete NEC deck requires an EN end card");

    const auto cardsAfterEnd = necwb::nec::NecModelChecker{}.check(
        necwb::nec::NecParser{}.parse(
            "GW 1 41 -10 0 0 10 0 0 .001\nGE 0\n"
            "EX 0 1 21 0 1 0\nFR 0 1 0 0 28 0\nEN\nPT -1\n"));
    expect(cardsAfterEnd.errorCount() == 1
            && cardsAfterEnd.diagnostics.back().message.find("EN must be the final")
                != std::string::npos,
        "EN must remain the final nonblank deck card");

    const auto corrected = necwb::nec::NecModelChecker{}.check(
        necwb::nec::NecParser{}.parse(
            "CMPP 3,0,0,0,0\nCE\n"
            "GW 1 41 -10 0 0 10 0 0 .001\nGE 0\n"
            "EX 0 1 21 0 1 0\nFR 0 1 0 0 28 0\nEN\n\n"));
    expect(corrected.errorCount() == 0,
        "a CE-terminated comment block and final EN pass structural validation");
}

void testControlCardSequence()
{
    const auto check = [](std::string_view controls) {
        return necwb::nec::NecModelChecker{}.check(necwb::nec::NecParser{}.parse(
            "GW 1 9 0 0 0 0 0 5 .001\nGE 0\n" + std::string{controls} + "EN\n"));
    };
    const auto hasMessage = [](const auto& result, std::string_view text) {
        return std::ranges::any_of(result.diagnostics, [text](const auto& diagnostic) {
            return diagnostic.message.find(text) != std::string::npos;
        });
    };

    const auto patternThenDivider = check(
        "EX 0 1 5 0 1 0\nFR 0 3 0 0 14 0.1\n"
        "RP 0 19 1 1000 0 0 5 0\nXQ 0\n");
    expect(!hasMessage(patternThenDivider, "final frequency only"),
        "blank XQ after RP remains a legal NEC-2 execution-group divider");

    const auto sweepThenPattern = check(
        "EX 0 1 5 0 1 0\nFR 0 3 0 0 14 0.1\n"
        "XQ 0\nRP 0 19 1 1000 0 0 5 0\n");
    expect(hasMessage(sweepThenPattern, "final frequency only"),
        "a later RP without repeated FR reports NEC-2 final-frequency semantics");

    const auto repeatedSweep = check(
        "EX 0 1 5 0 1 0\nFR 0 3 0 0 14 0.1\nXQ 0\n"
        "FR 0 3 0 0 14 0.1\nRP 0 19 1 1000 0 0 5 0\n");
    expect(!hasMessage(repeatedSweep, "final frequency only"),
        "repeating FR starts a new automatic frequency loop");

    const auto missingExcitation = check(
        "FR 0 1 0 0 14 0\nRP 0 19 1 1000 0 0 5 0\nEX 0 1 5 0 1 0\n");
    expect(hasMessage(missingExcitation, "before an EX excitation"),
        "execution requests require the NEC-2 excitation exception to be satisfied");

    const auto unusedGround = check(
        "EX 0 1 5 0 1 0\nFR 0 1 0 0 14 0\nXQ 0\nGN 1\n");
    expect(hasMessage(unusedGround, "after the final execution request"),
        "a parameter change after the final execution request is rejected as unused");

    const auto repeatedExecution = check(
        "EX 0 1 5 0 1 0\nFR 0 1 0 0 14 0\nXQ 0\nGN 1\nXQ 0\n");
    expect(!hasMessage(repeatedExecution, "after the final execution request"),
        "a later execution request consumes changed calculation parameters");

    const auto unusedRadiationGround = check(
        "EX 0 1 5 0 1 0\nFR 0 1 0 0 14 0\nGD 0 0 0 0 13 0.005\nXQ 0\n");
    expect(hasMessage(unusedRadiationGround, "no later RP request"),
        "XQ does not consume GD parameters intended for radiated-field calculations");

    const auto pendingNearField = check(
        "EX 0 1 5 0 1 0\nFR 0 3 0 0 14 0.1\n"
        "NE 0 1 1 1 0 0 1 0 0 0\n");
    expect(hasMessage(pendingNearField, "follow it with XQ or RP"),
        "near-field requests in automatic stepping require a later execution card");

    const auto groupedNearField = check(
        "EX 0 1 5 0 1 0\nFR 0 3 0 0 14 0.1\n"
        "NE 0 1 1 1 0 0 1 0 0 0\nRP 0 19 1 1000 0 0 5 0\n");
    expect(!hasMessage(groupedNearField, "follow it with XQ or RP"),
        "RP executes a preceding near-field request during automatic stepping");
}

void testBackendCompatibilityProfiles()
{
    using necwb::nec::CompatibilityProfile;
    using necwb::nec::DiagnosticSeverity;
    using necwb::nec::ModelCheckOptions;

    expect(necwb::nec::compatibilityProfileForBackend("nec2")
            == CompatibilityProfile::OriginalNec2
            && necwb::nec::compatibilityProfileForBackend("nec2dxs")
                == CompatibilityProfile::FourNec2
            && necwb::nec::compatibilityProfileForBackend("opennec")
                == CompatibilityProfile::OpenNec,
        "solver backends map to their compatibility profiles");

    const auto deck = necwb::nec::NecParser{}.parse(
        "GW 1 9 0 0 0 0 0 5 .001\nGE 0\n"
        "EX 0 1 5 0 1 0\nFR 0 1 0 0 14.2 0\n"
        "LD 6 1 3 3 0.000001 0.00000000001 0\nXQ 0\nEN\n");
    const auto original = necwb::nec::NecModelChecker{}.check(deck,
        ModelCheckOptions{CompatibilityProfile::OriginalNec2});
    const auto fourNec2 = necwb::nec::NecModelChecker{}.check(deck,
        ModelCheckOptions{CompatibilityProfile::FourNec2});
    const auto openNec = necwb::nec::NecModelChecker{}.check(deck,
        ModelCheckOptions{CompatibilityProfile::OpenNec});
    const auto hasMessage = [](const auto& result, std::string_view text) {
        return std::ranges::any_of(result.diagnostics, [text](const auto& diagnostic) {
            return diagnostic.message.find(text) != std::string::npos;
        });
    };
    expect(original.errorCount() == 1
            && hasMessage(original, "Original NEC-2 and NEC2C support LD types 0 through 5"),
        "Original NEC-2 profile rejects the 4nec2 LD6 extension clearly");
    expect(fourNec2.errorCount() == 1
            && hasMessage(fourNec2, "does not yet convert it for direct NEC2dXS execution"),
        "4nec2 profile recognizes LD6 but blocks the unimplemented direct-solver conversion");
    expect(openNec.errorCount() == 0,
        "OpenNEC profile accepts its supported 4nec2 LD6 extension");

    const auto symbolInfo = necwb::nec::NecModelChecker{}.check(deck,
        ModelCheckOptions{CompatibilityProfile::OpenNec, 2});
    expect(symbolInfo.informationCount() == 1
            && std::ranges::any_of(symbolInfo.diagnostics, [](const auto& diagnostic) {
                return diagnostic.severity == DiagnosticSeverity::Information
                    && diagnostic.message.find("2 SY symbols") != std::string::npos;
            }),
        "resolved SY symbols are reported as a non-blocking generated-deck conversion");
}

void testIncompleteModelCheck()
{
    const auto result = necwb::nec::NecModelChecker{}.check(
        necwb::nec::NecParser{}.parse("CM incomplete model\nCE\nEN\n"));
    expect(result.errorCount() == 0,
        "incomplete analysis setup remains editable rather than becoming a syntax error");
    expect(result.warningCount() == 3,
        "missing geometry, frequency, and source produce completeness warnings");
    expect(result.diagnostics[0].message.find("no valid geometry") != std::string::npos,
        "incomplete model warning identifies missing geometry");
    expect(result.diagnostics[1].message.find("no supported FR") != std::string::npos,
        "incomplete setup warning identifies missing frequency");
    expect(result.diagnostics[2].message.find("no supported EX") != std::string::npos,
        "incomplete setup warning identifies missing source");
}

void testOrthographicProjection()
{
    const necwb::model::Point3D point{1.0, 2.0, 3.0};
    expect(necwb::geometry::project(point, necwb::geometry::ProjectionPlane::XY)
            == necwb::geometry::Point2D{1.0, 2.0},
        "XY projection maps X and Y");
    expect(necwb::geometry::project(point, necwb::geometry::ProjectionPlane::XZ)
            == necwb::geometry::Point2D{1.0, 3.0},
        "XZ projection maps X and Z");
    expect(necwb::geometry::project(point, necwb::geometry::ProjectionPlane::YZ)
            == necwb::geometry::Point2D{2.0, 3.0},
        "YZ projection maps Y and Z");
    expect(necwb::geometry::withProjectedCoordinates(point, {8.0, 9.0},
            necwb::geometry::ProjectionPlane::XY) == necwb::model::Point3D{8.0, 9.0, 3.0},
        "XY editing preserves Z");
    expect(necwb::geometry::withProjectedCoordinates(point, {8.0, 9.0},
            necwb::geometry::ProjectionPlane::XZ) == necwb::model::Point3D{8.0, 2.0, 9.0},
        "XZ editing preserves Y");
    expect(necwb::geometry::withProjectedCoordinates(point, {8.0, 9.0},
            necwb::geometry::ProjectionPlane::YZ) == necwb::model::Point3D{1.0, 8.0, 9.0},
        "YZ editing preserves X");
}

void testWireLookupAndWriting()
{
    necwb::model::AntennaModel model;
    model.addWire({7, {-5.0, 0.0, 10.0}, {5.0, 0.0, 10.0}, 21, 0.001, 3});
    auto* wire = model.wireByTag(7);
    expect(wire != nullptr, "wire lookup finds a mutable wire");
    wire->end.z = 12.5;
    expect(model.wireByTag(7)->end.z == 12.5, "mutable wire lookup updates the model");
    expect(necwb::nec::NecWriter{}.writeWireCard(*wire)
            == "GW 7 21 -5 0 10 5 0 12.5 0.001",
        "wire writer generates a parseable GW card");
}

void testProjectionBoundsAndDistance()
{
    necwb::model::AntennaModel model;
    model.addWire({1, {-2.0, 1.0, 0.0}, {4.0, 3.0, 0.0}, 7, 0.001, 1});
    model.addWire({2, {0.0, -5.0, 2.0}, {0.0, 2.0, 4.0}, 5, 0.001, 2});
    const auto bounds = necwb::geometry::projectedBounds(model.wires(), necwb::geometry::ProjectionPlane::XY);
    expect(bounds.has_value(), "non-empty model has projected bounds");
    expect(bounds->minimumHorizontal == -2.0 && bounds->maximumHorizontal == 4.0,
        "projection bounds include horizontal endpoints");
    expect(bounds->minimumVertical == -5.0 && bounds->maximumVertical == 3.0,
        "projection bounds include vertical endpoints");
    const auto xzBounds = necwb::geometry::projectedBounds(model.wires(), necwb::geometry::ProjectionPlane::XZ);
    expect(xzBounds->minimumHorizontal == -2.0 && xzBounds->maximumHorizontal == 4.0
            && xzBounds->minimumVertical == 0.0 && xzBounds->maximumVertical == 4.0,
        "XZ bounds use X and Z coordinates");
    const auto yzBounds = necwb::geometry::projectedBounds(model.wires(), necwb::geometry::ProjectionPlane::YZ);
    {
        using necwb::geometry::ProjectionPlane;
        necwb::model::AntennaModel loop;
        loop.addWire({1, {-1.87, 0.0, -1.87}, {1.87, 0.0, -1.87}, 21, 0.001, 1});
        loop.addWire({2, {1.87, 0.0, -1.87}, {1.87, 0.0, 1.87}, 21, 0.001, 2});
        loop.addWire({3, {1.87, 0.0, 1.87}, {-1.87, 0.0, 1.87}, 21, 0.001, 3});
        necwb::model::AntennaModel yagi;
        yagi.addWire({1, {0.0, -5.0, 10.0}, {0.0, 5.0, 10.0}, 21, 0.001, 1});
        yagi.addWire({2, {1.5, -5.0, 10.0}, {1.5, 5.0, 10.0}, 21, 0.001, 2});
        yagi.addWire({3, {3.0, -5.0, 10.0}, {3.0, 5.0, 10.0}, 21, 0.001, 3});
        necwb::model::AntennaModel vertical;
        vertical.addWire({1, {0.0, 0.0, 0.0}, {0.0, 0.0, 10.0}, 21, 0.001, 1});
        expect(necwb::geometry::widestPlane(loop) == ProjectionPlane::XZ
                && necwb::geometry::widestPlane(yagi) == ProjectionPlane::XY
                && necwb::geometry::widestPlane(vertical) == ProjectionPlane::XZ
                && necwb::geometry::widestPlane(necwb::model::AntennaModel{}) == ProjectionPlane::XY,
            "the widest plane is the one the antenna spreads out most in, ties going to XY then XZ");
    }
    expect(yzBounds->minimumHorizontal == -5.0 && yzBounds->maximumHorizontal == 3.0
            && yzBounds->minimumVertical == 0.0 && yzBounds->maximumVertical == 4.0,
        "YZ bounds use Y and Z coordinates");
    expect(necwb::geometry::distanceToSegment({0.0, 2.0}, {0.0, 0.0}, {4.0, 0.0}) == 2.0,
        "segment distance uses nearest projected point");
    expect(necwb::geometry::distanceToSegment({3.0, 4.0}, {0.0, 0.0}, {0.0, 0.0}) == 5.0,
        "point projection distance handles zero-length projections");
    expect(necwb::geometry::closestSegmentParameter({2.0, 3.0}, {0.0, 0.0}, {4.0, 0.0}) == 0.5,
        "segment parameter locates a projected split point");
    expect(necwb::geometry::closestSegmentParameter({8.0, 0.0}, {0.0, 0.0}, {4.0, 0.0}) == 1.0,
        "segment parameter clamps beyond an endpoint");
}

void testLengthUnitConversions()
{
    using necwb::model::LengthUnit;
    expect(necwb::model::toMeters(100.0, LengthUnit::Centimeter) == 1.0,
        "centimeters convert to meters");
    expect(necwb::model::fromMeters(0.0254, LengthUnit::Inch) == 1.0,
        "meters convert to inches");
    expect(necwb::model::toMeters(1.0, LengthUnit::Foot) == 0.3048,
        "feet convert to meters");
    expect(necwb::model::lengthUnitSymbol(LengthUnit::Millimeter) == "mm",
        "length units provide display symbols");
    expect(necwb::model::niceEngineeringStep(4.2) == 5.0,
        "automatic grids choose a clean five-unit step");
    expect(necwb::model::niceEngineeringStep(5.1) == 10.0,
        "automatic grids advance to the next engineering step");
    expect(necwb::model::nextEngineeringStep(0.5) == 1.0,
        "friendly snap increment advances from one-half to one");
    expect(necwb::model::previousEngineeringStep(0.5) == 0.2,
        "friendly snap decrement moves from one-half to one-fifth");
    expect(necwb::model::previousEngineeringStep(1.0) == 0.5,
        "friendly snap decrement crosses an engineering decade");
    expect(necwb::model::niceEngineeringStep(necwb::model::fromMeters(
               necwb::model::toMeters(1.0, LengthUnit::Foot), LengthUnit::Meter))
            == 0.5,
        "unit-friendly snapping converts one foot to a clean half-meter interval");
}

void testWireGaugeConversions()
{
    expect(necwb::model::isValidAwg(-3) && necwb::model::isValidAwg(40),
        "AWG range includes 4/0 through 40 gauge");
    expect(!necwb::model::isValidAwg(-4) && !necwb::model::isValidAwg(41),
        "AWG range rejects unsupported sizes");
    expect(std::abs(necwb::model::awgDiameterMeters(18) - 0.001023687) < 0.00000001,
        "18 AWG uses the standard nominal diameter");
    expect(necwb::model::awgRadiusMeters(18) == necwb::model::awgDiameterMeters(18) / 2.0,
        "AWG radius is half the nominal diameter");
    expect(necwb::model::awgLabel(-3) == "4/0 AWG" && necwb::model::awgLabel(0) == "1/0 AWG",
        "large AWG sizes use conventional labels");
    expect(necwb::model::matchingAwg(necwb::model::awgRadiusMeters(12)) == 12,
        "standard AWG radii can be recognized for property display");
    expect(!necwb::model::matchingAwg(0.001).has_value(),
        "custom NEC radii remain custom instead of being silently rounded");
}

void testAutoSegmentation()
{
    necwb::model::AntennaModel model;
    model.addWire({1, {0.0, 0.0, -0.5}, {0.0, 0.0, 0.5}, 11, 0.001, 1});
    model.addWire({2, {0.0, 0.0, 0.0}, {1.0, 0.0, 0.0}, 10, 0.001, 2});
    const std::vector<necwb::model::Excitation> excitations{{0, 1, 6, 1.0, 0.0, 3}};
    const auto proposal = necwb::model::proposeSegmentation(model, excitations, 300.0, {20, true});
    expect(proposal.wires.size() == 2, "auto segmentation proposes every wire");
    expect(proposal.wires[0].newSegments == 21,
        "excited wire receives an odd wavelength-based segment count");
    expect(proposal.wires[1].newSegments == 21,
        "one-meter wire at 300 MHz rounds wavelength recommendation upward");
    expect(proposal.remappedExcitations[0].segment == 11,
        "center source remains centered after automatic segmentation");
    const auto evenProposal = necwb::model::proposeSegmentation(model, excitations, 299.792458, {20, false});
    expect(evenProposal.wires[0].newSegments == 20,
        "odd-count preference can be disabled");

    necwb::model::AntennaModel transmissionLineModel;
    transmissionLineModel.addWire(
        {1, {-5.03, 0.0, 7.62}, {5.03, 0.0, 7.62}, 21, 0.001, 1});
    transmissionLineModel.addWire(
        {2, {0.0, 0.0, 100.0}, {0.0, 0.0, 100.001}, 1, 0.000001, 2});
    const std::vector<necwb::model::Excitation> remoteExcitation{
        {0, 2, 1, 1.0, 0.0, 11}};
    const std::vector<necwb::model::LoadDefinition> loads{
        {4, 1, 5, 17, 50.0, 0.0, 0.0, 10}};
    const std::vector<necwb::model::TransmissionLineDefinition> lines{
        {1, 11, 2, 1, 50.0, 5.0, 0.0, 0.0, 0.0, 0.0, 9}};
    const auto attachmentProposal = necwb::model::proposeSegmentation(
        transmissionLineModel, remoteExcitation, 14.25, {20, true}, loads, lines);
    expect(attachmentProposal.wires[0].newSegments == 11,
        "a TL-fed wire keeps an odd center segment during automatic segmentation");
    expect(attachmentProposal.remappedTransmissionLines[0].segment1 == 6
            && attachmentProposal.remappedTransmissionLines[0].segment2 == 1,
        "automatic segmentation remaps both transmission-line endpoints");
    const std::vector<necwb::model::NetworkDefinition> networks{
        {1, 21, 2, 1, 0.01, 0.0, 0.0, 0.0, 1e10, 0.0, 12}};
    const auto networkProposal = necwb::model::proposeSegmentation(transmissionLineModel, {},
        14.25, {20, true}, {}, {}, networks);
    expect(networkProposal.wires[0].newSegments == 11
            && networkProposal.remappedNetworks.size() == 1
            && networkProposal.remappedNetworks[0].segment1 == 11
            && networkProposal.remappedNetworks[0].segment2 == 1
            && networkProposal.remappedNetworks[0].y22Real == 1e10,
        "automatic segmentation remaps both NT ports and keeps NT-fed wires odd");
    expect(attachmentProposal.remappedLoads[0].firstSegment == 3
            && attachmentProposal.remappedLoads[0].lastSegment == 9,
        "automatic segmentation remaps supported load ranges");

    const auto transmissionLineDeck = necwb::nec::NecParser{}.parse(
        "CM 20m dipole at 25 ft\nCE\n"
        "GW 1 21 -5.030 0.000 7.620 5.030 0.000 7.620 0.001\n"
        "GW 2 1 0.000 0.000 100.000 0.000 0.000 100.001 0.000001\n"
        "GE 0\nGN 2 0 0 0 13.000 0.005\nFR 0 26 0 0 14 0.01\n"
        "TL 1 11 2 1 50.000 5 0.000 0.000 0.000 0.000\n"
        "EX 0 2 1 0 1 0\nRP 0 19 37 1000 0.000 0.000 5.000 10.000\nEN\n");
    expect(necwb::nec::NecModelChecker{}.check(transmissionLineDeck).errorCount() == 0,
        "valid EX 0 and TL references pass model checking");
}

void testStructuredModelSetup()
{
    const std::string source =
        "GW 7 21 -5 0 10 5 0 10 .001\n"
        "GE\n"
        "EX 0 7 11 0 0 2\n"
        "FR 0 3 0 0 14 0.25\n"
        "EN\n";
    const auto document = necwb::nec::NecParser{}.parse(source);
    const auto setup = necwb::nec::NecSetupConverter{}.convert(document);
    expect(setup.frequency && setup.frequency->count == 3 && setup.frequency->startMHz == 14.0,
        "structured setup reads the first frequency card");
    expect(setup.excitations.size() == 1 && setup.excitations.front().wireTag == 7,
        "structured setup reads voltage-source wire references");
    expect(std::abs(setup.excitations.front().magnitude - 2.0) < 1.0e-12
            && std::abs(setup.excitations.front().phaseDegrees - 90.0) < 1.0e-12,
        "EX real and imaginary values convert to magnitude and phase");
    const auto model = necwb::nec::NecModelConverter{}.convert(document).model;
    const auto position = necwb::model::excitationPosition(model, setup.excitations.front());
    expect(position && std::abs(position->x) < 1.0e-12,
        "source markers use the center of the referenced segment");
    expect(necwb::nec::NecWriter{}.writeFrequencyCard(*setup.frequency) == "FR 0 3 0 0 14 0.25",
        "frequency definitions write canonical FR cards");
    expect(necwb::nec::NecModelChecker{}.check(document).errorCount() == 0,
        "valid structured setup passes model checking");
    expect(necwb::model::frequencyPointCount(0, 10.0, 20.0, 2.0) == 6,
        "linear sweep count includes both exact endpoints");
    expect(necwb::model::frequencyPointCount(0, 10.0, 20.0, 3.0) == 4,
        "linear sweep count does not exceed the requested end");
    expect(necwb::model::frequencyPointCount(0, 14.0, 14.350, 0.01) == 36,
        "14.000 through 14.350 MHz at 0.010 MHz includes all 36 points");
    expect(necwb::model::frequencyPointCount(1, 1.0, 16.0, 2.0) == 5,
        "multiplicative sweep count spans powers through the endpoint");
    expect(!necwb::model::frequencyPointCount(1, 1.0, 16.0, 1.0),
        "multiplicative sweep requires a multiplier above one");
    expect(necwb::model::frequencyEndMHz({0, 4, 10.0, 3.0, 0}) == 19.0,
        "frequency endpoint is derived from NEC linear count and step");
    expect(necwb::model::frequencyAtIndex({0, 4, 10.0, 3.0, 0}, 0) == 10.0
            && necwb::model::frequencyAtIndex({0, 4, 10.0, 3.0, 0}, 2) == 16.0
            && necwb::model::frequencyAtIndex({1, 5, 1.0, 2.0, 0}, 0) == 1.0
            && necwb::model::frequencyAtIndex({1, 5, 1.0, 2.0, 0}, 3) == 8.0
            && necwb::model::frequencyEndMHz({1, 5, 1.0, 2.0, 0}) == 16.0
            && necwb::model::frequencyEndMHz({1, 1, 7.0, 2.0, 0}) == 7.0,
        "FR points step linearly or multiply, and the end is the last point");

    const auto invalid = necwb::nec::NecParser{}.parse(
        "GW 1 3 0 0 0 1 0 0 .001\nGE 0\nEX 0 2 1 0 1 0\nFR 0 2 0 0 10 0\nEN\n");
    expect(necwb::nec::NecModelChecker{}.check(invalid).errorCount() == 2,
        "invalid source references and zero frequency steps are diagnosed");

    const auto fullWidthFrequency = necwb::nec::NecParser{}.parse(
        "FR 0 101 0 0 3.00000E+00 5.00000E-02 8.00000E+00 0.00000E+00 0.00000E+00 0.00000E+00\n"
        "EN\n");
    const auto fullWidthSetup = necwb::nec::NecSetupConverter{}.convert(fullWidthFrequency);
    expect(necwb::nec::NecModelChecker{}.check(fullWidthFrequency).errorCount() == 0,
        "full-width FR cards accept all six floating-point fields");
    expect(fullWidthSetup.frequency && fullWidthSetup.frequency->count == 101
            && fullWidthSetup.frequency->startMHz == 3.0
            && fullWidthSetup.frequency->step == 0.05,
        "structured setup uses the meaningful FR fields and ignores valid trailing fields");
}

void testGroundSetup()
{
    const auto document = necwb::nec::NecParser{}.parse(
        "GW 1 9 0 0 0 0 0 5 .001\n"
        "GE 1\n"
        "GN 2 0 0 0 13 0.005 0 0 0 0\n"
        "EX 0 1 5 0 1 0\n"
        "EN\n");
    const auto setup = necwb::nec::NecSetupConverter{}.convert(document);
    expect(setup.ground && setup.ground->type == necwb::model::GroundType::SommerfeldNorton,
        "structured setup reads Sommerfeld/Norton ground");
    expect(setup.ground && setup.ground->relativePermittivity == 13.0
            && setup.ground->conductivity == 0.005
            && setup.ground->geometryGroundFlag == 1,
        "ground material and GE connection flag are preserved");
    expect(necwb::nec::NecWriter{}.writeGroundCard(*setup.ground)
            == "GN 2 0 0 0 13 0.005 0 0 0 0",
        "real ground writes a canonical full-width GN card");
    expect(necwb::nec::NecWriter{}.writeGeometryEndCard(-1) == "GE -1",
        "geometry ground handling writes the GE flag");
    expect(necwb::nec::NecModelChecker{}.check(document).errorCount() == 0,
        "valid real-ground setup passes model checking");

    const auto invalid = necwb::nec::NecParser{}.parse(
        "GE 1\nGN 0 0 0 0 -2 -0.01\nEN\n");
    expect(necwb::nec::NecModelChecker{}.check(invalid).errorCount() == 1,
        "invalid real-ground material values are diagnosed");
}

void testAnalysisRequests()
{
    const auto document = necwb::nec::NecParser{}.parse(
        "GW 1 9 0 0 0 0 0 5 .001\n"
        "GE 0\n"
        "EX 0 1 5 0 1 0\n"
        "FR 0 1 0 0 14.2 0\n"
        "XQ 0\n"
        "RP 0 91 1 1000 0 0 1 0 0 0\n"
        "RP 0 1 360 1000 62 0 0 1 0 0\n"
        "Z0 450 0 0 0 0 0 0 0 0 0\n"
        "EN\n");
    const auto setup = necwb::nec::NecSetupConverter{}.convert(document);
    expect(setup.executionRequest && setup.executionRequest->option == 0,
        "structured setup reads XQ execution requests");
    expect(setup.radiationPatterns.size() == 2
            && setup.radiationPatterns[0].thetaCount == 91
            && setup.radiationPatterns[0].phiCount == 1
            && setup.radiationPatterns[0].thetaStep == 1.0
            && setup.radiationPatterns[1].thetaStart == 62.0
            && setup.radiationPatterns[1].phiCount == 360,
        "structured setup retains every RP request");
    expect(setup.referenceImpedance && setup.referenceImpedance->ohms == 450.0
            && necwb::model::referenceImpedanceOhms(setup) == 450.0,
        "structured setup reads xnec2c reference impedance metadata");
    expect(necwb::nec::NecWriter{}.writeExecutionCard(*setup.executionRequest) == "XQ 0",
        "execution requests write canonical XQ cards");
    expect(necwb::nec::NecWriter{}.writeRadiationPatternCard(setup.radiationPatterns[0])
            == "RP 0 91 1 1000 0 0 1 0 0 0",
        "radiation requests write canonical RP cards");
    expect(necwb::nec::NecModelChecker{}.check(document).errorCount() == 0,
        "valid XQ and RP requests pass model checking");

    const auto shortPattern = necwb::nec::NecParser{}.parse(
        "GW 1 9 0 0 0 0 0 5 .001\nGE 0\n"
        "EX 0 1 5 0 1 0\nFR 0 1 0 0 14.2 0\n"
        "RP 0 181 361 1000 0.000 0.000 1.000 1.000\nEN\n");
    const auto shortSetup = necwb::nec::NecSetupConverter{}.convert(shortPattern);
    expect(necwb::nec::NecModelChecker{}.check(shortPattern).errorCount() == 0
            && shortSetup.radiationPatterns.size() == 1
            && shortSetup.radiationPatterns[0].thetaCount == 181
            && shortSetup.radiationPatterns[0].phiCount == 361,
        "RP accepts omitted optional distance and normalization fields");

    const auto invalid = necwb::nec::NecParser{}.parse(
        "GW 1 9 0 0 0 0 0 5 .001\nGE 0\n"
        "EX 0 1 5 0 1 0\nFR 0 1 0 0 14.2 0\n"
        "RP 0 0 2 1000 0 0 1 0 0 0\nXQ bad\nZO -50\nEN\n");
    expect(necwb::nec::NecModelChecker{}.check(invalid).errorCount() == 4,
        "invalid RP counts, XQ options, and reference impedance are diagnosed");
}

void testLoadsAndTransmissionLines()
{
    const auto document = necwb::nec::NecParser{}.parse(
        "GW 1 9 0 0 0 0 0 1 .001\nGW 2 9 1 0 0 1 0 1 .001\nGE 0\n"
        "LD 4 1 3 5 50 12 0\nTL 1 5 2 5 50 .25 0 0 0 0\n"
        "EX 0 1 5 0 1 0\nFR 0 1 0 0 14 0\nEN\n");
    const auto setup = necwb::nec::NecSetupConverter{}.convert(document);
    expect(setup.loads.size() == 1 && setup.loads[0].type == 4
            && setup.loads[0].firstSegment == 3 && setup.loads[0].value2 == 12.0,
        "structured setup reads LD cards");
    expect(setup.transmissionLines.size() == 1
            && setup.transmissionLines[0].wireTag2 == 2
            && setup.transmissionLines[0].characteristicImpedance == 50.0,
        "structured setup reads TL cards");
    expect(necwb::nec::NecWriter{}.writeLoadCard(setup.loads[0]) == "LD 4 1 3 5 50 12 0",
        "load definitions write canonical LD cards");
    expect(necwb::nec::NecWriter{}.writeTransmissionLineCard(setup.transmissionLines[0])
            == "TL 1 5 2 5 50 0.25 0 0 0 0",
        "transmission line definitions write canonical TL cards");
    expect(necwb::nec::NecModelChecker{}.check(document).errorCount() == 0,
        "valid LD and TL cards pass model checking");
    const auto model = necwb::nec::NecModelConverter{}.convert(document).model;
    const auto loadPosition = necwb::model::loadPosition(model, setup.loads[0]);
    const auto lineEndpoint = necwb::model::wireSegmentPosition(model, 2, 5);
    expect(loadPosition && std::abs(loadPosition->z - 3.5 / 9.0) < 1.0e-12,
        "load markers use the center of their segment range");
    expect(lineEndpoint && lineEndpoint->x == 1.0
            && std::abs(lineEndpoint->z - 0.5) < 1.0e-12,
        "transmission-line endpoints use segment centers");
    const auto invalidLine = necwb::nec::NecParser{}.parse(
        "GW 1 9 0 0 0 0 0 1 .001\nGE 0\nTL 1 1 1 9 0 0 0 0 0 0\nEN\n");
    expect(necwb::nec::NecModelChecker{}.check(invalidLine).errorCount() == 1,
        "zero-impedance transmission lines are rejected");

    const auto omittedTrailingValues = necwb::nec::NecParser{}.parse(
        "GW 1 9 0 0 0 0 0 1\nGC 0 0 1 .001 .001\n"
        "GW 2 9 1 0 0 1 0 1 .001\nGE 0\n"
        "LD 5 0 0 0 3.72e7\nTL 1 5 2 5 50\n"
        "EX 0 1 5 0 1\nFR 0 1 0 0 14\nEN\n");
    const auto omittedSetup = necwb::nec::NecSetupConverter{}.convert(omittedTrailingValues);
    const auto omittedModel = necwb::nec::NecModelConverter{}.convert(omittedTrailingValues);
    expect(necwb::nec::NecModelChecker{}.check(omittedTrailingValues).errorCount() == 0,
        "valid omitted trailing zero fields pass model checking");
    expect(omittedModel.issues.empty() && omittedModel.model.wireCount() == 2,
        "GW may omit its radius when a following GC supplies taper radii");
    expect(omittedSetup.excitations.size() == 1
            && omittedSetup.excitations[0].phaseDegrees == 0.0
            && omittedSetup.loads.size() == 1
            && omittedSetup.loads[0].wireTag == 0
            && omittedSetup.loads[0].value2 == 0.0
            && omittedSetup.loads[0].value3 == 0.0
            && omittedSetup.transmissionLines.size() == 1
            && omittedSetup.transmissionLines[0].lengthMeters == 0.0
            && omittedSetup.transmissionLines[0].shuntReal1 == 0.0
            && omittedSetup.transmissionLines[0].shuntImaginary2 == 0.0,
        "omitted EX, LD, and TL trailing fields convert to zero defaults");
}

void testSolverCommand()
{
    expect(necwb::analysis::isBackendRunnable("nec2"),
        "nec2 has a process adapter");
    expect(necwb::analysis::isBackendRunnable("opennec")
            && necwb::analysis::isBackendRunnable("nec2dxs")
            && !necwb::analysis::isBackendRunnable("unknown"),
        "OpenNEC and NEC2dXS have explicit process adapters");
    const auto command = necwb::analysis::buildSolverCommand(
        "nec2", "/usr/bin/nec2c", "model.nec", "model.out");
    expect(command.executable == "/usr/bin/nec2c",
        "solver command retains the configured executable");
    expect(command.arguments.size() == 2
            && command.arguments[0] == "-imodel.nec"
            && command.arguments[1] == "-omodel.out",
        "nec2c command uses short working-directory-relative arguments");
    expect(command.standardInput.empty(),
        "nec2c does not require redirected filename input");

    const auto openNec = necwb::analysis::buildSolverCommand(
        "opennec", "onec.exe", "model.nec", "model.out");
    expect(openNec.arguments == std::vector<std::string>(
                {"-f", "original", "-o", "model.out", "model.nec"})
            && openNec.standardInput.empty(),
        "OpenNEC requests original-format output with positional input");

    const auto nec2dXs = necwb::analysis::buildSolverCommand(
        "nec2dxs", "Nec2dXS1k5.exe", "model.nec", "model.out");
    expect(nec2dXs.arguments.empty()
            && nec2dXs.standardInput == "model.nec\nmodel.out\n",
        "NEC2dXS receives input and output filenames through standard input");
    expect(necwb::analysis::solverSegmentCapacity(
               "nec2dxs", "C:/4nec2/exe/Nec2dXS1k5.exe") == 1500
            && necwb::analysis::solverSegmentCapacity(
                   "nec2dxs", "C:/4nec2/exe/Nec2dXS11k.exe") == 11000
            && !necwb::analysis::solverSegmentCapacity(
                   "nec2dxs", "C:/custom/renamed-engine.exe")
            && !necwb::analysis::solverSegmentCapacity(
                   "opennec", "C:/4nec2/exe/Nec2dXS1k5.exe"),
        "NEC2dXS capacity is inferred only from recognized backend executable names");
}

void testRadiationSweepSolverInput()
{
    const auto normalizedWithoutCe = necwb::analysis::normalizeSolverDeck(
        "CM opening note\nGW 1 1 0 0 0 1 0 0 .001\nCM inline note\nGE 0\nEN\n");
    expect(normalizedWithoutCe.find("CM opening note") != std::string::npos
            && normalizedWithoutCe.find("CM inline note") == std::string::npos,
        "solver normalization recognizes inline comments even without an explicit CE card");
    const auto withoutZ0 = necwb::analysis::solverDeckIdentity(
        "CM note\nCE\nGW 1 1 0 0 0 1 0 0 .001\nGE 0\nEX 0 1 1 0 1 0\nEN\n");
    expect(withoutZ0 == necwb::analysis::solverDeckIdentity(
                "CM note\nCE\nGW 1 1 0 0 0 1 0 0 .001\nGE 0\nZ0 200\nEX 0 1 1 0 1 0\nEN\n")
            && withoutZ0 == necwb::analysis::solverDeckIdentity(
                "CM note\nCE\nGW 1 1 0 0 0 1 0 0 .001\nGE 0\nEX 0 1 1 0 1 0\nZ0 75\nEN\n")
            && withoutZ0 != necwb::analysis::solverDeckIdentity(
                "CM note\nCE\nGW 1 1 0 0 0 2 0 0 .001\nGE 0\nEX 0 1 1 0 1 0\nEN\n"),
        "solver deck identity ignores adding, moving or changing a Z0 card");
    const std::string source =
        "CM sweep\nCE\nCM inline geometry note\nGW 1 11 0 0 0 1 0 0 .001\nGE 0\n"
        "EX 0 1 6 0 1 0\nFR 0 3 0 0 14 0.25\nGN 2 0 0 0 13 .005\nXQ 0\n"
        "RP 0 19 12 1000 0 0 10 30 0 0\n"
        "RP 0 1 360 1000 62 0 0 1 0 0\nZ0 450\nEN\n";
    const auto document = necwb::nec::NecParser{}.parse(source);
    const auto setup = necwb::nec::NecSetupConverter{}.convert(document);
    const auto countOccurrences = [](const std::string& text, std::string_view value) {
        auto count = 0;
        auto position = std::size_t{};
        while ((position = text.find(value, position)) != std::string::npos) {
            ++count;
            position += value.size();
        }
        return count;
    };
    const auto prepared = necwb::analysis::prepareSolverInput(source, setup);
    expect(prepared.find("CM sweep") != std::string::npos
            && prepared.find("CM inline geometry note") == std::string::npos
            && prepared.find("Z0 450") == std::string::npos,
        "solver input retains opening comments and omits inline comments and xnec2c metadata");
    expect(prepared.find("GN 2 0 0 0 13 .005\nFR 0 3 0 0 14 0.25\nXQ 0") != std::string::npos,
        "center-only radiation retains the fast native impedance sweep");
    expect(countOccurrences(prepared, "RP 0 19 12 1000") == 1
            && countOccurrences(prepared, "RP 0 1 360 1000") == 1
            && prepared.find("FR 0 1 0 0 14.25 0\nRP") != std::string::npos,
        "center-only radiation retains all RP requests at the sweep midpoint");

    const auto representative = necwb::analysis::prepareSolverInput(source, setup,
        necwb::analysis::RadiationSweepMode::RepresentativeFrequencies);
    expect(countOccurrences(representative, "RP 0 19 12 1000") == 3
            && countOccurrences(representative, "RP 0 1 360 1000") == 3
            && representative.find("FR 0 1 0 0 14 0\nRP") != std::string::npos
            && representative.find("FR 0 1 0 0 14.25 0\nRP") != std::string::npos
            && representative.find("FR 0 1 0 0 14.5 0\nRP") != std::string::npos,
        "representative radiation requests start, center, and end patterns");

    const necwb::analysis::FrequencyPlan selectedPatternFrequencies{
        necwb::analysis::FrequencyPlanMode::Explicit, {14.1, 14.4}, {}};
    const auto selectedPatterns = necwb::analysis::prepareSolverInput(
        source, setup, selectedPatternFrequencies);
    expect(countOccurrences(selectedPatterns, "FR 0 3 0 0 14 0.25") == 1
            && countOccurrences(selectedPatterns, "RP 0 19 12 1000") == 2
            && countOccurrences(selectedPatterns, "RP 0 1 360 1000") == 2
            && selectedPatterns.find("FR 0 1 0 0 14.1 0\nRP") != std::string::npos
            && selectedPatterns.find("FR 0 1 0 0 14.4 0\nRP") != std::string::npos,
        "selected pattern frequencies retain impedance sweep and repeat every RP request");

    const necwb::analysis::FrequencyPlan continuousPatternFrequencies{
        necwb::analysis::FrequencyPlanMode::Explicit, {}, {{14.0, 14.1, 0.05}}};
    const auto continuousPatterns = necwb::analysis::prepareSolverInput(
        source, setup, continuousPatternFrequencies);
    expect(countOccurrences(continuousPatterns, "RP 0 19 12 1000") == 3
            && continuousPatterns.find("FR 0 1 0 0 14.05 0\nRP") != std::string::npos,
        "continuous pattern frequency range expands through the shared frequency plan");

    const std::string sourceWithoutExecution =
        "CM sweep\nCE\nGW 1 11 0 0 0 1 0 0 .001\nGE 0\n"
        "EX 0 1 6 0 1 0\nFR 0 36 0 0 14 0.01\nGN 2 0 0 0 13 .005\n"
        "RP 0 19 12 1000 0 0 10 30 0 0\nEN\n";
    const auto setupWithoutExecution = necwb::nec::NecSetupConverter{}.convert(
        necwb::nec::NecParser{}.parse(sourceWithoutExecution));
    const auto representativeWithoutExecution = necwb::analysis::prepareSolverInput(
        sourceWithoutExecution, setupWithoutExecution,
        necwb::analysis::RadiationSweepMode::RepresentativeFrequencies);
    expect(representativeWithoutExecution.find("FR 0 36 0 0 14 0.01\nXQ 0")
                != std::string::npos
            && countOccurrences(representativeWithoutExecution, "RP 0 19 12 1000") == 3,
        "representative radiation preserves the complete impedance sweep without an authored XQ");

    const auto everyFrequency = necwb::analysis::prepareSolverInput(source, setup,
        necwb::analysis::RadiationSweepMode::EveryFrequency);
    expect(countOccurrences(everyFrequency, "FR 0 3 0 0 14 0.25") == 1
            && countOccurrences(everyFrequency, "XQ 0") == 1
            && countOccurrences(everyFrequency, "RP 0 19 12 1000") == 1
            && countOccurrences(everyFrequency, "RP 0 1 360 1000") == 1,
        "every-frequency radiation preserves the compact native NEC sweep");

    const std::string logarithmicSource =
        "GW 1 11 0 0 0 1 0 0 .001\nGE 0\nEX 0 1 6 0 1 0\n"
        "FR 1 3 0 0 10 2\nRP 0 19 12 1000 0 0 10 30 0 0\nEN\n";
    const auto logarithmicSetup = necwb::nec::NecSetupConverter{}.convert(
        necwb::nec::NecParser{}.parse(logarithmicSource));
    const auto logarithmicPrepared = necwb::analysis::prepareSolverInput(
        logarithmicSource, logarithmicSetup,
        necwb::analysis::RadiationSweepMode::EveryFrequency);
    expect(countOccurrences(logarithmicPrepared, "FR 1 3 0 0 10 2") == 1
            && countOccurrences(logarithmicPrepared, "RP 0 19 12 1000") == 1,
        "every-frequency multiplicative radiation also remains a native sweep");

    const std::string xnecSweep =
        "CM xnec2c sweep\nCE\nGW 1 11 0 0 0 0 0 12 1.25000E-03\nGE 1\n"
        "EX 0 1 1 0 1.00000E+00 0\nFR 0 55 0 0 3.00000E+00 5.00000E-01\n"
        "RP 0 19 37 1000 0 0 5 10 0 0\nGN 0 16 0 0 1.20000E+01 5.00000E-02 20 0.005\n"
        "ZO 450 0 0 0 0 0 0 0 0 0\nEN 0 0 0 0 0 0 0 0 0 0\n";
    const auto xnecSetup = necwb::nec::NecSetupConverter{}.convert(
        necwb::nec::NecParser{}.parse(xnecSweep));
    const auto xnecPrepared = necwb::analysis::prepareSolverInput(
        xnecSweep, xnecSetup, necwb::analysis::RadiationSweepMode::EveryFrequency);
    expect(countOccurrences(xnecPrepared, "FR 0 55") == 1
            && countOccurrences(xnecPrepared, "RP 0 19 37") == 1
            && xnecPrepared.find("ZO 450") == std::string::npos
            && xnecPrepared.find("RP 0 19 37") < xnecPrepared.find("GN 0 16"),
        "solver normalization keeps card order, compact FR sweep, and strips legacy ZO metadata");

    const std::string singleFrequencySource =
        "CM single\nCE\nCM inline note\nGW 1 11 0 0 0 1 0 0 .001\nGE 0\n"
        "EX 0 1 6 0 1 0\nFR 0 1 0 0 14 0\nEN\n";
    const auto singleFrequencySetup = necwb::nec::NecSetupConverter{}.convert(
        necwb::nec::NecParser{}.parse(singleFrequencySource));
    const auto singleFrequencyPrepared = necwb::analysis::prepareSolverInput(
        singleFrequencySource, singleFrequencySetup);
    expect(singleFrequencyPrepared.find("CM inline note") == std::string::npos
            && singleFrequencyPrepared.find("GW 1 11") != std::string::npos,
        "single-frequency solver input also omits inline comments after CE");
}

// Outputs in tests/data/output-parser, from both bundled engines.
auto parsedFixture(const std::string& name) -> necwb::analysis::AnalysisResult
{
    std::ifstream file(NECWB_SOURCE_DIR "/tests/data/output-parser/" + name, std::ios::binary);
    const std::string output{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
    expect(!output.empty(), "output-parser fixture is readable");
    return necwb::analysis::NecOutputParser{}.parse(output);
}

// The shared solve step: each workflow's need, an empty report, and the last solve only.
void testSolveOutcome()
{
    using necwb::analysis::evaluateSolveOutput;
    using necwb::analysis::SolveNeed;
    using necwb::analysis::SolveOutcomeStatus;
    const std::string feedpoints =
        " FREQUENCY : 7.0000E+00 MHz\n"
        " ANTENNA INPUT PARAMETERS\n"
        " 1 11 1.0E+00 0.0E+00 1.0E-02 0.0E+00 5.0E+01 0.0E+00 0 0 5.0E-03\n"
        " FREQUENCY : 1.4000E+01 MHz\n"
        " ANTENNA INPUT PARAMETERS\n"
        " 1 11 1.0E+00 0.0E+00 1.0E-02 0.0E+00 7.5E+01 1.5E+01 0 0 5.0E-03\n";
    const std::string currentsOnly =
        " FREQUENCY : 1.4000E+01 MHz\n"
        " CURRENTS AND LOCATION\n"
        " 1 1 0 0 -0.1 0.05 1.0E-02 -2.0E-03 1.0198E-02 -11.31\n";
    // An isotropic full sphere at 14 MHz, with no AVERAGE POWER GAIN line.
    std::string sphere = " FREQUENCY : 1.4000E+01 MHz\n RADIATION PATTERNS\n";
    for (const auto* theta : {"0", "90", "180"}) {
        for (const auto* phi : {"0", "180", "360"})
            sphere += std::string(" ") + theta + " " + phi + " 0 -999.99 0 0 0 LINEAR\n";
    }
    const std::string onePoint =
        " FREQUENCY : 1.4000E+01 MHz\n RADIATION PATTERNS\n 90 0 2.15 -999.99 2.15 0 0 LINEAR\n";

    const auto empty = evaluateSolveOutput("", {.need = SolveNeed::Report});
    expect(empty.status == SolveOutcomeStatus::EmptyReport && !empty.met(),
        "an empty report never meets a need, even Report");
    expect(evaluateSolveOutput(currentsOnly, {.need = SolveNeed::Report}).met()
            && evaluateSolveOutput(" nothing to read\n", {.need = SolveNeed::Report}).met(),
        "Report takes any report and leaves judging it to the workflow");

    expect(evaluateSolveOutput(currentsOnly, {.need = SolveNeed::UsableResults}).met()
            && evaluateSolveOutput(" nothing to read\n", {.need = SolveNeed::UsableResults}).status
                == SolveOutcomeStatus::Missing,
        "UsableResults takes currents alone and refuses a report with no tables");
    expect(evaluateSolveOutput(feedpoints, {.need = SolveNeed::FeedpointsOrRadiation}).met()
            && evaluateSolveOutput(onePoint, {.need = SolveNeed::FeedpointsOrRadiation}).met()
            && !evaluateSolveOutput(currentsOnly, {.need = SolveNeed::FeedpointsOrRadiation}).met(),
        "a baseline needs feedpoints or radiation; currents alone do not count");

    const auto peak = evaluateSolveOutput(sphere,
        {.need = SolveNeed::RadiationPeak, .frequencyMHz = 14.0});
    expect(peak.met() && peak.peak && peak.peak->sampleCount == 9
            && peak.peak->frequencyMHz == 14.0,
        "a sampled peak needs a pattern with more than one sample");
    const auto lonePeak = evaluateSolveOutput(onePoint,
        {.need = SolveNeed::RadiationPeak, .frequencyMHz = 14.0});
    expect(!lonePeak.met() && !lonePeak.peak, "a single radiation sample is not a sampled peak");

    const auto reported = evaluateSolveOutput(feedpoints
            + " AVERAGE POWER GAIN: 9.97119E-01 - SOLID ANGLE USED IN AVERAGING: (+4.0000)*PI "
              "STERADIANS\n",
        {.need = SolveNeed::AverageGain});
    expect(reported.met() && !reported.averageGainIntegrated
            && std::abs(*reported.result.averagePowerGain - 0.997119) < 1.0e-9,
        "a reported average gain is used as reported");
    const auto integrated = evaluateSolveOutput(sphere, {.need = SolveNeed::AverageGain,
        .environment = necwb::analysis::AverageGainEnvironment::FreeSpace});
    expect(integrated.met() && integrated.averageGainIntegrated
            && std::abs(*integrated.result.averagePowerGain - 1.0) < 1.0e-12
            && std::abs(*integrated.result.averagingSolidAnglePi - 4.0) < 1.0e-12,
        "an average gain the solver did not report is integrated from the pattern");
    expect(!evaluateSolveOutput(feedpoints, {.need = SolveNeed::AverageGain}).met(),
        "no average gain and no pattern to integrate fails the AGT");

    const auto nearest = evaluateSolveOutput(feedpoints,
        {.need = SolveNeed::Feedpoint, .frequencyMHz = 13.0});
    expect(nearest.met() && nearest.feedpoint && nearest.feedpoint->frequencyMHz == 14.0,
        "Feedpoint answers with the feedpoint nearest the frequency");
    expect(!evaluateSolveOutput(onePoint, {.need = SolveNeed::Feedpoint}).met(),
        "Feedpoint needs a feedpoint");

    std::ifstream file(NECWB_SOURCE_DIR "/tests/data/output-parser/repeated-frequency-load.nec2c.out",
        std::ios::binary);
    const std::string repeated{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
    const auto all = evaluateSolveOutput(repeated, {.need = SolveNeed::Feedpoint});
    const auto last = evaluateSolveOutput(repeated,
        {.need = SolveNeed::Feedpoint, .lastSolveOnly = true});
    expect(all.result.feedpoints.size() == 3 && last.result.feedpoints.size() == 1
            && last.feedpoint && std::abs(last.feedpoint->impedance.real() - 80.50) < 0.01,
        "lastSolveOnly keeps only the deck's last solve");
}

void testMultiSolveDeckCheck()
{
    using necwb::analysis::changesModelBetweenSolves;
    const std::string geometry = "CM t\nCE\nGW 1 11 0 0 0 1 0 0 .001\nGE 0\n";
    expect(!changesModelBetweenSolves(geometry + "GN 1\nEX 0 1 6 0 1 0\nFR 0 3 0 0 14 1\nXQ\nEN\n")
            && !changesModelBetweenSolves(geometry + "FR 0 1 0 0 14 0\nEX 0 1 6 0 1 0\n"
                "TL 1 1 1 2 50 1\nGN 1\nRP 0 1 1 1000 90 0 0 0\nXQ\nEN\n")
            && !changesModelBetweenSolves(geometry + "EX 0 1 6 0 1 0\nFR 0 1 0 0 14 0\n"
                "RP 0 1 1 1000 90 0 0 0\nGN 1\nEN\n"),
        "a deck changing the model only before its first solve, or after its last, solves one "
        "configuration");
    expect(!changesModelBetweenSolves(geometry + "EX 0 1 6 0 1 0\nFR 0 1 0 0 14 0\n"
               "RP 0 1 1 1000 90 0 0 0\nPT 0 0 0 0\nRP 0 1 1 1000 80 0 0 0\n"
               "FR 0 1 0 0 14.1 0\nRP 0 1 1 1000 90 0 0 0\nXQ\nEN\n"),
        "repeated RP, PT and FR requests do not change the model");
    expect(changesModelBetweenSolves(geometry + "EX 0 1 6 0 1 0\nFR 0 1 0 0 14 0\nXQ\n"
               "LD 4 1 6 6 50 0\nFR 0 1 0 0 14 0\nXQ\nEN\n")
            && changesModelBetweenSolves(geometry + "EX 0 1 6 0 1 0\nFR 0 1 0 0 14 0\n"
                "RP 0 1 1 1000 90 0 0 0\nex 0 1 5 0 1 0\nRP 0 1 1 1000 90 0 0 0\nEN\n"),
        "FR/XQ/LD/FR/XQ and an EX changed between solves are flagged");
    expect(necwb::analysis::isModelChangingCard("NX") && !necwb::analysis::isModelChangingCard("PT")
            && !necwb::analysis::isModelChangingCard("FR"),
        "the model-changing card list is shared");

    // A pattern plan cannot keep the solves apart: the deck runs as written.
    const auto multiSolve = geometry + "EX 0 1 6 0 1 0\nFR 0 3 0 0 14 0.25\nRP 0 1 1 1000 90 0 0 0\n"
        "LD 4 1 6 6 50 0\nFR 0 3 0 0 14 0.25\nRP 0 1 1 1000 90 0 0 0\nEN\n";
    const auto setup = necwb::nec::NecSetupConverter{}.convert(
        necwb::nec::NecParser{}.parse(multiSolve));
    const necwb::analysis::FrequencyPlan single{
        necwb::analysis::FrequencyPlanMode::Explicit, {14.25}, {}};
    expect(necwb::analysis::prepareSolverInput(multiSolve, setup, single)
            == necwb::analysis::normalizeSolverDeck(multiSolve),
        "a pattern-frequency plan on a multi-solve deck runs the deck as written");
}

// Issue #27: an FR between two LD, EX or NT/TL groups makes the solver drop the first group;
// a workflow that removes the FR would solve both.
void testRequestRewriteCheck()
{
    using necwb::analysis::checkRequestRewrite;
    using necwb::analysis::groupJoinedByRemovingRequests;
    using necwb::analysis::RequestRewriteBlock;
    const std::string geometry = "CM t\nCE\nGW 1 11 0 0 0 1 0 0 .001\nGE 0\n";
    const auto splitLoads = geometry + "EX 0 1 6 0 1 0\nLD 4 1 3 3 50 0\nFR 0 1 0 0 14 0\n"
        "LD 4 1 9 9 25 0\nXQ\nEN\n";
    expect(groupJoinedByRemovingRequests(splitLoads) == "LD"
            && groupJoinedByRemovingRequests(geometry + "EX 0 1 3 0 1 0\nFR 0 1 0 0 14 0\n"
                "EX 0 1 9 0 1 0\nXQ\nEN\n") == "EX"
            && groupJoinedByRemovingRequests(geometry + "EX 0 1 6 0 1 0\nTL 1 1 1 2 50 1\n"
                "FR 0 1 0 0 14 0\nNT 1 1 1 3 0 0.02 0 0 0 0.02\nXQ\nEN\n") == "NT/TL"
            && groupJoinedByRemovingRequests(geometry + "EX 0 1 6 0 1 0\nLD 4 1 3 3 50 0\n"
                "FR 0 1 0 0 14 0\n\nCM between\nLD 4 1 9 9 25 0\nXQ\nEN\n") == "LD",
        "an FR between two groups of LD, EX or NT/TL cards is found");
    const auto check = checkRequestRewrite(splitLoads);
    expect(check.block == RequestRewriteBlock::JoinsCardGroup && check.group == "LD",
        "the request-rewrite check names the group an FR separates");
    expect(groupJoinedByRemovingRequests(geometry + "EX 0 1 6 0 1 0\nLD 4 1 3 3 50 0\n"
               "LD 4 1 9 9 25 0\nFR 0 1 0 0 14 0\nXQ\nEN\n").empty()
            && groupJoinedByRemovingRequests(geometry + "FR 0 1 0 0 14 0\nEX 0 1 6 0 1 0\n"
                "LD 4 1 3 3 50 0\nLD 4 1 9 9 25 0\nXQ\nEN\n").empty()
            && groupJoinedByRemovingRequests(geometry + "LD 4 1 3 3 50 0\nFR 0 1 0 0 14 0\n"
                "EX 0 1 6 0 1 0\nXQ\nEN\n").empty()
            && checkRequestRewrite(geometry + "EX 0 1 6 0 1 0\nFR 0 1 0 0 14 0\nXQ\nEN\n").block
                == RequestRewriteBlock::None,
        "one group, groups of different cards, and an FR outside a group are fine");
    const auto groundBetween = geometry + "EX 0 1 6 0 1 0\nLD 4 1 3 3 50 0\nGN 1\n"
        "FR 0 1 0 0 14 0\nLD 4 1 9 9 25 0\nXQ\nEN\n";
    expect(groupJoinedByRemovingRequests(groundBetween).empty()
            && groupJoinedByRemovingRequests(groundBetween, true) == "LD",
        "a GN between two groups joins them only for a workflow that replaces the ground");
    expect(checkRequestRewrite(geometry + "EX 0 1 6 0 1 0\nLD 4 1 3 3 50 0\nFR 0 1 0 0 14 0\nXQ\n"
               "LD 4 1 9 9 25 0\nXQ\nEN\n").block == RequestRewriteBlock::SeveralConfigurations,
        "a deck that solves several configurations is reported as such first");

    // A pattern plan on such a deck runs it as written, keeping its FR where it is.
    const auto withPattern = geometry + "EX 0 1 6 0 1 0\nLD 4 1 3 3 50 0\nFR 0 3 0 0 14 0.25\n"
        "LD 4 1 9 9 25 0\nRP 0 1 1 1000 90 0 0 0\nEN\n";
    const auto setup = necwb::nec::NecSetupConverter{}.convert(
        necwb::nec::NecParser{}.parse(withPattern));
    const necwb::analysis::FrequencyPlan single{
        necwb::analysis::FrequencyPlanMode::Explicit, {14.25}, {}};
    expect(necwb::analysis::prepareSolverInput(withPattern, setup, single)
            == necwb::analysis::normalizeSolverDeck(withPattern),
        "a pattern-frequency plan on a deck whose FR separates two load groups runs it as written");
}

void testRepeatedSolveParsing()
{
    using necwb::analysis::solveChangeText;
    using necwb::analysis::solveCount;
    const auto near = [](std::complex<double> value, double real, double imaginary) {
        return std::abs(value - std::complex<double>{real, imaginary}) < 0.01;
    };
    for (const std::string engine : {"nec2c", "onec"}) {
        // 1. One frequency solved again after a load, then after a second load and 2 V.
        const auto loaded = parsedFixture("repeated-frequency-load." + engine + ".out");
        expect(solveCount(loaded) == 3 && loaded.feedpoints.size() == 3
                && loaded.currents.size() == 21,
            "a frequency solved again after a model change keeps every solve");
        expect(near(loaded.feedpoints[0].impedance, 72.29, -0.05)
                && near(loaded.feedpoints[1].impedance, 172.29, -0.05)
                && near(loaded.feedpoints[2].impedance, 80.50, -0.46)
                && loaded.feedpoints[1].solve == 1 && loaded.feedpoints[2].solve == 2
                && loaded.feedpoints[2].voltage == std::complex<double>{2.0, 0.0},
            "each solve keeps its own feedpoint values, also without a new FREQUENCY heading");
        expect(std::ranges::count(loaded.currents, 1, &necwb::analysis::SegmentCurrentResult::solve)
                == 7,
            "each solve keeps its own currents");
        expect(solveChangeText(loaded, 0).empty() && solveChangeText(loaded, 1) == "after LD"
                && solveChangeText(loaded, 2) == "after LD, EX",
            "a solve names every model-changing card read before it");
        const auto second = necwb::analysis::resultForSolve(loaded, 1);
        expect(second.feedpoints.size() == 1 && second.currents.size() == 7
                && second.feedpoints[0].solve == 0 && solveCount(second) == 1
                && near(second.feedpoints[0].impedance, 172.29, -0.05),
            "one solve reads as an ordinary run");
        const auto last = necwb::analysis::lastSolve(loaded);
        expect(last.feedpoints.size() == 1 && near(last.feedpoints[0].impedance, 80.50, -0.46),
            "the last solve is the model as the deck's last cards leave it");

        // 2. A sweep, then 14 MHz again with patterns and nothing changed.
        const auto reprint = parsedFixture("same-frequency-reprint." + engine + ".out");
        expect(solveCount(reprint) == 1 && reprint.feedpoints.size() == 3
                && reprint.currents.size() == 21 && reprint.radiation.size() == 2
                && reprint.radiation[0].solve == 0 && reprint.radiation[1].patternIndex == 1,
            "the same solution printed again is one solve, and its patterns belong to it");
        expect(necwb::analysis::lastSolve(reprint).feedpoints.size() == 3,
            "an ordinary run is its own last solve");

        // 3. PT probes absolute segments 3 and 8 of two wires that share tag 1.
        const auto probed = parsedFixture("pt-probe-shared-tag." + engine + ".out");
        const auto at = [&probed](int necSegment) {
            return std::ranges::find(probed.currents, necSegment,
                &necwb::analysis::SegmentCurrentResult::necSegment);
        };
        expect(solveCount(probed) == 1 && at(3) != probed.currents.end()
                && at(8) != probed.currents.end() && at(8)->segment == 8 && at(8)->wireTag == 1
                && at(3)->segment == 3,
            "probed currents keep every absolute segment with its tag-relative number");

        // 4. An ordinary sweep.
        const auto sweep = parsedFixture("sweep." + engine + ".out");
        expect(solveCount(sweep) == 1 && sweep.feedpoints.size() == 3 && sweep.currents.size() == 21
                && sweep.feedpoints[1].frequencyMHz == 14.0
                && near(sweep.feedpoints[1].impedance, 72.29, -0.05)
                && sweep.currents[6].segment == 7 && sweep.currents[6].necSegment == 7,
            "an ordinary sweep parses as one solve");

        // A sweep, then 14 MHz after a load, then 21 MHz (not solved before) after another.
        const auto sweepThenLoad = parsedFixture("sweep-then-load." + engine + ".out");
        const auto byFrequency = [](const auto& result) {
            std::vector<double> frequencies;
            for (const auto& value : result.feedpoints) frequencies.push_back(value.frequencyMHz);
            return frequencies;
        };
        expect(solveCount(sweepThenLoad) == 3
                && byFrequency(necwb::analysis::resultForSolve(sweepThenLoad, 0))
                    == std::vector{13.5, 14.0, 14.5}
                && byFrequency(necwb::analysis::resultForSolve(sweepThenLoad, 1))
                    == std::vector{14.0}
                && byFrequency(necwb::analysis::lastSolve(sweepThenLoad)) == std::vector{21.0},
            "a frequency first solved after a model change starts a solve of its own");

        // As an optimization baseline it covers only its last solve, 21 MHz: the sweep's
        // 14 MHz is a model the candidates no longer solve.
        const auto baseline = necwb::analysis::optimizationBaselineDescriptor(
            "model", engine, sweepThenLoad);
        const auto study = [&](double frequencyMHz) {
            necwb::analysis::OptimizationBaselineRequirements requirements;
            requirements.modelFingerprint = "model";
            requirements.backend = engine;
            requirements.impedanceFrequenciesMHz = {frequencyMHz};
            return necwb::analysis::evaluateOptimizationBaseline(baseline, requirements);
        };
        const auto at14 = study(14.0);
        expect(at14.status == necwb::analysis::OptimizationBaselineStatus::MissingImpedanceCoverage
                && at14.missingImpedanceFrequenciesMHz == std::vector{14.0}
                && study(21.0).compatible(),
            "an optimization baseline covers only its run's last solve");

        // A source on wire tag 0 at absolute segment 4: its (tag, seg) is the current's
        // (0, absolute segment), and the two must not be taken for one row.
        const auto tagZero = parsedFixture("tag0-feed." + engine + ".out");
        expect(solveCount(tagZero) == 1 && tagZero.feedpoints.size() == 1
                && tagZero.feedpoints[0].wireTag == 0 && tagZero.feedpoints[0].segment == 4
                && near(tagZero.feedpoints[0].impedance, 72.29, -0.05)
                && tagZero.currents.size() == 7
                && std::ranges::find(tagZero.currents, 4,
                       &necwb::analysis::SegmentCurrentResult::necSegment)
                    != tagZero.currents.end(),
            "a feed on wire tag 0 keeps its feedpoint and every current");
        const auto tagZeroAgain = parsedFixture("tag0-reprint." + engine + ".out");
        expect(solveCount(tagZeroAgain) == 1 && tagZeroAgain.feedpoints.size() == 1
                && tagZeroAgain.currents.size() == 7,
            "a tag 0 solution printed again is one solve");

        // PT -1 (nec2c prints no currents; OpenNEC ignores PT): the source moves from
        // segment 4 to 3 at one frequency, so the feedpoints share no row to disagree on.
        const auto moved = parsedFixture("pt-off-ex-moved." + engine + ".out");
        const auto movedFirst = necwb::analysis::resultForSolve(moved, 0);
        const auto movedLast = necwb::analysis::lastSolve(moved);
        expect(solveCount(moved) == 2 && solveChangeText(moved, 1) == "after EX"
                && movedFirst.feedpoints.size() == 1 && movedFirst.feedpoints[0].segment == 4
                && near(movedFirst.feedpoints[0].impedance, 72.29, -0.05)
                && movedLast.feedpoints.size() == 1 && movedLast.feedpoints[0].segment == 3
                && near(movedLast.feedpoints[0].impedance, 87.92, -1.38),
            "a source moved at one frequency starts a solve with only its own feedpoint");
        const auto unchanged = parsedFixture("pt-off-reprint." + engine + ".out");
        expect(solveCount(unchanged) == 1 && unchanged.feedpoints.size() == 1,
            "the same sources printed again without currents are one solve");
    }

    // OpenNEC runs a negative angle into the number before it; the row still counts. A
    // table with a row missing is not used, and rows are counted per tag instead.
    const std::string table =
        " - - - - SEGMENTATION DATA - - - -\n"
        "  SEG.   COORDINATES OF SEG. CENTER     SEG.     ORIENTATION ANGLES    WIRE    CONNECTION DATA   TAG\n"
        "     1   0.01707   0.00707   0.00187   0.01576   13.76525 112.50000   0.00100     0    1    2      1\n"
        "     2   0.00707   0.01707   0.00562   0.01576   13.76525-157.50000   0.00100     1    2    3      2\n"
        "     3  -0.00707   0.01707   0.00937   0.01576   13.76525-157.50000   0.00100     2    3    4      2\n"
        "\n";
    const std::string probe =
        " FREQUENCY : 1.4000E+01 MHz\n"
        " CURRENTS AND LOCATION\n"
        "     3    2   0.0000   0.0000   0.4670  0.09713   1.0E-02  0.0E+00  1.0E-02   0.000\n"
        "\n";
    const auto fused = necwb::analysis::NecOutputParser{}.parse(table + probe);
    auto gapped = table;
    gapped.erase(gapped.find("     2   0.00707"), gapped.find("     3  -0.00707") - gapped.find("     2   0.00707"));
    const auto counted = necwb::analysis::NecOutputParser{}.parse(gapped + probe);
    expect(fused.currents.size() == 1 && fused.currents[0].segment == 2
            && counted.currents.size() == 1 && counted.currents[0].segment == 1,
        "the segmentation table numbers probed rows unless one of its rows was not read");

    // Patterns of a later solve are counted from 0 in that solve.
    necwb::analysis::AnalysisResult patterns;
    patterns.solveChanges = {{}, {"LD"}};
    patterns.radiation = {{.frequencyMHz = 14.0, .patternIndex = 0},
        {.frequencyMHz = 14.0, .patternIndex = 1, .solve = 1},
        {.frequencyMHz = 14.0, .patternIndex = 2, .solve = 1}};
    const auto later = necwb::analysis::resultForSolve(patterns, 1);
    expect(later.radiation.size() == 2 && later.radiation[0].patternIndex == 0
            && later.radiation[1].patternIndex == 1,
        "a solve's patterns are numbered as an ordinary run's");
}

void testNecOutputParsing()
{
    const std::string output =
        " --------- FREQUENCY --------\n"
        " FREQUENCY : 1.4000E+01 MHz\n"
        " --------- ANTENNA INPUT PARAMETERS ---------\n"
        " TAG SEG headers\n"
        " 1 6 1.0E+00 0.0E+00 1.0E-02 -2.0E-03 7.5E+01 1.5E+01 0 0 5.0E-03\n"
        "\n"
        " FREQUENCY : 1.4100D+01 MHz\n"
        " --------- ANTENNA INPUT PARAMETERS ---------\n"
        " 1 6 1.0D+00 0.0D+00 1.1D-02 0.0D+00 5.0D+01 0.0D+00 0 0 5.5D-03\n"
        "\n"
        " CURRENTS AND LOCATION\n"
        " 1 1 0 0 -0.1 0.05 1.0E-02 -2.0E-03 1.0198E-02 -11.31\n"
        " 2 1 0 0 0.1 0.05 8.0E-03 1.0E-03 8.0623E-03 7.125\n"
        " 3 2 0.2 0 0.1 0.05 -7.0E-03 1.0E-03 7.0711E-03 171.87\n"
        "\n"
        " FREQUENCY : 1.4100E+01 MHz\n"
        " ANTENNA INPUT PARAMETERS\n"
        " 1 6 1.0E+00 0.0E+00 1.1E-02 0.0E+00 5.0E+01 0.0E+00 0 0 5.5E-03\n"
        "\n"
        " CURRENTS AND LOCATION\n"
        " 1 1 0 0 -0.1 0.05 1.0E-02 -2.0E-03 1.0198E-02 -11.31\n"
        " 2 1 0 0 0.1 0.05 8.0E-03 1.0E-03 8.0623E-03 7.125\n"
        " 3 2 0.2 0 0.1 0.05 -7.0E-03 1.0E-03 7.0711E-03 171.87\n"
        "\n"
        " RADIATION PATTERNS\n"
        " 0 0 -999.99 -999.99 -999.99 0 0\n"
        " 90 0 2.15 -999.99 2.15 0 0 LINEAR\n"
        " 90 180 0 0 -7.85 1 45 RIGHT\n"
        "\n"
        " FREQUENCY : 1.4200E+01 MHz\n"
        " RADIATION PATTERNS\n"
        " 90 0 2.25 -999.99 2.25 0 0 LINEAR\n"
        "\n"
        " RADIATION PATTERNS\n"
        " 62 0 1.25 -999.99 1.25 0 0 LINEAR\n"
        "\n"
        " RADIATION PATTERNS\n"
        "\n"
        " FREQUENCY= 1.4300E+01 MHZ\n"
        " ANTENNA INPUT PARAMETERS\n"
        " 1 6 1.0E+00 0.0E+00 1.1E-02 0.0E+00 4.89630E+01-2.04710E+01 0 0 5.5E-03\n"
        "\n"
        " AVERAGE POWER GAIN: 9.97119E-01 - SOLID ANGLE USED IN AVERAGING: (+4.0000)*PI STERADIANS\n"
        "\n";
    const auto result = necwb::analysis::NecOutputParser{}.parse(output);
    expect(result.feedpoints.size() == 3, "NEC output parser reads each frequency block");
    expect(result.feedpoints[0].frequencyMHz == 14.0
            && result.feedpoints[0].wireTag == 1
            && result.feedpoints[0].segment == 6,
        "feedpoint results retain frequency and source location");
    expect(result.feedpoints[0].impedance == std::complex<double>{75.0, 15.0},
        "feedpoint results retain complex impedance");
    expect(result.feedpoints[1].frequencyMHz == 14.1
            && result.feedpoints[1].impedance == std::complex<double>{50.0, 0.0},
        "parser accepts Fortran D exponent output");
    expect(result.feedpoints[2].frequencyMHz == 14.3
            && result.feedpoints[2].impedance == std::complex<double>{48.963, -20.471},
        "parser accepts OpenNEC frequency and adjacent signed fields");

    const std::string multipleSourceOutput =
        " FREQUENCY : 1.4200E+01 MHz\n"
        " --------- ANTENNA INPUT PARAMETERS ---------\n"
        " 1 6 1.0E+00 0.0E+00 1.0E-02 0.0E+00 5.0E+01 0.0E+00 0 0 5.0E-03\n"
        " 2 6 1.0E+00 0.0E+00 8.0E-03 1.0E-03 6.0E+01 -7.5E+00 0 0 4.0E-03\n"
        "\n";
    const auto multipleSourceResult = necwb::analysis::NecOutputParser{}.parse(
        multipleSourceOutput);
    expect(multipleSourceResult.feedpoints.size() == 2
            && multipleSourceResult.feedpoints[0].wireTag == 1
            && multipleSourceResult.feedpoints[1].wireTag == 2
            && multipleSourceResult.feedpoints[1].frequencyMHz == 14.2
            && multipleSourceResult.feedpoints[1].impedance
                == std::complex<double>{60.0, -7.5},
        "NEC output parser retains multiple source results at one frequency");
    // A clean exit with none of the tables Workbench reads is not a result.
    const auto noTables = necwb::analysis::NecOutputParser{}.parse(
        " FREQUENCY : 1.4000E+01 MHz\n - - - STRUCTURE SPECIFICATION - - -\n");
    auto radiationOnly = necwb::analysis::AnalysisResult{};
    radiationOnly.radiation.push_back({});
    auto currentsOnly = necwb::analysis::AnalysisResult{};
    currentsOnly.currents.push_back({});
    expect(!necwb::analysis::hasUsableResults(noTables)
            && necwb::analysis::hasUsableResults(multipleSourceResult)
            && necwb::analysis::hasUsableResults(radiationOnly)
            && necwb::analysis::hasUsableResults(currentsOnly),
        "results are usable only with feedpoints, currents or radiation");
    expect(std::abs(necwb::analysis::standingWaveRatio({50.0, 0.0}) - 1.0) < 1.0e-12,
        "matched 50-ohm impedance has one-to-one SWR");
    expect(necwb::analysis::standingWaveRatio({0.0, 0.0})
            == std::numeric_limits<double>::infinity(),
        "zero impedance reports infinite SWR");
    expect(result.currents.size() == 3
            && result.currents[0].wireTag == 1
            && result.currents[0].segment == 1
            && result.currents[0].magnitude == 0.010198,
        "NEC output parser reads segment current distribution rows");
    expect(result.currents[2].wireTag == 2 && result.currents[2].segment == 1
            && result.currents[2].magnitude == 0.0070711,
        "global NEC current segments map to local tag-relative segments");
    expect(result.currents[0].necSegment == 1 && result.currents[2].necSegment == 3,
        "NEC output parser keeps the absolute segment number");
    const auto splitTag = necwb::analysis::NecOutputParser{}.parse(
        " FREQUENCY : 1.4000E+01 MHz\n"
        " CURRENTS AND LOCATION\n"
        " 1 1 0 0 0 0.1 1.0E-02 0 1.0E-02 0\n"
        " 2 2 0 0 0 0.1 1.0E-02 0 1.0E-02 0\n"
        " 3 1 0 0 0 0.1 1.0E-02 0 1.0E-02 0\n"
        "\n");
    expect(splitTag.currents.size() == 3 && splitTag.currents[2].wireTag == 1
            && splitTag.currents[2].segment == 2 && splitTag.currents[2].necSegment == 3,
        "tag-relative segments count through wires that share a tag but are not adjacent");
    expect(result.radiation.size() == 5
            && result.radiation[1].thetaDegrees == 90.0
            && result.radiation[1].totalGainDb == 2.15
            && result.radiation[1].polarizationSense
                == necwb::analysis::PolarizationSense::Linear,
        "NEC output parser reads radiation gain samples");
    expect(result.radiation[3].frequencyMHz == 14.2
            && result.radiation[3].totalGainDb == 2.25
            && result.radiation[3].patternIndex == 0
            && result.radiation[4].patternIndex == 1,
        "NEC output parser retains frequency and RP dataset identity");
    expect(std::abs(necwb::analysis::radiationGainDb(result.radiation[1],
                necwb::analysis::RadiationComponent::RightHandCircular)
            - (2.15 - 3.0102999566)) < 1.0e-9,
        "linear polarization divides equally into circular components");
    expect(std::abs(necwb::analysis::radiationGainDb(result.radiation[2],
                necwb::analysis::RadiationComponent::RightHandCircular) + 7.85) < 1.0e-12
            && necwb::analysis::radiationGainDb(result.radiation[2],
                necwb::analysis::RadiationComponent::LeftHandCircular) < -900.0,
        "circular polarization follows the NEC axial ratio and sense");
    expect(result.averagePowerGain && result.averagingSolidAnglePi
            && std::abs(*result.averagePowerGain - 0.997119) < 1.0e-12
            && *result.averagingSolidAnglePi == 4.0,
        "NEC output parser reads average-gain-test values");
    const auto metrics = necwb::analysis::radiationMetrics(
        std::span<const necwb::analysis::RadiationSample>{result.radiation.data(), 3},
        necwb::analysis::RadiationComponent::Total);
    expect(metrics.valid && metrics.peakGainDb == 2.15
            && metrics.peakThetaDegrees == 90.0
            && metrics.peakPhiDegrees == 0.0
            && metrics.frontToBackDb
            && std::abs(*metrics.frontToBackDb - 10.0) < 1.0e-12,
        "radiation metrics report peak direction and front-to-back ratio");

    // Over ground an elevated lobe's antipode is below the horizon and never sampled; F/B
    // uses the same elevation turned 180 degrees in azimuth.
    const std::array elevatedPattern{
        necwb::analysis::RadiationSample{.frequencyMHz = 14.2, .thetaDegrees = 60.0,
            .phiDegrees = 0.0, .totalGainDb = 7.0},
        necwb::analysis::RadiationSample{.frequencyMHz = 14.2, .thetaDegrees = 60.0,
            .phiDegrees = 180.0, .totalGainDb = -5.0},
        necwb::analysis::RadiationSample{.frequencyMHz = 14.2, .thetaDegrees = 90.0,
            .phiDegrees = 180.0, .totalGainDb = -20.0},
    };
    const auto elevatedMetrics = necwb::analysis::radiationMetrics(elevatedPattern,
        necwb::analysis::RadiationComponent::Total);
    const auto elevatedSpecified = necwb::analysis::radiationFrequencyMetrics(elevatedPattern,
        necwb::analysis::RadiationComponent::Total, 60.0, 0.0);
    expect(elevatedMetrics.frontToBackDb
            && std::abs(*elevatedMetrics.frontToBackDb - 12.0) < 1.0e-12
            && elevatedSpecified.size() == 1 && elevatedSpecified.front().frontToBackDb
            && std::abs(*elevatedSpecified.front().frontToBackDb - 12.0) < 1.0e-12,
        "F/B of an elevated lobe uses the same elevation at the opposite azimuth");

    const std::vector<necwb::analysis::RadiationSample> frequencyPatterns{
        {.frequencyMHz = 14.0, .thetaDegrees = 55.0, .phiDegrees = 0.0,
            .totalGainDb = 6.2},
        {.frequencyMHz = 14.0, .thetaDegrees = 90.0, .phiDegrees = 0.0,
            .totalGainDb = -999.99},
        {.frequencyMHz = 14.3, .thetaDegrees = 60.0, .phiDegrees = 0.0,
            .totalGainDb = 6.3},
        {.frequencyMHz = 14.3, .thetaDegrees = 90.0, .phiDegrees = 0.0,
            .totalGainDb = -999.99},
    };
    const auto nearestPeak = necwb::analysis::radiationPeakAtNearestFrequency(
        frequencyPatterns, necwb::analysis::RadiationComponent::Total, 14.05);
    expect(nearestPeak && nearestPeak->frequencyMHz == 14.0
            && nearestPeak->sampleCount == 2
            && nearestPeak->metrics.peakThetaDegrees == 55.0
            && nearestPeak->metrics.peakPhiDegrees == 0.0,
        "radiation peak selection uses the pattern nearest the requested frequency");

    std::vector<necwb::analysis::RadiationCutPoint> elevationCut;
    for (auto theta = -90; theta <= 90; ++theta)
        elevationCut.push_back({static_cast<double>(theta), static_cast<double>(theta), 90.0, -20.0});
    const auto setElevationGain = [&elevationCut](int theta, double gain) {
        elevationCut[static_cast<std::size_t>(theta + 90)].gainDb = gain;
    };
    for (auto theta = -82; theta <= -69; ++theta) setElevationGain(theta, 6.5);
    setElevationGain(-83, 5.08);
    setElevationGain(-82, 5.96);
    setElevationGain(-76, 8.20);
    setElevationGain(-69, 5.88);
    setElevationGain(-68, 5.05);
    setElevationGain(76, 8.20);
    const auto elevationMetrics = necwb::analysis::radiationCutMetrics(elevationCut, false);
    expect(elevationMetrics.valid && elevationMetrics.peakAngleDegrees == -76.0
            && elevationMetrics.tiedPeakAnglesDegrees.size() == 2
            && elevationMetrics.tiedPeakAnglesDegrees[1] == 76.0
            && elevationMetrics.sampledBeamwidthDegrees
            && std::abs(*elevationMetrics.sampledBeamwidthDegrees - 13.0) < 1.0e-12
            && elevationMetrics.interpolatedBeamwidthDegrees
            && std::abs(*elevationMetrics.interpolatedBeamwidthDegrees - 14.6829135) < 1.0e-6
            && elevationMetrics.frontToBackDb && std::abs(*elevationMetrics.frontToBackDb) < 1.0e-12,
        "elevation-cut metrics retain tied peaks, interpolate HPBW, and take F/B at the same elevation");

    std::vector<necwb::analysis::RadiationCutPoint> horizontalCut;
    for (auto phi = 0; phi < 360; ++phi)
        horizontalCut.push_back({static_cast<double>(phi), 62.0,
            static_cast<double>(phi), phi == 0 ? 8.0 : -2.0});
    const auto offHorizonMetrics = necwb::analysis::radiationCutMetrics(horizontalCut, true);
    expect(offHorizonMetrics.valid && offHorizonMetrics.frontToBackDb
            && std::abs(*offHorizonMetrics.frontToBackDb - 10.0) < 1.0e-12
            && offHorizonMetrics.sampledBeamwidthDegrees
            && *offHorizonMetrics.sampledBeamwidthDegrees == 0.0
            && offHorizonMetrics.interpolatedBeamwidthDegrees
            && std::abs(*offHorizonMetrics.interpolatedBeamwidthDegrees - 0.6) < 1.0e-12,
        "off-horizon azimuth cut wraps HPBW across the seam and finds F/B in the cut");
    for (auto& sample : horizontalCut) sample.thetaDegrees = 90.0;
    const auto horizonMetrics = necwb::analysis::radiationCutMetrics(horizontalCut, true);
    expect(horizonMetrics.frontToBackDb
            && std::abs(*horizonMetrics.frontToBackDb - 10.0) < 1.0e-12,
        "horizon azimuth cut finds its physical antipodal sample");
}

void testOptimizationObjectives()
{
    const std::vector<necwb::analysis::FeedpointResult> feedpoints{
        {.frequencyMHz = 7.0, .impedance = {50.0, 0.0}},
        {.frequencyMHz = 7.1, .impedance = {75.0, 0.0}},
        {.frequencyMHz = 7.2, .impedance = {100.0, 0.0}},
    };
    const auto maximum = necwb::analysis::evaluateOptimizationObjective(feedpoints,
        {.kind = necwb::analysis::OptimizationObjectiveKind::WorstPointAcrossFrequencies,
            .referenceImpedance = 50.0});
    expect(maximum && maximum->feedpoint && maximum->feedpoint->frequencyMHz == 7.2
            && std::abs(maximum->score - 2.0) < 1.0e-12,
        "maximum-SWR objective scores the limiting sweep frequency");

    const auto selected = necwb::analysis::evaluateOptimizationObjective(feedpoints,
        {.kind = necwb::analysis::OptimizationObjectiveKind::SwrAtFrequency,
            .referenceImpedance = 50.0, .targetFrequencyMHz = 7.11});
    expect(selected && selected->feedpoint && selected->feedpoint->frequencyMHz == 7.1
            && selected->score < maximum->score,
        "selected-frequency objective scores the nearest calculated frequency");
    const auto average = necwb::analysis::evaluateOptimizationObjective(feedpoints,
        {.kind = necwb::analysis::OptimizationObjectiveKind::AverageAcrossFrequencies,
            .referenceImpedance = 50.0});
    expect(average && average->feedpoint
            && std::abs(average->score - 1.5) < 1.0e-12
            && std::abs(average->swr - 1.5) < 1.0e-12
            && std::abs(average->feedpoint->impedance.real() - 75.0) < 1.0e-12
            && average->swrSummary
            && std::abs(average->swrSummary->minimum - 1.0) < 1.0e-12
            && std::abs(average->swrSummary->average - 1.5) < 1.0e-12
            && std::abs(average->swrSummary->maximum - 2.0) < 1.0e-12,
        "average objective scores the mean across frequencies and reports SWR statistics");

    auto perCriterion = necwb::analysis::OptimizationObjectiveSpec{};
    perCriterion.swrAggregation = necwb::analysis::OptimizationAggregation::Maximum;
    const auto perCriterionMaximum = necwb::analysis::evaluateOptimizationObjective(
        feedpoints, perCriterion);
    expect(perCriterionMaximum && perCriterionMaximum->evaluatedFrequencyCount == 3
            && perCriterionMaximum->evaluationFrequencyMHz == 0.0
            && std::abs(perCriterionMaximum->score - 2.0) < 1.0e-12,
        "per-criterion SWR defaults to minimizing the maximum across frequencies");
    perCriterion.swrAggregation = necwb::analysis::OptimizationAggregation::Average;
    const auto perCriterionAverage = necwb::analysis::evaluateOptimizationObjective(
        feedpoints, perCriterion);
    expect(perCriterionAverage && std::abs(perCriterionAverage->score - 1.5) < 1.0e-12,
        "per-criterion SWR can minimize its average across frequencies");

    auto resistanceTarget = necwb::analysis::OptimizationObjectiveSpec{};
    resistanceTarget.swrWeight = 0.0;
    resistanceTarget.resistanceWeight = 1.0;
    resistanceTarget.resistanceTargetOhms = 60.0;
    const auto resistanceTargetResult = necwb::analysis::evaluateOptimizationObjective(
        feedpoints, resistanceTarget);
    expect(resistanceTargetResult && resistanceTargetResult->feedpoint
            && resistanceTargetResult->feedpoint->impedance.real() == 100.0
            && std::abs(resistanceTargetResult->score - 0.8) < 1.0e-12,
        "target criteria reduce the maximum absolute error across frequencies");

    auto goodEnough = necwb::analysis::OptimizationObjectiveSpec{};
    goodEnough.swrGoal = necwb::analysis::OptimizationGoal::GoodEnough;
    goodEnough.swrTarget = 2.1;
    const auto satisfiedThreshold = necwb::analysis::evaluateOptimizationObjective(
        feedpoints, goodEnough);
    expect(satisfiedThreshold && satisfiedThreshold->score == 0.0,
        "good-enough at-most criteria add no penalty when every point meets the threshold");
    goodEnough.swrTarget = 1.5;
    const auto violatedThreshold = necwb::analysis::evaluateOptimizationObjective(
        feedpoints, goodEnough);
    expect(violatedThreshold && std::abs(violatedThreshold->score - 0.5) < 1.0e-12,
        "good-enough at-most criteria score the maximum threshold violation");
    goodEnough.swrGoodEnoughDirection = necwb::analysis::GoodEnoughDirection::AtLeast;
    goodEnough.swrTarget = 1.8;
    const auto unusualThreshold = necwb::analysis::evaluateOptimizationObjective(
        feedpoints, goodEnough);
    expect(unusualThreshold && std::abs(unusualThreshold->score - 0.8) < 1.0e-12,
        "every criterion supports an explicit good-enough direction");

    const std::vector<necwb::analysis::FeedpointResult> weightedFeedpoint{
        {.frequencyMHz = 14.2, .impedance = {75.0, 25.0}},
    };
    const auto weighted = necwb::analysis::evaluateOptimizationObjective(weightedFeedpoint,
        {.kind = necwb::analysis::OptimizationObjectiveKind::SwrAtFrequency,
            .referenceImpedance = 50.0,
            .targetFrequencyMHz = 14.2,
            .swrWeight = 0.0,
            .resistanceWeight = 2.0,
            .resistanceTargetOhms = 50.0,
            .reactanceWeight = 1.0,
            .reactanceTargetOhms = 0.0});
    expect(weighted && std::abs(weighted->score - 0.5) < 1.0e-12
            && weighted->swrComponent == 0.0
            && std::abs(weighted->resistanceComponent - 1.0 / 3.0) < 1.0e-12
            && std::abs(weighted->reactanceComponent - 1.0 / 6.0) < 1.0e-12,
        "weighted impedance objective normalizes resistance and reactance errors");
    const auto disabled = necwb::analysis::evaluateOptimizationObjective(weightedFeedpoint,
        {.swrWeight = 0.0, .resistanceWeight = 0.0, .reactanceWeight = 0.0});
    expect(!disabled, "optimization objective requires at least one positive weight");

    necwb::analysis::AnalysisResult directional;
    directional.radiation = {
        {.frequencyMHz = 14.2, .thetaDegrees = 90.0, .phiDegrees = 0.0,
            .verticalGainDb = 7.0, .horizontalGainDb = -10.0, .totalGainDb = 7.2},
        {.frequencyMHz = 14.2, .thetaDegrees = 90.0, .phiDegrees = 180.0,
            .verticalGainDb = -13.0, .horizontalGainDb = -20.0, .totalGainDb = -12.8},
        {.frequencyMHz = 14.2, .thetaDegrees = 90.0, .phiDegrees = 90.0,
            .verticalGainDb = -2.0, .horizontalGainDb = -20.0, .totalGainDb = -2.0},
        {.frequencyMHz = 14.2, .thetaDegrees = 90.0, .phiDegrees = 270.0,
            .verticalGainDb = -5.0, .horizontalGainDb = -20.0, .totalGainDb = -5.0},
        {.frequencyMHz = 14.2, .thetaDegrees = 30.0, .phiDegrees = 45.0,
            .verticalGainDb = -40.0, .horizontalGainDb = -40.0, .totalGainDb = -40.0},
    };
    const necwb::analysis::OptimizationObjectiveSpec directionalObjective{
        .kind = necwb::analysis::OptimizationObjectiveKind::SwrAtFrequency,
        .targetFrequencyMHz = 14.2,
        .swrWeight = 0.0,
        .forwardGainWeight = 1.0,
        .frontToBackWeight = 1.0,
        .forwardThetaDegrees = 90.0,
        .forwardPhiDegrees = 0.0,
        .radiationComponent = necwb::analysis::RadiationComponent::Total,
    };
    const auto directionalScore = necwb::analysis::evaluateOptimizationObjective(
        directional, directionalObjective);
    expect(directionalScore && directionalScore->forwardGainDb
            && std::abs(*directionalScore->forwardGainDb - 7.2) < 1.0e-12
            && directionalScore->frontToBackDb
            && std::abs(*directionalScore->frontToBackDb - 20.0) < 1.0e-12
            && std::abs(directionalScore->score + 1.36) < 1.0e-12,
        "directional objective maximizes explicit forward gain and physical antipodal F/B");
    auto frontToRearObjective = directionalObjective;
    frontToRearObjective.forwardGainWeight = 0.0;
    frontToRearObjective.frontToBackWeight = 0.0;
    frontToRearObjective.frontToRearWeight = 1.0;
    const auto frontToRearScore = necwb::analysis::evaluateOptimizationObjective(
        directional, frontToRearObjective);
    // The samples exactly at the sides (phi 90 and 270) are not rear, so the back sample
    // at phi 180 is the strongest rear response.
    expect(frontToRearScore && frontToRearScore->rearGainDb
            && std::abs(*frontToRearScore->rearGainDb - (-12.8)) < 1.0e-12
            && frontToRearScore->frontToRearDb
            && std::abs(*frontToRearScore->frontToRearDb - 20.0) < 1.0e-12,
        "F/R objective uses the strongest response in the rear azimuth half");
    directional.radiation.erase(directional.radiation.begin() + 1);
    expect(!necwb::analysis::evaluateOptimizationObjective(
            directional, directionalObjective),
        "directional F/B is unavailable when the physical opposite sample is absent");
    const auto missingBack = necwb::analysis::diagnoseOptimizationObjectiveFailure(
        directional, directionalObjective);
    expect(missingBack.kind
                == necwb::analysis::OptimizationObjectiveFailureKind::MissingBackDirection
            && missingBack.frequencyMHz
            && std::abs(*missingBack.frequencyMHz - 14.2) < 1.0e-12,
        "objective diagnostics identify the frequency with missing antipodal F/B coverage");
    directional.radiation.front().frequencyMHz = 14.1;
    auto forwardOnlyObjective = directionalObjective;
    forwardOnlyObjective.frontToBackWeight = 0.0;
    expect(!necwb::analysis::evaluateOptimizationObjective(
            directional, forwardOnlyObjective),
        "directional gain is unavailable when the requested frequency is absent");

    necwb::analysis::AnalysisResult nullPattern;
    nullPattern.feedpoints = {
        {.frequencyMHz = 14.2, .impedance = {75.0, 15.0}},
    };
    nullPattern.radiation = {
        {.frequencyMHz = 14.2, .thetaDegrees = 90.0, .phiDegrees = 0.0,
            .verticalGainDb = -999.99, .horizontalGainDb = -999.99,
            .totalGainDb = -999.99},
    };
    auto mixedNullObjective = forwardOnlyObjective;
    mixedNullObjective.swrWeight = 1.0;
    const auto nullFailure = necwb::analysis::diagnoseOptimizationObjectiveFailure(
        nullPattern, mixedNullObjective);
    expect(nullFailure.kind
                == necwb::analysis::OptimizationObjectiveFailureKind::NullForwardGain
            && nullFailure.frequencyMHz
            && std::abs(*nullFailure.frequencyMHz - 14.2) < 1.0e-12,
        "objective diagnostics distinguish an NEC pattern null from missing coverage");
    const auto nullMetrics = necwb::analysis::radiationFrequencyMetrics(
        nullPattern.radiation, necwb::analysis::RadiationComponent::Total, 90.0, 0.0);
    expect(nullMetrics.size() == 1
            && nullMetrics.front().forwardAvailability
                == necwb::analysis::RadiationMetricAvailability::PatternNull
            && !nullMetrics.front().forwardGainDb,
        "radiation metrics retain pattern-null availability without exposing invalid gain");

    // Scoring and diagnosis share one preparation: a case scores exactly when diagnosis finds
    // nothing wrong, and a failure names the frequency it happened at.
    {
        using Failure = necwb::analysis::OptimizationObjectiveFailureKind;
        necwb::analysis::OptimizationObjectiveSpec swrOnly;
        swrOnly.kind = necwb::analysis::OptimizationObjectiveKind::PerCriterion;
        swrOnly.swrWeight = 1.0;
        auto withGain = swrOnly;
        withGain.forwardGainWeight = 1.0;
        withGain.forwardThetaDegrees = 90.0;
        withGain.forwardPhiDegrees = 0.0;
        auto negative = swrOnly;
        negative.resistanceWeight = -1.0;
        auto unweighted = swrOnly;
        unweighted.swrWeight = 0.0;
        auto nearestPoint = swrOnly;
        nearestPoint.kind = necwb::analysis::OptimizationObjectiveKind::SwrAtFrequency;
        nearestPoint.targetFrequencyMHz = 14.19;
        necwb::analysis::AnalysisResult twoPoints;
        twoPoints.feedpoints = {{.frequencyMHz = 14.0, .impedance = {50.0, 0.0}},
            {.frequencyMHz = 14.2, .impedance = {60.0, 5.0}}};
        twoPoints.radiation = {{.frequencyMHz = 14.0, .thetaDegrees = 90.0, .phiDegrees = 0.0,
            .totalGainDb = 5.0}};
        auto badImpedance = twoPoints;
        badImpedance.feedpoints[1].impedance = {-50.0, 0.0};
        auto bothPatterns = twoPoints;
        bothPatterns.radiation.push_back({.frequencyMHz = 14.2, .thetaDegrees = 90.0,
            .phiDegrees = 0.0, .totalGainDb = 6.0});
        struct Case {
            const char* name;
            const necwb::analysis::AnalysisResult& analysis;
            const necwb::analysis::OptimizationObjectiveSpec& objective;
            Failure failure;
            std::optional<double> frequencyMHz;
        };
        const necwb::analysis::AnalysisResult empty;
        const std::array cases{
            Case{"negative weight", twoPoints, negative, Failure::InvalidConfiguration, std::nullopt},
            Case{"no weight", twoPoints, unweighted, Failure::InvalidConfiguration, std::nullopt},
            Case{"no results", empty, swrOnly, Failure::NoFrequencyResults, std::nullopt},
            Case{"non-finite SWR", badImpedance, swrOnly, Failure::InvalidStandingWaveRatio, 14.2},
            Case{"missing forward", twoPoints, withGain, Failure::MissingForwardDirection, 14.2},
            Case{"nearest point only", twoPoints, nearestPoint, Failure::Unknown, std::nullopt},
            Case{"complete", bothPatterns, withGain, Failure::Unknown, std::nullopt},
        };
        for (const auto& item : cases) {
            const auto failure = necwb::analysis::diagnoseOptimizationObjectiveFailure(
                item.analysis, item.objective);
            const auto score = necwb::analysis::evaluateOptimizationObjective(
                item.analysis, item.objective);
            expect(failure.kind == item.failure && failure.frequencyMHz == item.frequencyMHz
                    && score.has_value() == (item.failure == Failure::Unknown),
                item.name);
        }
        const auto nearest = necwb::analysis::evaluateOptimizationObjective(twoPoints, nearestPoint);
        expect(nearest && nearest->evaluatedFrequencyCount == 1
                && nearest->evaluationFrequencyMHz == 14.2,
            "SWR at a frequency scores only the result nearest its target");
    }

    const auto directionalDeck = necwb::analysis::prepareDirectionalOptimizationInput(
        "GW 1 3 0 0 0 1 0 0 .001\nGE 0\nFR 0 3 0 0 14 .1\n"
        "RP 0 19 37 1000 0 0 5 10\nEN\n",
        14.2, 90.0, 0.0, true);
    expect(directionalDeck.find("FR 0 1 0 0 14.2 0") != std::string::npos
            && directionalDeck.find("FR 0 1 0 0 14.2 0\nXQ 0\nRP")
                != std::string::npos
            && directionalDeck.find("RP 0 1 1 1000 90 0") != std::string::npos
            && directionalDeck.find("RP 0 1 1 1000 90 180") != std::string::npos
            && directionalDeck.find("RP 0 19 37") == std::string::npos,
        "directional optimization deck replaces broad requests with exact front/back samples");
    const auto frontToRearDeck = necwb::analysis::prepareDirectionalOptimizationInput(
        "GW 1 3 0 0 0 1 0 0 .001\nGE 0\nFR 0 1 0 0 14.2 0\nEN\n",
        14.2, 90.0, 0.0, false, true);
    expect(frontToRearDeck.find("RP 0 1 1 1000 90 0") != std::string::npos
            && frontToRearDeck.find("RP 0 1 1 1000 90 90") != std::string::npos
            && frontToRearDeck.find("RP 0 1 1 1000 90 180") != std::string::npos
            && frontToRearDeck.find("RP 0 1 1 1000 90 270") != std::string::npos,
        "F/R optimization deck samples the complete rear azimuth half");

    necwb::analysis::AnalysisResult directionalSweep;
    directionalSweep.feedpoints = {
        {.frequencyMHz = 144.0, .impedance = {50.0, 0.0}},
        {.frequencyMHz = 148.0, .impedance = {100.0, 0.0}},
    };
    directionalSweep.radiation = {
        {.frequencyMHz = 144.0, .thetaDegrees = 90.0, .phiDegrees = 0.0,
            .verticalGainDb = 8.0, .horizontalGainDb = -20.0, .totalGainDb = 8.0},
        {.frequencyMHz = 144.0, .thetaDegrees = 90.0, .phiDegrees = 180.0,
            .verticalGainDb = -12.0, .horizontalGainDb = -30.0, .totalGainDb = -12.0},
        {.frequencyMHz = 148.0, .thetaDegrees = 90.0, .phiDegrees = 0.0,
            .verticalGainDb = 5.0, .horizontalGainDb = -20.0, .totalGainDb = 5.0},
        {.frequencyMHz = 148.0, .thetaDegrees = 90.0, .phiDegrees = 180.0,
            .verticalGainDb = -5.0, .horizontalGainDb = -30.0, .totalGainDb = -5.0},
        {.frequencyMHz = 144.0, .thetaDegrees = 90.0, .phiDegrees = 90.0,
            .verticalGainDb = 0.0, .horizontalGainDb = -30.0, .totalGainDb = 0.0},
        {.frequencyMHz = 148.0, .thetaDegrees = 90.0, .phiDegrees = 90.0,
            .verticalGainDb = 1.0, .horizontalGainDb = -30.0, .totalGainDb = 1.0},
        {.frequencyMHz = 148.0, .thetaDegrees = 90.0, .phiDegrees = 45.0,
            .verticalGainDb = 7.0, .horizontalGainDb = -30.0, .totalGainDb = 7.0},
        {.frequencyMHz = 148.0, .thetaDegrees = 90.0, .phiDegrees = 225.0,
            .verticalGainDb = -3.0, .horizontalGainDb = -30.0, .totalGainDb = -3.0},
    };
    const auto directionalFrequencyMetrics = necwb::analysis::radiationFrequencyMetrics(
        directionalSweep.radiation, necwb::analysis::RadiationComponent::Total, 90.0, 0.0);
    expect(directionalFrequencyMetrics.size() == 2
            && directionalFrequencyMetrics.front().frequencyMHz == 144.0
            && directionalFrequencyMetrics.front().forwardGainDb
            && *directionalFrequencyMetrics.front().forwardGainDb == 8.0
            && directionalFrequencyMetrics.front().frontToBackDb
            && *directionalFrequencyMetrics.front().frontToBackDb == 20.0
            && directionalFrequencyMetrics.back().frontToRearDb
            && *directionalFrequencyMetrics.back().frontToRearDb == 8.0,
        "shared radiation frequency metrics retain gain, F/B, and F/R");

    const auto trackedCutMetrics = necwb::analysis::radiationTrackedCutFrequencyMetrics(
        directionalSweep.radiation, necwb::analysis::RadiationComponent::Total,
        necwb::analysis::DirectionalEvaluationMode::StrongestInAzimuthCut, 90.0);
    expect(trackedCutMetrics.size() == 2
            && trackedCutMetrics.front().forwardGainDb
            && *trackedCutMetrics.front().forwardGainDb == 8.0
            && trackedCutMetrics.front().forwardPhiDegrees
            && *trackedCutMetrics.front().forwardPhiDegrees == 0.0
            && trackedCutMetrics.back().forwardGainDb
            && *trackedCutMetrics.back().forwardGainDb == 7.0
            && trackedCutMetrics.back().forwardPhiDegrees
            && *trackedCutMetrics.back().forwardPhiDegrees == 45.0
            && trackedCutMetrics.back().frontToBackDb
            && *trackedCutMetrics.back().frontToBackDb == 10.0,
        "tracked azimuth-cut metrics select the strongest sampled lobe per frequency");
    const std::array elevatedAzimuthCut{
        necwb::analysis::RadiationSample{.frequencyMHz = 14.2, .thetaDegrees = 55.0,
            .phiDegrees = 0.0, .totalGainDb = 6.0},
        necwb::analysis::RadiationSample{.frequencyMHz = 14.2, .thetaDegrees = 55.0,
            .phiDegrees = 180.0, .totalGainDb = -9.0},
    };
    const auto elevatedCutMetrics = necwb::analysis::radiationTrackedCutFrequencyMetrics(
        elevatedAzimuthCut, necwb::analysis::RadiationComponent::Total,
        necwb::analysis::DirectionalEvaluationMode::StrongestInAzimuthCut, 55.0);
    expect(elevatedCutMetrics.size() == 1
            && elevatedCutMetrics.front().frontToBackDb
            && *elevatedCutMetrics.front().frontToBackDb == 15.0,
        "tracked azimuth-cut F/B uses the opposite azimuth at the same theta");
    // A stronger lobe in another vertical plane must not be taken as the elevation-cut peak.
    const std::array twoElevationCuts{
        necwb::analysis::RadiationSample{.frequencyMHz = 14.2, .thetaDegrees = 60.0,
            .phiDegrees = 30.0, .totalGainDb = 5.0},
        necwb::analysis::RadiationSample{.frequencyMHz = 14.2, .thetaDegrees = -60.0,
            .phiDegrees = 30.0, .totalGainDb = 3.0},
        necwb::analysis::RadiationSample{.frequencyMHz = 14.2, .thetaDegrees = 60.0,
            .phiDegrees = 120.0, .totalGainDb = 9.0, .patternIndex = 1},
    };
    const auto elevationCutMetrics = necwb::analysis::radiationTrackedCutFrequencyMetrics(
        twoElevationCuts, necwb::analysis::RadiationComponent::Total,
        necwb::analysis::DirectionalEvaluationMode::StrongestInElevationCut, 30.0);
    expect(elevationCutMetrics.size() == 1 && elevationCutMetrics.front().forwardGainDb
            && *elevationCutMetrics.front().forwardGainDb == 5.0
            && elevationCutMetrics.front().forwardPhiDegrees
            && *elevationCutMetrics.front().forwardPhiDegrees == 30.0,
        "tracked elevation-cut metrics consider only the requested vertical plane");
    // The elevation cut spans theta -90..90 at one phi; negative theta is the opposite azimuth,
    // so an elevated lobe's back sample is in the same cut.
    const std::array elevatedElevationCut{
        necwb::analysis::RadiationSample{.frequencyMHz = 14.2, .thetaDegrees = 45.0,
            .phiDegrees = 30.0, .totalGainDb = 6.0},
        necwb::analysis::RadiationSample{.frequencyMHz = 14.2, .thetaDegrees = -45.0,
            .phiDegrees = 30.0, .totalGainDb = -4.0},
        necwb::analysis::RadiationSample{.frequencyMHz = 14.2, .thetaDegrees = 0.0,
            .phiDegrees = 30.0, .totalGainDb = 1.0},
    };
    const auto elevatedElevationMetrics = necwb::analysis::radiationTrackedCutFrequencyMetrics(
        elevatedElevationCut, necwb::analysis::RadiationComponent::Total,
        necwb::analysis::DirectionalEvaluationMode::StrongestInElevationCut, 30.0);
    expect(elevatedElevationMetrics.size() == 1
            && elevatedElevationMetrics.front().frontToBackDb
            && std::abs(*elevatedElevationMetrics.front().frontToBackDb - 10.0) < 1.0e-9,
        "tracked elevation-cut F/B uses the opposite azimuth at the same elevation");
    auto trackedObjective = directionalObjective;
    trackedObjective.kind = necwb::analysis::OptimizationObjectiveKind::PerCriterion;
    trackedObjective.directionalEvaluationMode =
        necwb::analysis::DirectionalEvaluationMode::StrongestInAzimuthCut;
    const auto trackedScore = necwb::analysis::evaluateOptimizationObjective(
        directionalSweep, trackedObjective);
    expect(trackedScore && trackedScore->frequencyMetrics.size() == 2
            && trackedScore->frequencyMetrics.back().forwardGainDb
            && *trackedScore->frequencyMetrics.back().forwardGainDb == 7.0
            && trackedScore->frequencyMetrics.back().forwardThetaDegrees
            && *trackedScore->frequencyMetrics.back().forwardThetaDegrees == 90.0
            && trackedScore->frequencyMetrics.back().forwardPhiDegrees
            && *trackedScore->frequencyMetrics.back().forwardPhiDegrees == 45.0,
        "optimization objectives retain the direction selected by tracked cuts");
    auto directionalMinimax = directionalObjective;
    directionalMinimax.kind = necwb::analysis::OptimizationObjectiveKind::WorstPointAcrossFrequencies;
    directionalMinimax.swrWeight = 1.0;
    const auto sweepScore = necwb::analysis::evaluateOptimizationObjective(
        directionalSweep, directionalMinimax);
    expect(sweepScore && sweepScore->evaluationFrequencyMHz == 148.0
            && sweepScore->feedpoint && sweepScore->feedpoint->frequencyMHz == 148.0
            && sweepScore->forwardGainDb && *sweepScore->forwardGainDb == 5.0
            && sweepScore->forwardGainFrequencyMHz
            && *sweepScore->forwardGainFrequencyMHz == 148.0
            && sweepScore->frontToBackDb && *sweepScore->frontToBackDb == 10.0
            && sweepScore->frontToBackFrequencyMHz
            && *sweepScore->frontToBackFrequencyMHz == 148.0
            && sweepScore->frequencyMetrics.size() == 2
            && sweepScore->frequencyMetrics.front().frequencyMHz == 144.0
            && sweepScore->frequencyMetrics.front().forwardGainDb
            && *sweepScore->frequencyMetrics.front().forwardGainDb == 8.0
            && sweepScore->frequencyMetrics.front().frontToBackDb
            && *sweepScore->frequencyMetrics.front().frontToBackDb == 20.0
            && sweepScore->forwardGainSummary
            && sweepScore->forwardGainSummary->minimumFrequencyMHz == 148.0
            && sweepScore->forwardGainSummary->maximumFrequencyMHz == 144.0
            && std::abs(sweepScore->score - 1.0 / 6.0) < 1.0e-12,
        "directional minimax retains raw per-frequency metrics and extrema frequencies");
    auto frontToRearMinimax = directionalMinimax;
    frontToRearMinimax.swrWeight = 0.0;
    frontToRearMinimax.forwardGainWeight = 0.0;
    frontToRearMinimax.frontToBackWeight = 0.0;
    frontToRearMinimax.frontToRearWeight = 1.0;
    const auto frontToRearSweepScore = necwb::analysis::evaluateOptimizationObjective(
        directionalSweep, frontToRearMinimax);
    // F/R is 20 dB at 144 MHz and 8 dB at 148 MHz; the side samples are not rear.
    expect(frontToRearSweepScore && frontToRearSweepScore->frontToRearDb
            && *frontToRearSweepScore->frontToRearDb == 8.0
            && frontToRearSweepScore->frontToRearFrequencyMHz
            && *frontToRearSweepScore->frontToRearFrequencyMHz == 148.0,
        "directional minimax retains the lowest F/R across frequencies");
    auto directionalAverage = frontToRearMinimax;
    directionalAverage.kind =
        necwb::analysis::OptimizationObjectiveKind::AverageAcrossFrequencies;
    const auto averageDirectionalScore = necwb::analysis::evaluateOptimizationObjective(
        directionalSweep, directionalAverage);
    expect(averageDirectionalScore && averageDirectionalScore->frontToRearDb
            && *averageDirectionalScore->frontToRearDb == 14.0
            && std::abs(averageDirectionalScore->score - (-1.4)) < 1.0e-12
            && averageDirectionalScore->frontToRearSummary
            && averageDirectionalScore->frontToRearSummary->minimum == 8.0
            && averageDirectionalScore->frontToRearSummary->average == 14.0
            && averageDirectionalScore->frontToRearSummary->maximum == 20.0,
        "directional average objective reports mean F/R and range statistics");

    auto perCriterionGain = necwb::analysis::OptimizationObjectiveSpec{};
    perCriterionGain.swrWeight = 0.0;
    perCriterionGain.forwardGainWeight = 1.0;
    perCriterionGain.forwardGainAggregation =
        necwb::analysis::OptimizationAggregation::Minimum;
    const auto minimumGainScore = necwb::analysis::evaluateOptimizationObjective(
        directionalSweep, perCriterionGain);
    expect(minimumGainScore && minimumGainScore->forwardGainDb
            && *minimumGainScore->forwardGainDb == 5.0
            && std::abs(minimumGainScore->score - (-0.5)) < 1.0e-12,
        "per-criterion gain defaults to maximizing the minimum across frequencies");
    perCriterionGain.forwardGainGoal = necwb::analysis::OptimizationGoal::Minimize;
    perCriterionGain.forwardGainAggregation =
        necwb::analysis::OptimizationAggregation::Maximum;
    const auto unusualGainScore = necwb::analysis::evaluateOptimizationObjective(
        directionalSweep, perCriterionGain);
    expect(unusualGainScore && unusualGainScore->forwardGainDb
            && *unusualGainScore->forwardGainDb == 8.0
            && std::abs(unusualGainScore->score - 0.8) < 1.0e-12,
        "gain can use non-default goals without a separate optimizer algorithm");

    const std::array directionalFrequencies{144.0, 148.0};
    const auto directionalSweepDeck = necwb::analysis::prepareDirectionalOptimizationInput(
        "GW 1 3 0 0 0 1 0 0 .001\nGE 0\nFR 0 1 0 0 146 0\nEN\n",
        directionalFrequencies, 90.0, 0.0, true);
    expect(directionalSweepDeck.find("FR 0 1 0 0 144 0") != std::string::npos
            && directionalSweepDeck.find("FR 0 1 0 0 148 0") != std::string::npos
            && directionalSweepDeck.find("FR 0 1 0 0 144 0\nXQ 0\nRP")
                != std::string::npos
            && directionalSweepDeck.find("FR 0 1 0 0 148 0\nXQ 0\nRP")
                != std::string::npos
            && std::count(directionalSweepDeck.begin(), directionalSweepDeck.end(), '\n') >= 9,
        "directional optimization deck executes exact front/back requests at every study frequency");

    const auto azimuthCutDeck = necwb::analysis::prepareDirectionalCutOptimizationInput(
        "GW 1 3 0 0 0 1 0 0 .001\nGE 0\nFR 0 1 0 0 146 0\nEN\n",
        directionalFrequencies,
        necwb::analysis::DirectionalEvaluationMode::StrongestInAzimuthCut,
        55.0);
    expect(azimuthCutDeck.find("RP 0 1 72 1000 55 0 0 5") != std::string::npos
            && azimuthCutDeck.find("RP 0 1 72 1000 125 0 0 5") == std::string::npos
            && std::count(azimuthCutDeck.begin(), azimuthCutDeck.end(), '\n') >= 7,
        "azimuth tracking uses one complete fixed-theta cut at every frequency");
    const auto azimuthRequirements =
        necwb::analysis::optimizationRadiationRequirements(azimuthCutDeck);
    expect(azimuthRequirements.size() == 2
            && azimuthRequirements[0].frequencyMHz == 144.0
            && azimuthRequirements[1].frequencyMHz == 148.0
            && azimuthRequirements[0].patternIndex == 0
            && azimuthRequirements[1].patternIndex == 0
            && azimuthRequirements[0].sampleCount == 72
            && azimuthRequirements[0].directionFingerprint
                == azimuthRequirements[1].directionFingerprint,
        "optimization radiation requirements preserve each generated azimuth cut grid");
    const auto elevationCutDeck = necwb::analysis::prepareDirectionalCutOptimizationInput(
        "GW 1 3 0 0 0 1 0 0 .001\nGE 0\nEN\n",
        directionalFrequencies,
        necwb::analysis::DirectionalEvaluationMode::StrongestInElevationCut,
        30.0);
    expect(elevationCutDeck.find("RP 0 37 1 1000 -90 30 5 0") != std::string::npos,
        "elevation tracking requests a complete fixed-phi cut");
    const auto elevationRequirements =
        necwb::analysis::optimizationRadiationRequirements(elevationCutDeck);
    expect(elevationRequirements.size() == 2
            && elevationRequirements[0].sampleCount == 37
            && elevationRequirements[0].directionFingerprint
                == elevationRequirements[1].directionFingerprint
            && elevationRequirements[0].directionFingerprint
                != azimuthRequirements[0].directionFingerprint,
        "optimization radiation requirements distinguish elevation and azimuth grids");

    const auto elevatedBackDeck = necwb::analysis::prepareDirectionalOptimizationInput(
        "GW 1 3 0 0 0 1 0 0 .001\nGE 0\nEN\n",
        directionalFrequencies, 60.0, 30.0, true, false);
    expect(elevatedBackDeck.find("RP 0 1 1 1000 60 210") != std::string::npos
            && elevatedBackDeck.find("RP 0 1 1 1000 120") == std::string::npos,
        "specified-direction F/B requests the same elevation at the opposite azimuth");

    const auto specifiedRearDeck = necwb::analysis::prepareDirectionalOptimizationInput(
        "GW 1 3 0 0 0 1 0 0 .001\nGE 0\nEN\n",
        directionalFrequencies, 90.0, 0.0, true, true);
    const auto specifiedRearRequirements =
        necwb::analysis::optimizationRadiationRequirements(specifiedRearDeck);
    expect(specifiedRearRequirements.size() == 76
            && specifiedRearRequirements[0].frequencyMHz == 144.0
            && specifiedRearRequirements[0].patternIndex == 0
            && specifiedRearRequirements[37].patternIndex == 37
            && specifiedRearRequirements[38].frequencyMHz == 148.0
            && specifiedRearRequirements[38].patternIndex == 0
            && std::ranges::all_of(specifiedRearRequirements,
                [](const auto& requirement) { return requirement.sampleCount == 1; }),
        "specified-direction F/R requirements retain every rear-region request per frequency");
    const auto changedGeometryRearDeck =
        necwb::analysis::prepareDirectionalOptimizationInput(
            "GW 1 3 0 0 0 2 0 0 .001\nGE 0\nEN\n",
            directionalFrequencies, 90.0, 0.0, true, true);
    expect(necwb::analysis::optimizationRadiationRequirements(changedGeometryRearDeck)
            == specifiedRearRequirements,
        "candidate geometry changes do not alter the required directional sample grid");

    const auto maximumGainDeck = necwb::analysis::prepareMaximumGainSearchInput(
        "GW 1 3 0 0 0 1 0 0 .001\nGE 0\nFR 0 3 0 0 14 .1\n"
        "XQ 0\nRP 0 1 1 1000 90 0 0 0\nEN\n",
        14.2, true);
    const auto maximumGainSetup = necwb::nec::NecSetupConverter{}.convert(
        necwb::nec::NecParser{}.parse(maximumGainDeck));
    expect(maximumGainSetup.frequency && maximumGainSetup.frequency->count == 1
            && std::abs(maximumGainSetup.frequency->startMHz - 14.2) < 1.0e-12
            && maximumGainSetup.executionRequest.has_value()
            && maximumGainSetup.radiationPatterns.size() == 1
            && maximumGainSetup.radiationPatterns.front().thetaCount == 19
            && maximumGainSetup.radiationPatterns.front().phiCount == 72
            && maximumGainSetup.radiationPatterns.front().thetaStep == 5.0
            && maximumGainSetup.radiationPatterns.front().phiStep == 5.0,
        "maximum-gain search replaces authored requests with a one-frequency hemisphere grid");
    const auto freeSpaceMaximumGainDeck = necwb::analysis::prepareMaximumGainSearchInput(
        "GW 1 3 0 0 0 1 0 0 .001\nGE 0\nEN\n", 28.5, false);
    const auto freeSpaceMaximumGainSetup = necwb::nec::NecSetupConverter{}.convert(
        necwb::nec::NecParser{}.parse(freeSpaceMaximumGainDeck));
    expect(freeSpaceMaximumGainSetup.radiationPatterns.size() == 1
            && freeSpaceMaximumGainSetup.radiationPatterns.front().thetaCount == 37
            && freeSpaceMaximumGainSetup.radiationPatterns.front().phiCount == 72,
        "maximum-gain search covers the full sphere for a free-space model");

    // Every request builder keeps the deck's other cards, in order and as written, and its
    // line endings and final newline, with or without EN.
    const std::array studyFrequencies{14.2, 14.0};
    struct Builder {
        const char* name;
        std::function<std::string(std::string_view)> build;
        long frequencies, executions, patterns;
        // Writes the model's FR sweep again rather than dropping it.
        bool keepsSweep{false};
    };
    const std::array builders{
        Builder{"explicit-frequency", [&](std::string_view deck) {
            return necwb::analysis::prepareExplicitFrequencyInput(deck, studyFrequencies); }, 2, 2, 0},
        Builder{"directional", [&](std::string_view deck) {
            return necwb::analysis::prepareDirectionalOptimizationInput(
                deck, studyFrequencies, 90.0, 0.0, true); }, 2, 2, 4},
        Builder{"directional-cut", [&](std::string_view deck) {
            return necwb::analysis::prepareDirectionalCutOptimizationInput(deck, studyFrequencies,
                necwb::analysis::DirectionalEvaluationMode::StrongestInAzimuthCut, 90.0); }, 2, 2, 2},
        Builder{"maximum-gain", [](std::string_view deck) {
            return necwb::analysis::prepareMaximumGainSearchInput(deck, 14.1, false); }, 1, 1, 1},
        Builder{"radiation-frequencies", [&](std::string_view deck) {
            necwb::analysis::FrequencyPlan plan;
            plan.mode = necwb::analysis::FrequencyPlanMode::Explicit;
            plan.pointsMHz.assign(studyFrequencies.begin(), studyFrequencies.end());
            return necwb::analysis::prepareSolverInput(deck,
                necwb::nec::NecSetupConverter{}.convert(necwb::nec::NecParser{}.parse(deck)), plan); },
            3, 1, 2, true},
    };
    const std::vector<std::string> authored{"CM rewrite", "CE", "GW 1 3 0 0 0 1 0 0 .001", "GE 0",
        "EX 0 1 2 0 1 0", "FR 0 3 0 0 14 .1", "LD 5 1 0 0 5.8e7", "XQ 0", "RP 0 1 1 1000 90 0 0 0"};
    for (const auto& builder : builders) {
        for (const std::string ending : {"\n", "\r\n"}) {
            for (const auto finalEnding : {true, false}) {
                for (const auto withEnd : {true, false}) {
                    auto lines = authored;
                    if (withEnd) lines.emplace_back("EN");
                    std::string deck;
                    for (std::size_t index = 0; index < lines.size(); ++index)
                        deck += lines[index] + (index + 1 < lines.size() || finalEnding ? ending : "");
                    const auto output = builder.build(deck);
                    const auto crlf = ending == "\r\n";
                    const auto returns = std::count(output.begin(), output.end(), '\r');
                    const auto endingsKept = output.ends_with(ending) == finalEnding
                        && returns == (crlf ? std::count(output.begin(), output.end(), '\n') : 0);
                    std::vector<std::string> kept;
                    long frequencies = 0, executions = 0, patterns = 0;
                    std::istringstream stream(output);
                    for (std::string line; std::getline(stream, line);) {
                        if (line.ends_with('\r')) line.pop_back();
                        if (line.starts_with("FR")) ++frequencies;
                        else if (line.starts_with("XQ")) ++executions;
                        else if (line.starts_with("RP")) ++patterns;
                        else kept.push_back(line);
                    }
                    auto others = std::vector<std::string>{"CM rewrite", "CE",
                        "GW 1 3 0 0 0 1 0 0 .001", "GE 0", "EX 0 1 2 0 1 0", "LD 5 1 0 0 5.8e7"};
                    if (withEnd) others.emplace_back("EN");
                    const auto requestsLast = withEnd
                        ? output.find("EN") > output.rfind("FR") && output.find("EN") > output.rfind("XQ")
                        : output.rfind("LD") < output.find("FR");
                    expect(endingsKept && kept == others && requestsLast
                            && (output.find("FR 0 3 0 0 14") == std::string::npos) != builder.keepsSweep
                            && frequencies == builder.frequencies && executions == builder.executions
                            && patterns == builder.patterns,
                        builder.name);
                }
            }
        }
    }
}

void testAdaptiveSearch()
{
    necwb::analysis::AdaptiveVectorSearch vectorSearch({
        {{0.0, 10.0, 0.1}, {100.0, 200.0, 1.0}}, 15, 0.001});
    const auto initialVectors = vectorSearch.initialCandidates();
    expect(initialVectors.size() == 5
            && initialVectors.front().values == std::vector<double>({5.0, 150.0})
            && initialVectors[1].values == std::vector<double>({0.0, 150.0})
            && initialVectors[4].values == std::vector<double>({5.0, 200.0}),
        "multi-variable adaptive search samples the center and each variable boundary");
    for (const auto& candidate : initialVectors) {
        const auto score = std::pow(candidate.values[0] - 4.0, 2.0)
            + std::pow((candidate.values[1] - 140.0) / 10.0, 2.0);
        vectorSearch.record(candidate.values, score);
    }
    const auto refinedVectors = vectorSearch.nextCandidates();
    expect(!refinedVectors.empty()
            && std::ranges::all_of(refinedVectors, [](const auto& candidate) {
                return candidate.values.size() == 2;
            }),
        "multi-variable adaptive search proposes bounded coordinate refinements");

    necwb::analysis::AdaptiveVectorSearch boundarySearch({
        {{13.537, 20.305, 0.01}}, 21, 0.001});
    const auto boundaryInitial = boundarySearch.initialCandidates();
    boundarySearch.record(boundaryInitial[0].values, 25.0);
    boundarySearch.record(boundaryInitial[1].values, 30.0);
    boundarySearch.record(boundaryInitial[2].values, 18.983);
    const auto boundaryRoundOne = boundarySearch.nextCandidates();
    expect(boundaryRoundOne.size() == 1,
        "adaptive boundary refinement tests the remaining interior direction");
    boundarySearch.record(boundaryRoundOne.front().values, 20.155);
    const auto boundaryRoundTwo = boundarySearch.nextCandidates();
    expect(boundaryRoundTwo.size() == 1,
        "adaptive boundary refinement requires two completed stagnant rounds");
    boundarySearch.record(boundaryRoundTwo.front().values, 19.500);
    expect(boundarySearch.nextCandidates().empty()
            && boundarySearch.stopReason()
                == necwb::analysis::AdaptiveStopReason::ScoreTolerance
            && boundarySearch.scoreImprovements() == std::vector<double>({0.0, 0.0}),
        "adaptive boundary convergence reports unchanged best-score improvements");

    // The other stop reasons, for one variable as a single-variable study runs them.
    necwb::analysis::AdaptiveVectorSearch limited({{{0.0, 10.0, 0.1}}, 3, 0.001});
    for (const auto& candidate : limited.initialCandidates())
        limited.record(candidate.values, candidate.values.front());
    expect(limited.nextCandidates().empty()
            && limited.stopReason() == necwb::analysis::AdaptiveStopReason::MaximumEvaluations,
        "adaptive search obeys its solver-evaluation budget");
    necwb::analysis::AdaptiveVectorSearch resolved({{{0.0, 1.0, 0.3}}, 12, 0.001});
    for (const auto& candidate : resolved.initialCandidates())
        resolved.record(candidate.values, std::pow(candidate.values.front() - 0.4, 2.0));
    expect(resolved.nextCandidates().empty()
            && resolved.stopReason() == necwb::analysis::AdaptiveStopReason::ParameterTolerance,
        "adaptive search stops once its step is below the variable tolerance");
    necwb::analysis::AdaptiveVectorSearch failed({{{0.0, 10.0, 0.1}}, 12, 0.001});
    for (const auto& candidate : failed.initialCandidates())
        failed.record(candidate.values, std::nullopt);
    expect(failed.nextCandidates().empty()
            && failed.stopReason() == necwb::analysis::AdaptiveStopReason::NoSuccessfulCandidate,
        "adaptive search reports when no candidate produced an objective score");
}

void testNelderMeadSearch()
{
    necwb::analysis::NelderMeadSearch search({
        {{.initial = 8.0, .minimum = 0.0, .maximum = 10.0, .tolerance = 0.001},
            {.initial = 2.0, .minimum = -5.0, .maximum = 5.0, .tolerance = 0.001}},
        100,
        1.0e-8,
    });
    auto bestScore = std::numeric_limits<double>::infinity();
    const auto evaluate = [&search, &bestScore](const auto& proposal) {
        const auto score = std::pow(proposal.values[0] - 3.0, 2.0)
            + std::pow(proposal.values[1] + 1.0, 2.0);
        bestScore = std::min(bestScore, score);
        search.record(proposal.values, score);
    };
    const auto initial = search.initialCandidates();
    expect(initial.size() == 3 && initial.front().values == std::vector<double>({8.0, 2.0}),
        "Nelder-Mead creates one bounded simplex vertex per variable plus the initial point");
    for (const auto& proposal : initial) evaluate(proposal);
    while (const auto proposal = search.nextCandidate()) evaluate(*proposal);
    expect(bestScore < 1.0e-3,
        "Nelder-Mead converges near the minimum of a bounded two-variable objective");
    expect(search.evaluationCount() <= 100 && search.iteration() > 0,
        "Nelder-Mead tracks iterations and obeys its evaluation budget");
    expect(search.stopReason() != necwb::analysis::NelderMeadStopReason::None,
        "Nelder-Mead reports an explicit stopping reason");

    necwb::analysis::NelderMeadSearch failed({
        {{.initial = 0.5, .minimum = 0.0, .maximum = 1.0, .tolerance = 0.01}}, 8, 0.001});
    for (const auto& proposal : failed.initialCandidates())
        failed.record(proposal.values, std::nullopt);
    expect(!failed.nextCandidate()
            && failed.stopReason() == necwb::analysis::NelderMeadStopReason::NoSuccessfulCandidate,
        "Nelder-Mead stops when its initial simplex has no successful candidates");
}

void testDifferentialEvolutionSearch()
{
    const necwb::analysis::DifferentialEvolutionSettings settings{
        {{.initial = 4.0, .minimum = -5.0, .maximum = 5.0, .tolerance = 0.0001},
            {.initial = 4.0, .minimum = -5.0, .maximum = 5.0, .tolerance = 0.0001}},
        12,
        40,
        0.8,
        0.9,
        0.0,
        100,
        12345u,
    };
    necwb::analysis::DifferentialEvolutionSearch first(settings);
    necwb::analysis::DifferentialEvolutionSearch second(settings);
    const auto objective = [](const std::vector<double>& values) {
        return std::pow(values[0] - 1.5, 2.0) + std::pow(values[1] + 2.0, 2.0);
    };
    auto bestScore = std::numeric_limits<double>::infinity();
    const auto recordPair = [&](const auto& firstProposal, const auto& secondProposal) {
        expect(firstProposal.values == secondProposal.values,
            "Differential evolution reproduces candidate proposals for a fixed seed");
        for (auto index = std::size_t{}; index < firstProposal.values.size(); ++index) {
            expect(firstProposal.values[index] >= settings.variables[index].minimum
                    && firstProposal.values[index] <= settings.variables[index].maximum,
                "Differential evolution keeps every proposal within variable bounds");
        }
        const auto score = objective(firstProposal.values);
        bestScore = std::min(bestScore, score);
        first.record(firstProposal.values, score);
        second.record(secondProposal.values, score);
    };
    const auto firstInitial = first.initialCandidates();
    const auto secondInitial = second.initialCandidates();
    expect(firstInitial.size() == 12 && secondInitial.size() == firstInitial.size()
            && firstInitial.front().values == std::vector<double>({4.0, 4.0}),
        "Differential evolution creates a bounded seeded population including the current model");
    for (auto index = std::size_t{}; index < firstInitial.size(); ++index)
        recordPair(firstInitial[index], secondInitial[index]);
    while (const auto firstProposal = first.nextCandidate()) {
        const auto secondProposal = second.nextCandidate();
        expect(secondProposal.has_value(),
            "Differential evolution seeded runs have matching lengths");
        if (!secondProposal) break;
        recordPair(*firstProposal, *secondProposal);
    }
    expect(!second.nextCandidate(),
        "Differential evolution seeded runs stop together");
    expect(bestScore < 0.1,
        "Differential evolution approaches a bounded two-variable objective minimum");
    expect(first.evaluationCount() <= settings.populationSize
            * (settings.maximumGenerations + 1)
            && first.generation() > 0,
        "Differential evolution tracks generations and obeys its evaluation budget");
    expect(first.stopReason() != necwb::analysis::DifferentialEvolutionStopReason::None,
        "Differential evolution reports an explicit stopping reason");

    necwb::analysis::DifferentialEvolutionSearch failed({
        {{.initial = 0.5, .minimum = 0.0, .maximum = 1.0, .tolerance = 0.01}},
        4, 5, 0.8, 0.9, 0.001, 3, 7u});
    for (const auto& proposal : failed.initialCandidates())
        failed.record(proposal.values, std::nullopt);
    expect(!failed.nextCandidate()
            && failed.stopReason()
                == necwb::analysis::DifferentialEvolutionStopReason::NoSuccessfulCandidate,
        "Differential evolution stops when its initial population has no successful candidates");
}

void testFrequencyPlans()
{
    const necwb::analysis::FrequencyPlan plan{
        .mode = necwb::analysis::FrequencyPlanMode::Explicit,
        .pointsMHz = {21.2, 7.15, 7.15, -1.0},
        .ranges = {{14.0, 14.1, 0.05}, {10.15, 10.1, 0.01}},
    };
    const auto points = necwb::analysis::frequencyPlanPoints(plan);
    expect(points.size() == 5 && points[0] == 7.15 && points[1] == 14.0
            && std::abs(points[2] - 14.05) < 1.0e-12
            && points[3] == 14.1 && points[4] == 21.2,
        "frequency plans combine, sort, and deduplicate points and valid ranges");

    const auto& presets = necwb::analysis::amateurBandPresets();
    const auto fortyMeters = std::ranges::find(presets, std::string_view{"40 m"},
        &necwb::analysis::AmateurBandPreset::name);
    expect(fortyMeters != presets.end() && fortyMeters->startMHz == 7.0
            && fortyMeters->endMHz == 7.3 && fortyMeters->stepMHz > 0.0,
        "amateur-band presets provide an editable 40-meter evaluation range");
}

void testNetworkDefinitions()
{
    const std::string geometry =
        "GW 1 9 0 0 0 0 0 1 .001\nGW 2 9 1 0 0 1 0 1 .001\nGE 0\n";
    const auto document = necwb::nec::NecParser{}.parse(geometry
        + "NT 1 5 2 5 .01 -.02 0 .003 1e10\nTL 1 2 2 2 50\n"
          "EX 0 1 5 0 1 0\nFR 0 1 0 0 14 0\nEN\n");
    const auto setup = necwb::nec::NecSetupConverter{}.convert(document);
    expect(setup.networks.size() == 1 && setup.networks[0].wireTag1 == 1
            && setup.networks[0].segment1 == 5 && setup.networks[0].wireTag2 == 2
            && setup.networks[0].segment2 == 5 && setup.networks[0].y11Real == 0.01
            && setup.networks[0].y11Imaginary == -0.02 && setup.networks[0].y12Imaginary == 0.003
            && setup.networks[0].y22Real == 1e10 && setup.networks[0].y22Imaginary == 0.0
            && setup.networks[0].sourceLine == 4,
        "structured setup reads NT ports and admittances, with omitted fields as zero");
    expect(setup.networks[0].group == 0 && setup.transmissionLines.size() == 1
            && setup.transmissionLines[0].group == 0 && setup.networkClearLines.empty(),
        "adjacent NT and TL cards form one network group");
    expect(necwb::nec::NecWriter{}.writeNetworkCard(setup.networks[0])
            == "NT 1 5 2 5 0.01 -0.02 0 0.003 10000000000 0",
        "network definitions write canonical NT cards");
    expect(necwb::nec::NecModelChecker{}.check(document).errorCount() == 0,
        "valid NT cards pass model checking");

    // NEC-2 user guide, NT card I2 and notes; nec2c main.c "nt" & "tl" case.
    const auto groups = necwb::nec::NecSetupConverter{}.convert(necwb::nec::NecParser{}.parse(
        geometry + "TL 1 2 2 2 50\nEX 0 1 5 0 1 0\nNT 0 -1\nPT -1\nNT 1 3 2 3 .01\n"
                   "TL 1 4 2 4 50\nXQ\nTL 0 -1\nFR 0 1 0 0 14 0\nNT 1 6 2 6 .01\n"
                   "NT 0 -1\nEN\n"));
    expect(groups.networkClearLines == std::vector<std::size_t>{6, 11},
        "segment -1 on the first NT or TL card of a group only clears earlier networks");
    expect(groups.transmissionLines.size() == 2 && groups.transmissionLines[0].group == 0
            && groups.transmissionLines[1].group == 1 && groups.networks.size() == 2
            && groups.networks[0].group == 1 && groups.networks[1].group == 3,
        "network groups start after any card but PT, and a clear card opens its group");

    const auto badReference = necwb::nec::NecModelChecker{}.check(necwb::nec::NecParser{}.parse(
        geometry + "NT 1 10 2 5 .01\nNT 3 1 2 5 .01\nNT 0 19 2 5 .01\nNT 1 0 2 5 .01\n"
                   "EX 0 1 5 0 1 0\nFR 0 1 0 0 14 0\nEN\n"));
    expect(std::ranges::count_if(badReference.diagnostics, [](const auto& diagnostic) {
            return diagnostic.message == "NT port references an invalid wire or segment";
        }) == 4,
        "NT ports beyond a wire, on a missing tag, past the absolute count, or at 0 are errors");
    const auto clears = necwb::nec::NecModelChecker{}.check(necwb::nec::NecParser{}.parse(
        geometry + "EX 0 1 5 0 1 0\nNT 0 -1\nNT 1 3 2 3 .01\nXQ\nTL 0 -1\n"
                   "FR 0 1 0 0 14 0\nXQ\nEN\n"));
    expect(clears.errorCount() == 0, "NT and TL clear cards pass model checking");
    const auto misplaced = necwb::nec::NecModelChecker{}.check(necwb::nec::NecParser{}.parse(
        geometry + "EX 0 1 5 0 1 0\nNT 1 3 2 3 .01\nNT 0 -1\nTL 0 -1\n"
                   "FR 0 1 0 0 14 0\nEN\n"));
    expect(std::ranges::count_if(misplaced.diagnostics, [](const auto& diagnostic) {
            return diagnostic.message.find("segment -1 clears earlier networks and lines only "
                       "on the first") != std::string::npos;
        }) == 2,
        "segment -1 inside a network group is an error for NT and TL");

    const auto insertion = necwb::nec::NecParser{}.parse(geometry
        + "TL 1 2 2 2 50\nNT 1 3 2 3 .01\nEX 0 1 5 0 1 0\nFR 0 1 0 0 14 0\nEN\n");
    expect(necwb::nec::networkCardInsertionIndex(insertion) == std::optional<std::size_t>{5}
            && !necwb::nec::networkCardInsertionIndex(necwb::nec::NecParser{}.parse(
                geometry + "EX 0 1 5 0 1 0\nEN\n")),
        "a new NT or TL card goes right after the last NT/TL card, or nowhere special");
    // New EX, LD, TL and NT cards go with the others, before FR and RP; in a deck with none
    // they follow GE. Inserted anywhere later, the run ignores them.
    {
        const std::string yagi = "CM yagi\nCE\nCM numbers as the solver gets them\nGW 1 31 0 -0.51 0 0 0.51 0 0.003\n"
            "GW 2 31 0.5 0.485 0 0.5 -0.485 0 0.003\nGW 3 31 0.85 -0.43 0 0.85 0.43 0 0.003\n"
            "GE 0\nEX 0 2 16 0 1 0\nFR 0 41 0 0 144 0.1\nRP 0 37 73 1000 0 0 5 5\nEN\n";
        const auto findings = [](const std::string& source) {
            const auto result = necwb::nec::NecModelChecker{}.check(necwb::nec::NecParser{}.parse(source));
            return result.errorCount() + result.warningCount();
        };
        const auto baseline = findings(yagi);
        auto placed = true;
        for (const auto& [kind, card] : std::initializer_list<std::pair<necwb::nec::NecCardKind, std::string>>{
                 {necwb::nec::NecCardKind::TransmissionLine, "TL 1 16 3 16 50 0 0 0 0 0"},
                 {necwb::nec::NecCardKind::Load, "LD 4 1 16 16 50 0 0"},
                 {necwb::nec::NecCardKind::Excitation, "EX 0 3 16 0 1 0"},
                 {necwb::nec::NecCardKind::Network, "NT 1 10 3 10 0.02 0 -0.02 0 0.02 0"}}) {
            const auto document = necwb::nec::NecParser{}.parse(yagi);
            const auto index = necwb::nec::setupCardInsertionIndex(document, kind);
            const auto updated = necwb::nec::insertSourceLine(yagi, index, card);
            placed = placed && updated && index == 8 && findings(*updated) == baseline
                && updated->find(card) < updated->find("FR 0 41");
        }
        const auto bare = necwb::nec::NecParser{}.parse("GW 1 11 0 0 0 1 0 0 0.001\nGE 0\nFR 0 1 0 0 14 0\nEN\n");
        expect(placed && necwb::nec::setupCardInsertionIndex(bare, necwb::nec::NecCardKind::Load) == 2,
            "new EX, LD, TL and NT cards go after the last of them or GE, before FR and RP");
    }
    const auto discarded = necwb::nec::NecModelChecker{}.check(necwb::nec::NecParser{}.parse(
        geometry + "TL 1 2 2 2 50\nNT 1 3 2 3 .01\nEX 0 1 5 0 1 0\nTL 1 4 2 4 50\n"
                   "FR 0 1 0 0 14 0\nXQ\nNT 0 -1\nNT 1 6 2 6 .01\nXQ\nEN\n"));
    const auto discardedLines = [&discarded] {
        std::vector<std::size_t> lines;
        for (const auto& diagnostic : discarded.diagnostics) {
            if (diagnostic.message.find("is discarded before NEC uses it") != std::string::npos)
                lines.push_back(diagnostic.lineNumber);
        }
        return lines;
    }();
    expect(discardedLines == std::vector<std::size_t>{4, 5}
            && std::ranges::any_of(discarded.diagnostics, [](const auto& diagnostic) {
                   return diagnostic.message.starts_with("TL is discarded before NEC uses it: "
                       "the TL card on line 7 starts a new NT/TL group");
               }),
        "NT and TL cards cut off from their group by another card are reported once each, "
        "and a group used by an execution request is not");

    // Forum 558 Ω deck: nec2c keeps both lines across a print/plot control.
    const auto printControlDeck = [](const std::string& between) {
        return "CM 558 ohm line at 5 MHz\nCE\nGW 1 1 0 0 10 0 0 10.1 .001\n"
               "GW 2 1 10 0 10 10 0 10.1 .001\nGE 0\nTL 1 1 2 1 558 0 0 0 .0017921 0\n"
            + between + "\nTL 1 1 2 1 558 0 0 0 0 0\nEX 0 1 1 0 1 0\nFR 0 1 0 0 5 0\nXQ\nEN\n";
    };
    const auto discardWarnings = [](const necwb::nec::ModelCheckResult& result) {
        return std::ranges::count_if(result.diagnostics, [](const auto& diagnostic) {
            return diagnostic.message.find("is discarded before NEC uses it")
                != std::string::npos;
        });
    };
    for (const auto* control : {"PQ 0", "PT 0", "PL 0"}) {
        const auto document = necwb::nec::NecParser{}.parse(printControlDeck(control));
        const auto lines = necwb::nec::NecSetupConverter{}.convert(document).transmissionLines;
        expect(lines.size() == 2 && lines[0].group == lines[1].group
                && discardWarnings(necwb::nec::NecModelChecker{}.check(document)) == 0,
            (std::string(control) + " between TL cards keeps them in one NT/TL group").c_str());
    }
    const auto splitDocument = necwb::nec::NecParser{}.parse(printControlDeck("EX 0 1 1 0 1 0"));
    const auto splitLines = necwb::nec::NecSetupConverter{}.convert(splitDocument).transmissionLines;
    expect(splitLines.size() == 2 && splitLines[0].group != splitLines[1].group
            && discardWarnings(necwb::nec::NecModelChecker{}.check(splitDocument)) == 1,
        "EX between TL cards still starts a new NT/TL group and discards the first line");

    const auto noteCount = [&geometry](const std::string& control) {
        const auto result = necwb::nec::NecModelChecker{}.check(
            necwb::nec::NecParser{}.parse(geometry + control + "EN\n"));
        return std::ranges::count_if(result.diagnostics, [](const auto& diagnostic) {
            return diagnostic.severity == necwb::nec::DiagnosticSeverity::Information
                && diagnostic.message.starts_with("NT admittances are fixed values");
        });
    };
    expect(noteCount("NT 1 5 2 5 0 -.02\nEX 0 1 5 0 1 0\nFR 0 11 0 0 14 .05\n") == 1,
        "an NT deck that sweeps frequency notes fixed admittances");
    expect(noteCount("NT 1 5 2 5 0 -.02\nEX 0 1 5 0 1 0\nFR 0 1 0 0 14 0\nXQ\n"
                     "FR 0 1 0 0 21 0\nXQ\n") == 1,
        "separate FR cards at different frequencies count as a sweep");
    expect(noteCount("NT 1 5 2 5 0 -.02\nEX 0 1 5 0 1 0\nFR 0 1 0 0 14 0\n") == 0,
        "a single-frequency NT deck has no fixed-admittance note");
    expect(noteCount("TL 1 5 2 5 50\nEX 0 1 5 0 1 0\nFR 0 11 0 0 14 .05\n") == 0,
        "a sweep without NT cards has no fixed-admittance note");
}

void testSharedSegmentDescriptions()
{
    const auto describe = [](const std::string& control) {
        const auto document = necwb::nec::NecParser{}.parse(
            "GW 1 11 -5 0 10 5 0 10 .001\nGW 2 1 0 0 1 0 0 1.1 .001\nGE 0\n" + control
            + "FR 0 1 0 0 14 0\nEN\n");
        return necwb::model::describeSharedSegments(
            necwb::nec::NecModelConverter{}.convert(document).model,
            necwb::nec::NecSetupConverter{}.convert(document));
    };
    const auto stub = describe("EX 0 1 6 0 1 0\nTL 1 3 2 1 50 0\nLD 4 2 1 1 300 0\n");
    expect(stub.size() == 1 && stub[0].wireTag == 2 && stub[0].wireSegment == 1
            && stub[0].electricallyShort && stub[0].objects.size() == 2
            && stub[0].description
                == "Wire tag 2, segment 1: TL 1 end 2 connects across this gap. LD 1 (300 Ω) is "
                   "in series inside the segment, so the line sees the load plus this wire's own "
                   "impedance. This wire is only 0.00467 wavelength long at 14 MHz, so its own "
                   "reactance swamps the load.",
        "a load on a TL end's stub is described as in series with the line end");
    const auto feed = describe("EX 0 1 6 0 1 0\nLD 1 1 6 6 50 1e-6\nNT 1 6 2 1 .01\n");
    expect(feed.size() == 1 && !feed[0].electricallyShort
            && feed[0].description
                == "Wire tag 1, segment 6: NT 1 port 1 connects across this gap. EX 1 drives "
                   "the same gap, in parallel with the network. LD 1 (parallel R 50 Ω, L 1 µH) "
                   "is in series inside the segment, so the network sees the load plus this "
                   "wire's own impedance. LD type 1 is a parallel RLC, but the RLC as a whole "
                   "still sits in series in the wire.",
        "a source, network port, and parallel RLC on one segment are described together");
    const auto thevenin = describe("EX 0 1 6 0 1 0\nLD 4 1 6 6 50 -25\n");
    expect(thevenin.size() == 1
            && thevenin[0].description
                == "Wire tag 1, segment 6: EX 1 drives this gap. LD 1 (50 − j25 Ω) is in series "
                   "inside the segment, in series with the source (a Thevenin source impedance).",
        "a load on the source segment is described as a Thevenin source impedance");
    expect(describe("EX 0 1 6 0 1 0\nLD 4 1 3 3 50 0\nLD 5 1 0 0 5.8e7\n").empty(),
        "loads alone on their segments and distributed loads share nothing");
    const auto ranged = describe("EX 0 1 6 0 1 0\nLD 0 1 5 7 10 0 0\n");
    expect(ranged.size() == 1 && ranged[0].wireSegment == 6,
        "a ranged lumped load shares only the segments it covers");

    // Networks from different NT/TL groups never act together.
    const auto groups = describe(
        "TL 1 3 2 1 50 0\nEX 0 2 1 0 1 0\nNT 1 3 1 9 .01\nLD 4 1 3 3 50 0\n");
    expect(groups.size() == 3 && groups[0].networkGroup == 0 && groups[1].networkGroup == 1
            && groups[0].description.find("TL 1 end 1 connects") != std::string::npos
            && groups[0].description.find("NT") == std::string::npos
            && groups[1].description.find("NT 1 port 1 connects") != std::string::npos
            && groups[1].description.find("TL") == std::string::npos,
        "TL and NT ports from different groups are described separately");
    const auto sameGroup = describe("EX 0 2 1 0 1 0\nTL 1 3 2 1 50 0\nNT 1 3 1 9 .01\n");
    expect(std::ranges::any_of(sameGroup, [](const auto& entry) {
            return entry.description.starts_with(
                "Wire tag 1, segment 3: TL 1 end 1 and NT 1 port 1 connect across this gap, in "
                "parallel with each other.");
        }),
        "ports of one group on a segment are described in parallel");
}

void testAverageGainClassificationIds()
{
    using namespace necwb::analysis;
    for (const auto classification : {AverageGainClassification::Pass,
             AverageGainClassification::Usable, AverageGainClassification::Caution,
             AverageGainClassification::Questionable})
        expect(averageGainClassificationFromId(averageGainClassificationId(classification))
                == classification,
            "AGT classification ids round-trip");
    expect(averageGainClassificationFromId("Usable") == AverageGainClassification::Usable,
        "AGT classification parses the English display name older archives stored");
    expect(!averageGainClassificationFromId("excellent") && !averageGainClassificationFromId(""),
        "an unknown AGT classification does not parse");
}

void testAverageGainTestPreparation()
{
    const std::string source =
        "CM lossy test\n"
        "CE\n"
        "CM inline AGT note\n"
        "GW 1 11 -5 0 6 5 0 6 .001\n"
        "GE 1\n"
        "GN 2 0 0 0 13 .005\n"
        "LD 5 1 0 0 5.8e7 0 0\n"
        "LD 0 1 3 3 2 1e-6 0\n"
        "TL 1 3 1 9 50 0 2 .5 3 .7\n"
        "EX 0 1 6 0 1 0\n"
        "FR 0 3 0 0 7 0.1\n"
        "XQ 0\n"
        "RP 0 19 12 1000 0 0 5 30\n"
        "EN\n";
    const auto deck = necwb::analysis::prepareAverageGainTestInput(source, 7.1,
        necwb::analysis::AverageGainEnvironment::PerfectGround);
    expect(deck.find("CM lossy test") != std::string::npos
            && deck.find("CM inline AGT note") == std::string::npos
            && deck.find("GE 1\nGN 1") != std::string::npos
            && deck.find("GN 2") == std::string::npos,
        "AGT preparation normalizes comments and replaces finite ground with perfect ground");
    expect(deck.find("LD 5") == std::string::npos
            && deck.find("LD 0 1 3 3 0 1e-6 0") != std::string::npos,
        "AGT preparation removes conductor loss and zeroes resistive loads");
    expect(deck.find("TL 1 3 1 9 50 0 0 .5 0 .7") != std::string::npos,
        "AGT preparation zeroes transmission-line shunt losses");
    const auto shortCards = necwb::analysis::prepareAverageGainTestInput(
        "GW 1 11 -5 0 6 5 0 6 .001\nGE 0\nLD 4 1 3 3 50\nLD 1 1 4 4 300\n"
        "LD 1 1 5 5 300 1e-6\nTL 1 3 1 9 50 0 .02\nNT 1 2 1 10 .01 -.02 .03\n"
        "EX 0 1 6 0 1 0\nEN\n", 7.1, necwb::analysis::AverageGainEnvironment::FreeSpace);
    expect(shortCards.find("LD 4 1 3 3 0\n") != std::string::npos
            && shortCards.find("LD 1 1 4 4") == std::string::npos
            && shortCards.find("LD 1 1 5 5 0 1e-6") != std::string::npos
            && shortCards.find("TL 1 3 1 9 50 0 0\n") != std::string::npos
            && shortCards.find("NT 1 2 1 10 0 -.02 0\n") != std::string::npos,
        "AGT preparation removes losses from cards that omit trailing fields");
    expect(deck.find("FR 0 1 0 0 7.1 0") != std::string::npos
            && deck.find("RP 0 91 361 1002 0 0 1 1") != std::string::npos
            && deck.find("XQ 0") == std::string::npos,
        "perfect-ground AGT uses one frequency and hemisphere averaging");

    const auto freeSpaceDeck = necwb::analysis::prepareAverageGainTestInput(source, 7.1,
        necwb::analysis::AverageGainEnvironment::FreeSpace);
    expect(freeSpaceDeck.find("GE 0") != std::string::npos
            && freeSpaceDeck.find("GN ") == std::string::npos
            && freeSpaceDeck.find("RP 0 181 361 1002 0 0 1 1") != std::string::npos,
        "free-space AGT removes ground and uses full-sphere averaging");

    const auto assessment = necwb::analysis::assessAverageGain(1.96, 2.0);
    expect(assessment.classification == necwb::analysis::AverageGainClassification::Pass
            && std::abs(assessment.normalizedGain - 0.98) < 1.0e-12
            && assessment.gainAdjustmentDb > 0.0,
        "AGT assessment normalizes perfect-ground results and reports correction direction");

    std::vector<necwb::analysis::RadiationSample> freeSpaceSamples;
    for (const auto theta : {0.0, 90.0, 180.0}) {
        for (const auto phi : {0.0, 180.0, 360.0})
            freeSpaceSamples.push_back({7.1, theta, phi, 0.0, 0.0, 0.0});
    }
    const auto freeSpaceAverage = necwb::analysis::integrateAverageGain(
        freeSpaceSamples, necwb::analysis::AverageGainEnvironment::FreeSpace);
    expect(freeSpaceAverage
            && std::abs(freeSpaceAverage->averagePowerGain - 1.0) < 1.0e-12
            && std::abs(freeSpaceAverage->solidAnglePi - 4.0) < 1.0e-12,
        "AGT integration recovers isotropic full-sphere average gain");

    std::vector<necwb::analysis::RadiationSample> groundSamples;
    for (const auto theta : {0.0, 45.0, 90.0}) {
        for (const auto phi : {0.0, 180.0, 360.0})
            groundSamples.push_back({7.1, theta, phi, 3.010299956639812, 0.0,
                3.010299956639812});
    }
    const auto groundAverage = necwb::analysis::integrateAverageGain(
        groundSamples, necwb::analysis::AverageGainEnvironment::PerfectGround);
    expect(groundAverage
            && std::abs(groundAverage->averagePowerGain - 2.0) < 1.0e-12
            && std::abs(groundAverage->solidAnglePi - 2.0) < 1.0e-12,
        "AGT integration recovers perfect-ground hemisphere average gain");
}

// Symbols in segment counts and segment numbers, and sources placed along their wires.
void testIntegerFieldTolerance()
{
    using necwb::nec::NecSymbolResolver;
    const auto resolvedTag = [](const std::string& value) {
        const auto resolution = NecSymbolResolver{}.resolve(
            "SY t=" + value + "\nGW t 1 0 0 0 1 0 0 .001\n");
        const auto document = necwb::nec::NecParser{}.parse(resolution.resolvedSource);
        return std::pair{resolution.ok() ? document.cards()[1].fields[0] : std::string{},
            resolution.diagnostics.empty() ? std::string{} : resolution.diagnostics.front().message};
    };
    expect(resolvedTag("1000000000.5").second
            == "GW field 1, t = 1000000000.5, must be a whole number: it is a tag, segment, count or type code",
        "a real fraction on a large integer field is refused, not rounded");
    expect(resolvedTag("2147483646.5").second.find("must be a whole number") != std::string::npos
            && resolvedTag("-2147483647.5").second.find("must be a whole number") != std::string::npos
            && resolvedTag("2147483646.9999").second.find("must be a whole number") != std::string::npos,
        "fractions are refused next to both int32 bounds");
    expect(resolvedTag("(2147483647+0.3)-0.3").first == "2147483647"
            && resolvedTag("-((2147483648+0.3)-0.3)").first == "-2147483648"
            && resolvedTag("2147483647.000001").first == "2147483647",
        "rounding error in the arithmetic is still accepted at both int32 bounds");
    expect(resolvedTag("2147483648").second.find("outside the range") != std::string::npos
            && resolvedTag("-2147483649").second.find("outside the range") != std::string::npos
            && resolvedTag("1e300").second.find("outside the range") != std::string::npos,
        "a whole number past either int32 bound is refused before it is converted");
}

void testAutoSegmentationSymbols()
{
    using necwb::nec::NecParser;
    using necwb::nec::NecSymbolResolver;
    struct Planned {
        necwb::nec::SegmentationEdit edit;
        necwb::model::ModelSetup before;
    };
    const auto plan = [](const std::string& source) {
        const auto resolution = NecSymbolResolver{}.resolve(source);
        const auto resolved = NecParser{}.parse(resolution.resolvedSource);
        auto setup = necwb::nec::NecSetupConverter{}.convert(resolved);
        return Planned{necwb::nec::planSegmentationEdit(source,
            necwb::nec::NecModelConverter{}.convert(resolved).model, setup, 30.0, {20, true}), setup};
    };
    const auto lineOf = [](const std::string& source, std::size_t number) {
        const auto document = NecParser{}.parse(source);
        return number <= document.cards().size() ? document.cards()[number - 1].sourceText : std::string{};
    };
    // What the preview shows is what the edited deck gives once resolved, and Apply's own refresh
    // of source positions leaves the deck as planned.
    const auto agrees = [](const necwb::nec::SegmentationEdit& edit) {
        if (necwb::nec::refreshSourcePositions(edit.source) != edit.source) return false;
        const auto resolution = NecSymbolResolver{}.resolve(edit.source);
        if (!resolution.ok()) return false;
        const auto resolved = NecParser{}.parse(resolution.resolvedSource);
        const auto setup = necwb::nec::NecSetupConverter{}.convert(resolved);
        const auto model = necwb::nec::NecModelConverter{}.convert(resolved).model;
        for (const auto& wire : edit.proposal.wires) {
            const auto* edited = model.wireByTag(wire.wireTag);
            const auto expected = edit.skippedReason(wire.wireTag) ? wire.oldSegments : wire.newSegments;
            if (edited == nullptr || edited->segments != expected) return false;
        }
        return setup.excitations == edit.proposal.remappedExcitations
            && setup.loads == edit.proposal.remappedLoads
            && setup.transmissionLines == edit.proposal.remappedTransmissionLines
            && setup.networks == edit.proposal.remappedNetworks;
    };
    const std::string wires = "GW 1 11 0 -5 0 0 5 0 .001\n";
    const std::string tail = "FR 0 1 0 0 30 0\nEN\n";

    // A symbolic GW count: that wire is skipped, the SY definition and the field are kept, and
    // the other wire and its source still change.
    const std::string symbolicCount = "SY nseg=11\n" + wires + "GW 2 nseg 0 -5 1 0 5 1 .001\nGE 0\n"
        "EX 0 1 6 0 1 0\n" + tail;
    const auto count = plan(symbolicCount);
    expect(count.edit.error.empty() && count.edit.changed && count.edit.skipped.size() == 1
            && count.edit.skipped.front().wireTag == 2
            && count.edit.skipped.front().reason == "its segment count is nseg on line 3",
        "a wire whose GW segment count is symbolic is skipped, with the field named");
    expect(lineOf(count.edit.source, 1) == "SY nseg=11"
            && lineOf(count.edit.source, 2).starts_with("GW 1 21 ")
            && lineOf(count.edit.source, 3) == "GW 2 nseg 0 -5 1 0 5 1 .001"
            && lineOf(count.edit.source, 5).starts_with("EX 0 1 11 "),
        "the skipped wire's symbolic count and SY definition are kept; the numeric wire changes");
    expect(agrees(count.edit), "Apply's deck gives what the symbolic-count preview shows");

    // A symbolic EX segment that must move: its wire is skipped and nothing is written.
    const auto feed = plan("SY feed=6\n" + wires + "GE 0\nEX 0 1 feed 0 1 0\n" + tail);
    expect(!feed.edit.changed && feed.edit.source == "SY feed=6\n" + wires + "GE 0\nEX 0 1 feed 0 1 0\n" + tail
            && feed.edit.skipped.size() == 1
            && feed.edit.skipped.front().reason == "EX on line 4 gives segment 6 as feed"
            && feed.edit.proposal.remappedExcitations.front().segment == 6
            && agrees(feed.edit),
        "a wire whose source segment is symbolic is skipped, and the source keeps its segment");

    // A symbolic LD segment: its wire is skipped, and the numeric last segment is not touched.
    const std::string load = "SY ld=3\n" + wires + "GE 0\nEX 0 1 6 0 1 0\nLD 4 1 ld 9 50 0 0\n" + tail;
    const auto loaded = plan(load);
    expect(!loaded.edit.changed && loaded.edit.skipped.size() == 1
            && loaded.edit.skipped.front().reason == "LD on line 5 gives segment 3 as ld"
            && loaded.edit.proposal.remappedLoads.front() == loaded.before.loads.front()
            && agrees(loaded.edit),
        "a wire whose load range is symbolic is skipped with its load unchanged");

    // A TL endpoint protects only its own wire: wire 2 is skipped, wire 1 and its endpoint change.
    const std::string twoWires = wires + "GW 2 11 0 -5 1 0 5 1 .001\nGE 0\nEX 0 1 6 0 1 0\n";
    const auto line = plan("SY s2=6\n" + twoWires + "TL 1 6 2 s2 50 0 0 0 0 0\n" + tail);
    expect(line.edit.changed && line.edit.skipped.size() == 1 && line.edit.skipped.front().wireTag == 2
            && line.edit.skipped.front().reason == "TL on line 6 gives segment 6 as s2"
            && lineOf(line.edit.source, 2).starts_with("GW 1 21 ")
            && lineOf(line.edit.source, 3).starts_with("GW 2 11 ")
            && lineOf(line.edit.source, 6).starts_with("TL 1 11 2 s2 ")
            && agrees(line.edit),
        "a symbolic TL endpoint skips its own wire while the other endpoint is remapped");

    // The same for NT, with the symbolic port on the first wire.
    const auto network = plan("SY s1=6\n" + twoWires + "NT 1 s1 2 6 0 0 0 0 0 0\n" + tail);
    expect(network.edit.changed && network.edit.skipped.size() == 1
            && network.edit.skipped.front().wireTag == 1
            && network.edit.skipped.front().reason == "NT on line 6 gives segment 6 as s1"
            && lineOf(network.edit.source, 2).starts_with("GW 1 11 ")
            && lineOf(network.edit.source, 3).starts_with("GW 2 21 ")
            && lineOf(network.edit.source, 5).starts_with("EX 0 1 6 ")
            && lineOf(network.edit.source, 6).starts_with("NT 1 s1 2 11 ")
            && agrees(network.edit),
        "a symbolic NT port skips its own wire, and that wire's source stays put");

    // A source placed along its wire follows its mark, in preview and in the deck, whatever case
    // the mark is written in and whether or not its segment field is symbolic.
    for (const auto* mark : {"necwb:at=25%", "NECWB:AT=25%"}) {
        const auto marked = plan(wires + "GE 0\nEX 0 1 3 0 1 0 ' " + mark + "\n" + tail);
        expect(marked.edit.changed && marked.edit.skipped.empty()
                && marked.edit.excitationMarks.front() == 25.0
                && marked.edit.proposal.remappedExcitations.front().segment == 6
                && lineOf(marked.edit.source, 3) == std::string("EX 0 1 6 0 1 0 ' ") + mark
                && agrees(marked.edit),
            "a 25% source on 11 to 21 segments goes to segment 6, not the proportional 5, and keeps its mark");
    }
    const auto symbolicMarked = plan("SY s=3\n" + wires + "GE 0\nEX 0 1 s 0 1 0 ' necwb:at=25%\n" + tail);
    expect(symbolicMarked.edit.changed && symbolicMarked.edit.skipped.empty()
            && lineOf(symbolicMarked.edit.source, 4) == "EX 0 1 s 0 1 0 ' necwb:at=25%"
            && symbolicMarked.edit.proposal.remappedExcitations.front().segment == 6
            && agrees(symbolicMarked.edit),
        "a marked source's symbolic segment field does not block its wire and is kept");

    // An uppercase mark keeps the saved segment field current, as a lowercase one does.
    expect(necwb::nec::refreshSourcePositions(
               "GW 1 21 0 -5 0 0 5 0 .001\nGE 0\nEX 0 1 6 0 1 0 ' NECWB:AT=50%\nEN\n")
            == "GW 1 21 0 -5 0 0 5 0 .001\nGE 0\nEX 0 1 11 0 1 0 ' NECWB:AT=50%\nEN\n",
        "an uppercase placement mark refreshes the source's segment field");
}

void testSymbolicSegments()
{
    using necwb::nec::NecSymbolResolver;
    const auto lineOf = [](const std::string& source, std::size_t number) {
        const auto document = necwb::nec::NecParser{}.parse(source);
        return number <= document.cards().size() ? document.cards()[number - 1].sourceText : std::string{};
    };
    const auto errorsOf = [](const std::string& resolved) {
        const auto checked = necwb::nec::NecModelChecker{}.check(necwb::nec::NecParser{}.parse(resolved));
        std::vector<std::string> errors;
        for (const auto& diagnostic : checked.diagnostics)
            if (diagnostic.severity == necwb::nec::DiagnosticSeverity::Error) errors.push_back(diagnostic.message);
        return errors;
    };
    // `segments` and `feed` are names the deck defines, not NEC keywords.
    const std::string deck =
        "SY segments=11, feed=(segments+1)/2\n"
        "GW 1 segments 0 -5 0 0 5 0 .001\n"
        "GW 2 segments 1 -5 0 1 5 0 .001\n"
        "GE 0\n"
        "EX 0 1 feed 0 1 0\n"
        "TL 1 feed 2 feed 50 0 0 0 0 0\n"
        "NT 1 feed 2 feed 0.02 0 -0.02 0 0.02 0\n"
        "LD 0 2 feed feed 10 0 0\n"
        "FR 0 1 0 0 14 0\n"
        "EN\n";
    const auto resolved = NecSymbolResolver{}.resolve(deck);
    expect(resolved.ok() && lineOf(resolved.resolvedSource, 2) == "GW 1 11 0 -5 0 0 5 0 .001"
            && lineOf(resolved.resolvedSource, 5) == "EX 0 1 6 0 1 0"
            && lineOf(resolved.resolvedSource, 6) == "TL 1 6 2 6 50 0 0 0 0 0"
            && lineOf(resolved.resolvedSource, 7) == "NT 1 6 2 6 0.02 0 -0.02 0 0.02 0"
            && lineOf(resolved.resolvedSource, 8) == "LD 0 2 6 6 10 0 0"
            && errorsOf(resolved.resolvedSource).empty(),
        "a segment count and the segment an EX, TL, NT and LD use resolve from the same expression");
    expect(resolved.generatedDeck.find("segments") == std::string::npos
            && resolved.generatedDeck.find("feed") == std::string::npos
            && resolved.generatedDeck.find("EX 0 1 6 0 1 0") != std::string::npos,
        "the solver deck has numbers where the authored deck has expressions");
    const auto refined = NecSymbolResolver{}.resolve(deck, {{"segments", 21.0}});
    expect(refined.ok() && lineOf(refined.resolvedSource, 2) == "GW 1 21 0 -5 0 0 5 0 .001"
            && lineOf(refined.resolvedSource, 5) == "EX 0 1 11 0 1 0"
            && lineOf(refined.resolvedSource, 6) == "TL 1 11 2 11 50 0 0 0 0 0"
            && lineOf(refined.resolvedSource, 7) == "NT 1 11 2 11 0.02 0 -0.02 0 0.02 0",
        "a segment expression follows the variable it depends on, the same in EX, TL and NT");

    // A fractional value is an error at that field, never rounded.
    const auto even = NecSymbolResolver{}.resolve(deck, {{"segments", 10.0}});
    const auto fractional = std::ranges::find_if(even.diagnostics,
        &necwb::nec::SymbolDiagnostic::wholeNumberField);
    expect(!even.ok() && fractional != even.diagnostics.end() && fractional->lineNumber == 5
            && fractional->field == "EX field 3"
            && fractional->message == "EX field 3, feed = 5.5, must be a whole number: it is a tag, "
                "segment, count or type code"
            && lineOf(even.resolvedSource, 5) == "EX 0 1 feed 0 1 0",
        "a segment number that comes to 5.5 is reported and left as written, not rounded");
    {
        // Opened from a file, the deck is all there to correct; only its resolution fails.
        necwb::nec::NecSourceCache opened;
        opened.update("SY segments=10\nGW 1 segments 0 0 0 1 0 0 .001\nGE 0\nEX 0 1 segments/4 0 1 0\n"
                      "FR 0 1 0 0 14 0\nEN\n");
        expect(opened.document().cards().size() == 6 && !opened.resolution().ok()
                && opened.resolvedDocument() == nullptr
                && opened.resolution().diagnostics.front().field == "EX field 3",
            "a deck whose segment comes to 2.5 opens in full, with the error at that field");
    }
    expect(lineOf(NecSymbolResolver{}.resolve(
                "SY a=0.1, b=0.2\nGW 1 (a+b)*10 0 0 0 1 0 0 .001\n").resolvedSource, 2)
            == "GW 1 3 0 0 0 1 0 0 .001",
        "rounding error in the arithmetic, 3.0000000000000004, still counts as a whole number");
    expect(NecSymbolResolver{}.resolve("SY n=3e9\nGW 1 n 0 0 0 1 0 0 .001\n").diagnostics.front().message
            == "GW field 2, n = 3000000000, is outside the range of a NEC integer field",
        "a whole number too large for a NEC integer field is refused");
    const auto infinite = NecSymbolResolver{}.resolve("SY n=10^400\nGW 1 n 0 0 0 1 0 0 .001\n");
    expect(!infinite.ok() && infinite.diagnostics.front().message.find("10^400 is too large") != std::string::npos,
        "a non-finite segment count is refused");
    expect(errorsOf(NecSymbolResolver{}.resolve(deck, {{"feed", 12.0}}).resolvedSource)
            == std::vector<std::string>{"EX segment is outside the referenced wire",
                "TL endpoint references an invalid wire or segment",
                "NT port references an invalid wire or segment", "LD segment range is invalid"},
        "a segment past the end of its wire is reported, not clamped");

    // NEC's special values still mean what they do when written as expressions.
    const std::string special =
        "SY clear=-1, none=0\n"
        "GW 1 11 0 -5 0 0 5 0 .001\n"
        "GW 2 11 1 -5 0 1 5 0 .001\n"
        "GE 0\n"
        "EX 0 1 6 0 1 0\n"
        "LD 5 none none none 5.8e7\n"
        "TL 1 clear 2 6 50 0 0 0 0 0\n"
        "TL 1 6 2 6 50 0 0 0 0 0\n"
        "FR 0 1 0 0 14 0\n"
        "EN\n";
    const auto specialResolved = NecSymbolResolver{}.resolve(special);
    expect(specialResolved.ok() && lineOf(specialResolved.resolvedSource, 6) == "LD 5 0 0 0 58000000"
            && lineOf(specialResolved.resolvedSource, 7) == "TL 1 -1 2 6 50 0 0 0 0 0"
            && errorsOf(specialResolved.resolvedSource).empty(),
        "tag 0 with segments 0 loads every segment and segment -1 clears, from expressions too");
    expect(errorsOf("GW 1 11 0 -5 0 0 5 0 .001\nGE 0\nEX 5 1 12 0 1 0\nFR 0 1 0 0 14 0\nEN\n")
            == std::vector<std::string>{"EX segment is outside the referenced wire"},
        "an EX type 5 voltage source is checked against its wire like type 0");
    const auto planeWave = NecSymbolResolver{}.resolve("SY count=19\nGW 1 11 0 -5 0 0 5 0 .001\nGE 0\n"
        "EX 1 count 37 0 90 0 0 5 5 0\nFR 0 1 0 0 14 0\nEN\n");
    expect(planeWave.ok() && lineOf(planeWave.resolvedSource, 4) == "EX 1 19 37 0 90 0 0 5 5 0"
            && errorsOf(planeWave.resolvedSource).empty(),
        "a plane wave's angle counts take expressions and are not read as tags and segments");

    // Percentage placement along a wire.
    necwb::model::Wire wire(1, {0, 0, 0}, {10, 0, 0}, 11, 0.001, 1);
    const auto at = [&wire](double fraction) { return necwb::model::placeAlongWire(wire, fraction); };
    expect(at(0.0)->segment == 1 && at(0.5)->segment == 6 && !at(0.5)->onJoint
            && std::abs(at(0.5)->actualFraction - 0.5) < 1e-12 && at(1.0)->segment == 11
            && std::abs(at(1.0)->actualFraction - 21.0 / 22.0) < 1e-12,
        "0%, 50% and 100% of an odd number of segments give the first, middle and last segments");
    wire.segments = 10;
    expect(at(0.0)->segment == 1 && at(0.5)->segment == 5 && at(0.5)->onJoint
            && std::abs(at(0.5)->actualFraction - 0.45) < 1e-12 && at(1.0)->segment == 10
            && at(0.55)->segment == 6 && !at(0.55)->onJoint && !at(-0.1) && !at(1.1),
        "50% of an even number of segments is a joint, and the segment nearer End 1 is used");
    necwb::model::Wire tapered(2, {0, 0, 0}, {3, 0, 0}, 2, 0.001, 1);
    tapered.path = {{0, 0, 0}, {1, 0, 0}, {3, 0, 0}};
    expect(necwb::model::placeAlongWire(tapered, 0.4)->segment == 2
            && necwb::model::placeAlongWire(tapered, 1.0 / 3.0)->segment == 1
            && necwb::model::placeAlongWire(tapered, 1.0 / 3.0)->onJoint
            && std::abs(*necwb::model::segmentMiddleFraction(tapered, 2) - 2.0 / 3.0) < 1e-12,
        "unequal segments are placed by length along the wire");

    // The mark in the EX card's comment.
    using necwb::nec::withSourcePositionMark;
    expect(withSourcePositionMark("EX 0 1 6 0 1 0", 50.0) == "EX 0 1 6 0 1 0 ' necwb:at=50%"
            && withSourcePositionMark("EX 0 1 6 0 1 0 ' feed", 37.5) == "EX 0 1 6 0 1 0 ' feed necwb:at=37.5%"
            && withSourcePositionMark("EX 0 1 6 0 1 0 ' feed necwb:at=37.5%", 25.0)
                == "EX 0 1 6 0 1 0 ' feed necwb:at=25%"
            && withSourcePositionMark("EX 0 1 6 0 1 0 ' feed necwb:at=37.5%", std::nullopt)
                == "EX 0 1 6 0 1 0 ' feed"
            && withSourcePositionMark("EX 0 1 6 0 1 0 ' necwb:at=50%", std::nullopt) == "EX 0 1 6 0 1 0"
            && necwb::nec::sourcePositionMark("EX 0 1 6 0 1 0 ' NECWB:AT=12.5%") == 12.5
            && !necwb::nec::sourcePositionMark("EX 0 1 6 0 1 0 necwb:at=50%"),
        "a source's position is written in, read from and removed from its 4nec2 comment");
    const std::string marked =
        "CM placed source\n"
        "CE\n"
        "SY segments=11\n"
        "GW 1 segments 0 -5 0 0 5 0 .001\n"
        "GE   0\n"
        "EX 0 1 6 0 1 0 ' necwb:at=50%\n"
        "FR 0 1 0 0 14 0\n"
        "EN\n";
    const auto placed = NecSymbolResolver{}.resolve(marked, {{"segments", 21.0}});
    const auto solverDeck = necwb::analysis::normalizeSolverDeck(placed.generatedDeck);
    expect(placed.ok() && lineOf(placed.resolvedSource, 6) == "EX 0 1 11 0 1 0 ' necwb:at=50%"
            && solverDeck.find("EX 0 1 11 0 1 0\n") != std::string::npos
            && solverDeck.find('\'') == std::string::npos,
        "a source at 50% moves to the middle segment of 21, and the solver gets plain numbers");
    const auto refreshed = necwb::nec::refreshSourcePositions(
        "CM placed source\nCE\nSY segments=11\nGW 1 21 0 -5 0 0 5 0 .001\nGE   0\n"
        "EX 0 1 6 0 1 0 ' necwb:at=50%\nFR 0 1 0 0 14 0\nEN\n");
    expect(refreshed == "CM placed source\nCE\nSY segments=11\nGW 1 21 0 -5 0 0 5 0 .001\nGE   0\n"
                        "EX 0 1 11 0 1 0 ' necwb:at=50%\nFR 0 1 0 0 14 0\nEN\n"
            && necwb::nec::refreshSourcePositions(refreshed) == refreshed
            && necwb::nec::refreshSourcePositions(marked) == marked,
        "the segment written follows the wire's segmentation, and nothing else in the deck changes");
    expect(errorsOf(lineOf(marked, 1) + "\nCE\nGW 1 11 0 -5 0 0 5 0 .001\nGW 1 11 1 -5 0 1 5 0 .001\nGE 0\n"
                    "EX 0 1 6 0 1 0 ' necwb:at=50%\nFR 0 1 0 0 14 0\nEN\n").size() == 1
            && errorsOf("GW 1 11 0 -5 0 0 5 0 .001\nGE 0\nEX 0 0 6 0 1 0 ' necwb:at=50%\n"
                        "FR 0 1 0 0 14 0\nEN\n").front().starts_with("Tag 0 numbers segments")
            && errorsOf("GW 1 11 0 -5 0 0 5 0 .001\nGE 0\nEX 1 1 6 0 90 0 0 5 5 0 ' necwb:at=50%\n"
                        "FR 0 1 0 0 14 0\nEN\n").front().starts_with("Only an EX voltage source")
            && errorsOf("GW 1 11 0 -5 0 0 5 0 .001\nGE 0\nEX 0 1 6 0 1 0 ' necwb:at=120%\n"
                        "FR 0 1 0 0 14 0\nEN\n").front().starts_with("The position along the wire, 120%"),
        "a position along a shared tag, tag 0, a plane wave or past the wire is refused with the reason");

    // 4nec2 comments.
    const auto commented = necwb::nec::NecParser{}.parse(
        "' a 4nec2 note\nSY len=10 ' half-wave\nGW 1 11 0 0 -len/2 0 0 len/2 .001 ' radiator\nCM don't split\n");
    expect(commented.cards()[0].kind == necwb::nec::NecCardKind::Blank
            && commented.cards()[2].fields.size() == 9
            && commented.cards()[3].kind == necwb::nec::NecCardKind::Comment
            && NecSymbolResolver{}.resolve("SY len=10 ' half-wave\nGW 1 11 0 0 -len/2 0 0 len/2 .001 ' radiator\n").ok(),
        "a 4nec2 ' comment ends a card's fields, a line of one is not a card, and CM text is untouched");

    // Convergence refines a placed source by its position, not by remapping its segment.
    const auto convergence = necwb::analysis::prepareSegmentationConvergenceInput(
        "GW 1 10 0 -5 0 0 5 0 .001\nGE 0\nEX 0 1 1 0 1 0 ' necwb:at=0%\nFR 0 1 0 0 14 0\nEN\n", 14.0, 3.0);
    const auto refinedSetup = necwb::nec::NecSetupConverter{}.convert(
        necwb::nec::NecParser{}.parse(convergence.deck));
    expect(convergence.ok() && refinedSetup.excitations.size() == 1
            && refinedSetup.excitations.front().segment == 1,
        "a source at 0% stays on the first segment of 30, where remapping segment 1 of 10 gives 2");

    // Which variables reach a whole-number field.
    const auto reached = [&deck](std::string_view name) {
        const auto definitions = NecSymbolResolver{}.resolve(deck + "SY len=10\n").definitions;
        const auto found = std::ranges::find(definitions, name, &necwb::nec::SymbolDefinition::name);
        return necwb::nec::wholeNumberFieldReached(deck, *found);
    };
    expect(reached("segments") && reached("segments")->field == "GW field 2" && reached("feed")
            && !necwb::nec::wholeNumberFieldReached(
                "SY len=10\nGW 1 11 0 0 -len/2 0 0 len/2 .001\n", {"len", "10", 10.0, 1}),
        "a variable that sets a segment count or segment, directly or through another, is found");
}

void testSegmentationConvergencePreparation()
{
    const std::string source =
        "CM convergence model\n"
        "CE\n"
        "CM inline convergence note\n"
        "GW 1 11 -5 0 6 5 0 6 .001\n"
        "GW 2 10 0 0 0 0 0 5 .001\n"
        "GE 0\n"
        "LD 0 1 3 9 5 0 0\n"
        "TL 1 3 2 8 50 0 0 0 0 0\n"
        "EX 0 1 6 0 1 0\n"
        "FR 0 3 0 0 7 0.1\n"
        "XQ 0\n"
        "EN\n";
    const auto prepared = necwb::analysis::prepareSegmentationConvergenceInput(
        source, 7.1, 1.5);
    expect(prepared.ok() && prepared.totalSegments == 32
            && prepared.deck.find("CM inline convergence note") == std::string::npos,
        "convergence preparation normalizes comments and scales wire segment counts");
    const auto document = necwb::nec::NecParser{}.parse(prepared.deck);
    const auto model = necwb::nec::NecModelConverter{}.convert(document).model;
    const auto setup = necwb::nec::NecSetupConverter{}.convert(document);
    expect(model.wireByTag(1) != nullptr && model.wireByTag(1)->segments == 17
            && model.wireByTag(2) != nullptr && model.wireByTag(2)->segments == 15,
        "convergence preparation preserves centered-source odd segmentation");
    expect(setup.excitations.size() == 1 && setup.excitations[0].segment == 9
            && setup.loads.size() == 1 && setup.loads[0].firstSegment == 4
            && setup.loads[0].lastSegment == 14
            && setup.transmissionLines.size() == 1
            && setup.transmissionLines[0].segment1 == 4
            && setup.transmissionLines[0].segment2 == 12,
        "convergence preparation remaps segment attachments by physical position");
    expect(setup.frequency && setup.frequency->count == 1
            && std::abs(setup.frequency->startMHz - 7.1) < 1.0e-12,
        "convergence preparation runs one selected frequency");

    auto networkSource = source;
    networkSource.replace(networkSource.find("TL 1 3"), 0, "NT 0 -1\nNT 1 3 2 8 .01 0 0 0 1e10\n");
    const auto networked = necwb::analysis::prepareSegmentationConvergenceInput(
        networkSource, 7.1, 1.5);
    const auto networkedSetup = necwb::nec::NecSetupConverter{}.convert(
        necwb::nec::NecParser{}.parse(networked.deck));
    expect(networked.ok() && networked.deck.find("NT 0 -1\n") != std::string::npos
            && networkedSetup.networkClearLines.size() == 1
            && networkedSetup.networks.size() == 1
            && networkedSetup.networks[0].segment1 == 4
            && networkedSetup.networks[0].segment2 == 12
            && networkedSetup.networks[0].y22Real == 1e10
            && networkedSetup.transmissionLines.size() == 1
            && networkedSetup.transmissionLines[0].segment1 == 4,
        "convergence preparation remaps NT ports like TL ends and keeps clear cards");

    const auto globalSubset = necwb::analysis::prepareSegmentationConvergenceInput(
        "GW 1 11 0 0 0 1 0 0 .001\nGE 0\nLD 0 0 3 5 5 0 0\n"
        "EX 0 1 6 0 1 0\nFR 0 1 0 0 7.1 0\nXQ 0\nEN\n", 7.1, 1.5);
    expect(!globalSubset.ok(),
        "convergence preparation rejects ambiguous global load subsets");

    const auto excessive = necwb::analysis::prepareSegmentationConvergenceInput(
        source, 7.1, 1000.0);
    expect(excessive.ok() && !excessive.warning.empty(),
        "convergence preparation flags refinements outside recommended segment limits");
}

}

void testSegmentCurrentDisplay()
{
    using necwb::analysis::SegmentCurrentResult;
    const auto segmentCurrent = [](int tag, int segment, double magnitude, double phase) {
        SegmentCurrentResult current;
        current.frequencyMHz = 14.0;
        current.wireTag = tag;
        current.segment = segment;
        current.magnitude = magnitude;
        current.phaseDegrees = phase;
        current.current = std::polar(magnitude, phase * std::numbers::pi / 180.0);
        return current;
    };
    necwb::analysis::FeedpointResult feed;
    feed.frequencyMHz = 14.0;
    feed.wireTag = 1;
    feed.segment = 1;
    feed.current = std::polar(2.0, 30.0 * std::numbers::pi / 180.0);

    // Two parallel elements entered in opposite directions carry the same physical current;
    // NEC reports them 180 degrees apart, the display must not.
    necwb::model::AntennaModel parallel;
    parallel.addWire({1, {0.0, -1.0, 0.0}, {0.0, 1.0, 0.0}, 1, 0.001, 1});
    parallel.addWire({2, {0.5, 1.0, 0.0}, {0.5, -1.0, 0.0}, 1, 0.001, 2});
    const std::array parallelCurrents{segmentCurrent(1, 1, 2.0, 30.0),
        segmentCurrent(2, 1, 1.0, -150.0)};
    const auto shown = necwb::analysis::displayedCurrents(parallelCurrents,
        std::span{&feed, 1}, parallel);
    expect(shown.feedReferenced && shown.segments.size() == 2
            && std::abs(shown.maximumMagnitude - 2.0) < 1.0e-12,
        "displayed currents keep every segment with model geometry");
    expect(!shown.segments[0].reversed && std::abs(shown.segments[0].relativePhaseDegrees) < 1.0e-9,
        "the feed segment is the phase reference");
    expect(shown.segments[1].reversed && std::abs(shown.segments[1].relativePhaseDegrees) < 1.0e-9
            && shown.segments[1].start.y < shown.segments[1].end.y,
        "a wire entered against its main axis is shown in the common direction");

    // A dipole built from two wires running outward from the center stays continuous.
    necwb::model::AntennaModel dipole;
    dipole.addWire({1, {0.0, 0.0, 0.0}, {0.0, 1.0, 0.0}, 1, 0.001, 1});
    dipole.addWire({2, {0.0, 0.0, 0.0}, {0.0, -1.0, 0.0}, 1, 0.001, 2});
    const std::array dipoleCurrents{segmentCurrent(1, 1, 1.0, 10.0),
        segmentCurrent(2, 1, 1.0, -170.0)};
    const auto dipoleShown = necwb::analysis::displayedCurrents(dipoleCurrents, {}, dipole);
    expect(!dipoleShown.feedReferenced
            && std::abs(dipoleShown.segments[0].relativePhaseDegrees - 10.0) < 1.0e-9
            && std::abs(dipoleShown.segments[1].relativePhaseDegrees - 10.0) < 1.0e-9,
        "without a feed, phases are absolute and joined halves agree");
    // One frequency's currents are what the Currents view and the geometry views both show.
    necwb::analysis::AnalysisResult twoFrequencies;
    for (const auto frequency : {14.0, 14.2}) {
        for (auto current : dipoleCurrents) {
            current.frequencyMHz = frequency;
            current.magnitude = frequency == 14.0 ? 1.0 : 2.0;
            twoFrequencies.currents.push_back(current);
        }
    }
    const auto atHigh = necwb::analysis::displayedCurrentsAt(twoFrequencies, 14.2, dipole);
    expect(atHigh.segments.size() == 2 && std::abs(atHigh.maximumMagnitude - 2.0) < 1.0e-12
            && necwb::analysis::displayedCurrentsAt(twoFrequencies, 14.1, dipole).segments.empty(),
        "displayed currents are those at the chosen frequency only");

    necwb::analysis::DisplayedSegmentCurrent instant;
    instant.magnitude = 2.0;
    instant.relativePhaseDegrees = 60.0;
    expect(std::abs(necwb::analysis::instantaneousCurrent(instant, 0.0) - 1.0) < 1.0e-12
            && std::abs(necwb::analysis::instantaneousCurrent(instant, 30.0)) < 1.0e-12
            && std::abs(necwb::analysis::instantaneousCurrent(instant, 120.0) + 2.0) < 1.0e-12,
        "instantaneous current follows |I| cos(phase + cycle)");

    // A vertical over radials wider than it is tall must still be seen from the side.
    necwb::model::AntennaModel groundPlane;
    groundPlane.addWire({1, {0.0, 0.0, 6.0}, {0.0, 0.0, 16.0}, 1, 0.001, 1});
    groundPlane.addWire({2, {0.0, 0.0, 6.0}, {10.0, 0.0, 6.0}, 1, 0.001, 2});
    groundPlane.addWire({3, {0.0, 0.0, 6.0}, {0.0, 10.0, 6.0}, 1, 0.001, 3});
    groundPlane.addWire({4, {0.0, 0.0, 6.0}, {-10.0, 0.0, 6.0}, 1, 0.001, 4});
    groundPlane.addWire({5, {0.0, 0.0, 6.0}, {0.0, -10.0, 6.0}, 1, 0.001, 5});
    const std::array groundPlaneCurrents{segmentCurrent(1, 1, 1.0, 0.0),
        segmentCurrent(2, 1, 0.25, 180.0), segmentCurrent(3, 1, 0.25, 180.0),
        segmentCurrent(4, 1, 0.25, 180.0), segmentCurrent(5, 1, 0.25, 180.0)};
    const auto groundPlaneShown = necwb::analysis::displayedCurrents(groundPlaneCurrents, {},
        groundPlane);
    expect(necwb::analysis::dominantProjectionPlane(shown.segments)
                == necwb::geometry::ProjectionPlane::XY
            && necwb::analysis::dominantProjectionPlane(groundPlaneShown.segments)
                == necwb::geometry::ProjectionPlane::XZ,
        "the projection plane shows the most current");

    // Wires that share a tag (tag 0 is common in imported decks) are told apart by NEC's
    // absolute segment number, which runs through the wires in GW order.
    necwb::model::AntennaModel sharedTags;
    sharedTags.addWire({1, {0.0, -1.0, 0.0}, {0.0, 1.0, 0.0}, 3, 0.001, 1});
    sharedTags.addWire({1, {0.5, 1.0, 0.0}, {0.5, -1.0, 0.0}, 3, 0.001, 2});
    sharedTags.addWire({0, {1.0, -1.0, 0.0}, {1.0, 1.0, 0.0}, 2, 0.001, 3});
    sharedTags.addWire({0, {1.5, -1.0, 0.0}, {1.5, 1.0, 0.0}, 2, 0.001, 4});
    const auto necCurrent = [&segmentCurrent](int tag, int tagSegment, int necSegment,
                                double phase) {
        auto current = segmentCurrent(tag, tagSegment, 1.0, phase);
        current.necSegment = necSegment;
        return current;
    };
    const std::array sharedCurrents{necCurrent(1, 1, 1, 0.0), necCurrent(1, 2, 2, 0.0),
        necCurrent(1, 3, 3, 0.0), necCurrent(1, 4, 4, 180.0), necCurrent(1, 5, 5, 180.0),
        necCurrent(1, 6, 6, 180.0), necCurrent(0, 1, 7, 0.0), necCurrent(0, 2, 8, 0.0),
        necCurrent(0, 3, 9, 0.0), necCurrent(0, 4, 10, 0.0)};
    necwb::analysis::FeedpointResult sharedFeed;
    sharedFeed.frequencyMHz = 14.0;
    sharedFeed.wireTag = 1;
    sharedFeed.segment = 5;
    sharedFeed.current = std::polar(1.0, 180.0 * std::numbers::pi / 180.0);
    const auto sharedShown = necwb::analysis::displayedCurrents(sharedCurrents,
        std::span{&sharedFeed, 1}, sharedTags);
    const auto shownAt = [&sharedShown](int necSegment) {
        return *std::ranges::find(sharedShown.segments, necSegment,
            &necwb::analysis::DisplayedSegmentCurrent::necSegment);
    };
    expect(sharedShown.segments.size() == 10
            && shownAt(5).wireIndex == 1 && shownAt(5).segment == 2
            && std::abs(shownAt(5).start.x - 0.5) < 1.0e-12
            && shownAt(9).wireIndex == 3 && shownAt(9).segment == 1
            && std::abs(shownAt(9).start.x - 1.5) < 1.0e-12,
        "currents on wires that share a tag land on their own wire");
    // The feed is on the second tag-1 wire, which runs against its axis, so its reference
    // phase includes the 180-degree flip and both parallel elements read 0.
    expect(sharedShown.feedReferenced
            && std::abs(shownAt(2).relativePhaseDegrees) < 1.0e-9
            && std::abs(shownAt(5).relativePhaseDegrees) < 1.0e-9,
        "the feed on a shared-tag wire is found by its absolute segment");

    // A feed segment the model does not have must not borrow the first wire with its tag:
    // here that wire runs against its axis and would flip every phase by 180 degrees.
    necwb::model::AntennaModel reversedFirst;
    reversedFirst.addWire({1, {0.0, 1.0, 0.0}, {0.0, -1.0, 0.0}, 1, 0.001, 1});
    reversedFirst.addWire({1, {0.5, -1.0, 0.0}, {0.5, 1.0, 0.0}, 1, 0.001, 2});
    necwb::analysis::FeedpointResult unmatchedFeed;
    unmatchedFeed.frequencyMHz = 14.0;
    unmatchedFeed.wireTag = 1;
    unmatchedFeed.segment = 9;
    unmatchedFeed.current = std::polar(1.0, 0.0);
    const std::array unmatchedCurrents{necCurrent(1, 2, 2, 0.0)};
    const auto unmatchedShown = necwb::analysis::displayedCurrents(unmatchedCurrents,
        std::span{&unmatchedFeed, 1}, reversedFirst);
    expect(unmatchedShown.segments.size() == 1
            && std::abs(unmatchedShown.segments[0].relativePhaseDegrees) < 1.0e-9,
        "an unmatched feed segment does not take its orientation from another wire");

    // A model that no longer matches the solved deck places nothing rather than a wrong wire.
    const std::array staleCurrents{necCurrent(2, 1, 4, 0.0), necCurrent(1, 7, 11, 0.0)};
    expect(necwb::analysis::displayedCurrents(staleCurrents, {}, sharedTags).segments.empty(),
        "currents whose tag or segment does not match the model are skipped");

    // nec2++ numbers a 40-segment flat spiral 1-40 and the following GW 41-43, feeding it at
    // 42. The spiral is not drawn, but the GW's currents and feed must still be found.
    const auto spiralFirst = necwb::nec::NecModelConverter{}.convert(necwb::nec::NecParser{}.parse(
        "GH 8 40 0.05 0 0.1 0.1 0.2 0.2 0.001\nGW 1 3 0 -1 3 0 1 3 0.001\nGE 0\n")).model;
    std::vector<necwb::analysis::SegmentCurrentResult> spiralCurrents;
    for (auto segment = 1; segment <= 40; ++segment)
        spiralCurrents.push_back(necCurrent(8, segment, segment, 97.0));
    spiralCurrents.push_back(necCurrent(1, 1, 41, -82.765));
    spiralCurrents.push_back(necCurrent(1, 2, 42, -61.700));
    spiralCurrents.push_back(necCurrent(1, 3, 43, -82.765));
    necwb::analysis::FeedpointResult spiralFeed;
    spiralFeed.frequencyMHz = 14.0;
    spiralFeed.wireTag = 1;
    spiralFeed.segment = 42;
    spiralFeed.current = std::polar(1.0, -61.700 * std::numbers::pi / 180.0);
    const auto spiralShown = necwb::analysis::displayedCurrents(spiralCurrents,
        std::span{&spiralFeed, 1}, spiralFirst);
    expect(spiralShown.segments.size() == 3 && spiralShown.feedReferenced
            && spiralShown.segments[1].necSegment == 42 && spiralShown.segments[1].segment == 2
            && std::abs(spiralShown.segments[1].relativePhaseDegrees) < 1.0e-9,
        "currents after an undrawn flat spiral are still shown on their wire");
}

void testGainDirectionFormatting()
{
    using necwb::analysis::RadiationComponent;
    const auto horizon = necwb::analysis::patternDirection(90.0, 0.0);
    expect(horizon.elevationDegrees == 0.0 && horizon.azimuthDegrees == 0.0,
        "theta 90 is the horizon");
    const auto elevated = necwb::analysis::patternDirection(75.0, 45.0);
    expect(std::abs(elevated.elevationDegrees - 15.0) < 1.0e-12
            && elevated.azimuthDegrees == 45.0,
        "elevation is 90 degrees minus theta");
    const auto belowHorizon = necwb::analysis::patternDirection(120.0, 10.0);
    expect(std::abs(belowHorizon.elevationDegrees + 30.0) < 1.0e-12,
        "theta past 90 gives a negative elevation");
    const auto signedTheta = necwb::analysis::patternDirection(-70.0, 0.0);
    expect(std::abs(signedTheta.elevationDegrees - 20.0) < 1.0e-12
            && std::abs(signedTheta.azimuthDegrees - 180.0) < 1.0e-12,
        "negative theta is the opposite azimuth");
    const auto wrapped = necwb::analysis::patternDirection(90.0, 450.0);
    const auto negative = necwb::analysis::patternDirection(90.0, -90.0);
    const auto full = necwb::analysis::patternDirection(90.0, 360.0);
    expect(std::abs(wrapped.azimuthDegrees - 90.0) < 1.0e-12
            && std::abs(negative.azimuthDegrees - 270.0) < 1.0e-12
            && full.azimuthDegrees == 0.0,
        "azimuth wraps into [0, 360)");
    expect(necwb::analysis::necThetaForElevation(15.0) == 75.0,
        "NEC theta from elevation");

    expect(necwb::analysis::formatAngle(0.0) == "0°"
            && necwb::analysis::formatAngle(12.5) == "12.5°"
            && necwb::analysis::formatAngle(-0.0001) == "0°"
            && necwb::analysis::formatAngle(-30.0) == "-30°",
        "angles drop zero decimals");
    expect(necwb::analysis::formatDisplayDecimal(6.67) == "6.670"
            && necwb::analysis::formatDisplayDecimal(-0.0) == "0.000"
            && necwb::analysis::formatDisplayDecimal(0.0001) == "1.000e-04",
        "core decimal format matches the UI formatDecimal rule");

    const auto total = necwb::analysis::formatGain({.gainDb = 6.67, .thetaDegrees = 90.0,
        .phiDegrees = 0.0, .frequencyMHz = 146.0});
    expect(total.text == "6.670 dBi @ El 0°, Az 0°",
        "total gain names its direction in elevation and azimuth");
    expect(total.toolTip.find("NEC θ 90°, φ 0°") != std::string::npos
            && total.toolTip.find("146.000 MHz") != std::string::npos
            && total.toolTip.find("Total gain") != std::string::npos,
        "gain tooltip carries NEC angles, frequency, and component");
    const auto vertical = necwb::analysis::formatGain({.gainDb = 6.1, .thetaDegrees = 80.0,
        .phiDegrees = 405.0, .component = RadiationComponent::Vertical});
    expect(vertical.text == "6.100 dBi vertical @ El 10°, Az 45°",
        "non-total components are named and azimuth wraps");
    const auto lowAngle = necwb::analysis::formatGain({.gainDb = -3.0, .thetaDegrees = 95.0,
        .phiDegrees = 0.0, .component = RadiationComponent::Horizontal});
    expect(lowAngle.text == "-3.000 dBi horizontal @ El -5°, Az 0°",
        "negative elevations are shown below the horizon");
    const auto unknown = necwb::analysis::formatGain({.gainDb = 2.0});
    expect(unknown.text == "2.000 dBi, direction unavailable"
            && unknown.toolTip.find("not known") != std::string::npos,
        "an unknown direction is stated rather than hidden");
    const auto coarse = necwb::analysis::formatGain({.gainDb = 8.0, .thetaDegrees = 80.0,
        .phiDegrees = 0.0,
        .sampleStep = necwb::analysis::SampleStep{10.0, 10.0}});
    const auto fine = necwb::analysis::formatGain({.gainDb = 8.0, .thetaDegrees = 80.0,
        .phiDegrees = 0.0,
        .sampleStep = necwb::analysis::SampleStep{5.0, 5.0}});
    const auto oneDegree = necwb::analysis::formatGain({.gainDb = 8.0, .thetaDegrees = 80.0,
        .phiDegrees = 0.0,
        .sampleStep = necwb::analysis::SampleStep{1.0, 1.0}});
    const auto twoDegree = necwb::analysis::formatGain({.gainDb = 8.0, .thetaDegrees = 80.0,
        .phiDegrees = 0.0,
        .sampleStep = necwb::analysis::SampleStep{2.0, 2.0}});
    expect(coarse.text == "8.000 dBi @ El 10°, Az 0° (sampled, RP step 10°)"
            && coarse.toolTip.find("between samples") != std::string::npos
            && fine.text == "8.000 dBi @ El 10°, Az 0° (5° grid)"
            && fine.toolTip.find("Add Cuts Through Peak") != std::string::npos
            && oneDegree.text == "8.000 dBi @ El 10°, Az 0°"
            && twoDegree.text == "8.000 dBi @ El 10°, Az 0°",
        "RP steps over 5° are flagged as sampled, 2-5° get a grid note, 2° or finer none");
    expect(necwb::analysis::sampleStepPrecision(std::nullopt)
                == necwb::analysis::SampleStepPrecision::Fine
            && necwb::analysis::sampleStepPrecision(3.0)
                == necwb::analysis::SampleStepPrecision::Grid
            && necwb::analysis::sampleStepPrecision(5.0)
                == necwb::analysis::SampleStepPrecision::Grid
            && necwb::analysis::sampleStepPrecision(6.0)
                == necwb::analysis::SampleStepPrecision::Coarse,
        "sample step precision tiers");

    expect(necwb::analysis::azimuthCutName(80.0) == "Azimuth cut at El 10°"
            && necwb::analysis::elevationCutName(45.0) == "Elevation cut at Az 45°"
            && necwb::analysis::referenceLevelText(6.67) == "0 dB = 6.670 dBi",
        "cut names and reference level read in words");
}

void testPatternSampleStep()
{
    const auto grid = [](double step) {
        std::vector<necwb::analysis::RadiationSample> samples;
        for (auto theta = 0.0; theta <= 90.0 + 1.0e-9; theta += step) {
            for (auto phi = 0.0; phi < 360.0 - 1.0e-9; phi += step) {
                samples.push_back({.frequencyMHz = 14.2, .thetaDegrees = theta,
                    .phiDegrees = phi, .totalGainDb = theta == 80.0 && phi == 0.0 ? 9.0 : 0.0});
            }
        }
        return samples;
    };
    const auto coarseGrid = grid(10.0);
    const auto coarsePeak = std::ranges::find_if(coarseGrid, [](const auto& sample) {
        return sample.thetaDegrees == 80.0 && sample.phiDegrees == 0.0;
    });
    const auto coarseStep = necwb::analysis::patternStepAround(coarseGrid, *coarsePeak);
    expect(coarseStep && std::abs(coarseStep->rpStepDegrees - 10.0) < 1.0e-9
            && necwb::analysis::isCoarseSampleStep(coarseStep->spacingDegrees),
        "a 10 degree grid is a coarse sampled peak, including the phi wrap");
    const auto fineGrid = grid(5.0);
    const auto finePeak = std::ranges::find_if(fineGrid, [](const auto& sample) {
        return sample.thetaDegrees == 80.0 && sample.phiDegrees == 0.0;
    });
    const auto fineStep = necwb::analysis::patternStepAround(fineGrid, *finePeak);
    expect(fineStep && std::abs(fineStep->rpStepDegrees - 5.0) < 1.0e-9
            && !necwb::analysis::isCoarseSampleStep(fineStep->spacingDegrees),
        "a 5 degree grid is not flagged");
    const std::array single{necwb::analysis::RadiationSample{.frequencyMHz = 14.2,
        .thetaDegrees = 90.0, .phiDegrees = 0.0, .totalGainDb = 2.0}};
    expect(!necwb::analysis::patternStepAround(single, single.front()),
        "a single sample has no step");

    necwb::analysis::AnalysisResult result;
    result.radiation = coarseGrid;
    const auto summary = necwb::analysis::summarizeResults(result, 14.2);
    expect(summary.selectedGain && summary.selectedGain->sampleStep
            && std::abs(summary.selectedGain->sampleStep->rpStepDegrees - 10.0) < 1.0e-9,
        "result summaries carry the RP step around the peak");

    // F/R counts only samples strictly behind the peak: the 6 dB side lobe at Az 90 is out.
    necwb::analysis::AnalysisResult azimuthCut;
    for (const auto& [phi, gain] : std::array<std::pair<double, double>, 8>{{{0.0, 8.0},
             {45.0, 4.0}, {90.0, 6.0}, {135.0, -5.0}, {180.0, -10.0}, {225.0, -3.0},
             {270.0, 6.0}, {315.0, 4.0}}}) {
        azimuthCut.radiation.push_back({.frequencyMHz = 146.0, .thetaDegrees = 90.0,
            .phiDegrees = phi, .totalGainDb = gain});
    }
    const auto azimuthSummary = necwb::analysis::summarizeResults(azimuthCut, 146.0);
    expect(azimuthSummary.selectedFrontToRearDb
            && std::abs(*azimuthSummary.selectedFrontToRearDb - 11.0) < 1.0e-9
            && azimuthSummary.selectedFrontToRearAvailability
                == necwb::analysis::RadiationMetricAvailability::Available,
        "result summaries read F/R from the rear of the peak's azimuth cut");
    std::erase_if(azimuthCut.radiation, [](const auto& sample) {
        return sample.phiDegrees > 90.0 && sample.phiDegrees < 270.0;
    });
    const auto frontOnlySummary = necwb::analysis::summarizeResults(azimuthCut, 146.0);
    expect(frontOnlySummary.selectedGain && !frontOnlySummary.selectedFrontToRearDb
            && frontOnlySummary.selectedFrontToRearAvailability
                == necwb::analysis::RadiationMetricAvailability::Missing,
        "result summaries report F/R as missing without samples behind the peak");
}

void testFrontToRearDefinitions()
{
    using necwb::analysis::RadiationSample;
    // A clean back lobe in the horizon cut, with stronger off-cut rear radiation at a high
    // angle near broadside and near the zenith.
    std::vector<RadiationSample> samples;
    for (auto phi = 0.0; phi < 360.0; phi += 45.0) {
        auto gain = -15.0;
        if (phi == 0.0) gain = 8.0;
        if (phi == 45.0 || phi == 315.0) gain = 4.0;
        if (phi == 180.0) gain = -10.0;
        samples.push_back({.frequencyMHz = 146.0, .thetaDegrees = 90.0, .phiDegrees = phi,
            .totalGainDb = gain});
    }
    samples.push_back({.frequencyMHz = 146.0, .thetaDegrees = 60.0, .phiDegrees = 100.0,
        .totalGainDb = 2.0, .patternIndex = 1});
    samples.push_back({.frequencyMHz = 146.0, .thetaDegrees = 5.0, .phiDegrees = 180.0,
        .totalGainDb = 1.0, .patternIndex = 1});

    const auto inCut = necwb::analysis::radiationFrequencyMetrics(samples,
        necwb::analysis::RadiationComponent::Total, 90.0, 0.0);
    expect(inCut.size() == 1 && inCut.front().frontToRearDb
            && std::abs(*inCut.front().frontToRearDb - 18.0) < 1.0e-12
            && inCut.front().frontToBackDb
            && std::abs(*inCut.front().frontToBackDb - 18.0) < 1.0e-12,
        "in-cut F/R uses the strongest rear sample at the forward elevation");
    const auto trackedInCut = necwb::analysis::radiationTrackedCutFrequencyMetrics(samples,
        necwb::analysis::RadiationComponent::Total,
        necwb::analysis::DirectionalEvaluationMode::StrongestInAzimuthCut, 90.0);
    expect(trackedInCut.size() == 1 && trackedInCut.front().frontToRearDb
            && std::abs(*trackedInCut.front().frontToRearDb - 18.0) < 1.0e-12,
        "tracked azimuth-cut F/R defaults to the forward azimuth cut");
    const auto hemisphere = necwb::analysis::radiationTrackedCutFrequencyMetrics(samples,
        necwb::analysis::RadiationComponent::Total,
        necwb::analysis::DirectionalEvaluationMode::StrongestInAzimuthCut, 90.0,
        necwb::analysis::FrontToRearRegion::RearHemisphere3D);
    const auto specifiedHemisphere = necwb::analysis::radiationFrequencyMetrics(samples,
        necwb::analysis::RadiationComponent::Total, 90.0, 0.0,
        necwb::analysis::FrontToRearRegion::RearHemisphere3D);
    expect(hemisphere.size() == 1 && hemisphere.front().frontToRearDb
            && std::abs(*hemisphere.front().frontToRearDb - 6.0) < 1.0e-12
            && specifiedHemisphere.size() == 1 && specifiedHemisphere.front().frontToRearDb
            && std::abs(*specifiedHemisphere.front().frontToRearDb - 6.0) < 1.0e-12,
        "3D rear-hemisphere F/R picks up off-cut samples near broadside and the zenith");

    // On an elevated azimuth cut the 3D rule drops rear side lobes just past 90 degrees, and
    // above El 45 degrees it finds no rear samples at all.
    const auto elevatedCut = [](double theta) {
        std::vector<RadiationSample> cut;
        for (auto phi = 0.0; phi < 360.0; phi += 5.0) {
            auto gain = -15.0;
            if (phi == 0.0) gain = 8.0;
            if (phi == 95.0) gain = 2.0;
            if (phi == 180.0) gain = -10.0;
            cut.push_back({.frequencyMHz = 146.0, .thetaDegrees = theta, .phiDegrees = phi,
                .totalGainDb = gain});
        }
        return cut;
    };
    const auto el30 = elevatedCut(60.0);
    const auto el30InCut = necwb::analysis::radiationTrackedCutFrequencyMetrics(el30,
        necwb::analysis::RadiationComponent::Total,
        necwb::analysis::DirectionalEvaluationMode::StrongestInAzimuthCut, 60.0);
    const auto el30Hemisphere = necwb::analysis::radiationTrackedCutFrequencyMetrics(el30,
        necwb::analysis::RadiationComponent::Total,
        necwb::analysis::DirectionalEvaluationMode::StrongestInAzimuthCut, 60.0,
        necwb::analysis::FrontToRearRegion::RearHemisphere3D);
    expect(el30InCut.front().frontToRearDb
            && std::abs(*el30InCut.front().frontToRearDb - 6.0) < 1.0e-12
            && el30Hemisphere.front().frontToRearDb
            && std::abs(*el30Hemisphere.front().frontToRearDb - 18.0) < 1.0e-12,
        "an elevated azimuth cut counts the rear side lobe at Az 95 degrees");
    const auto el50 = elevatedCut(40.0);
    const auto el50InCut = necwb::analysis::radiationTrackedCutFrequencyMetrics(el50,
        necwb::analysis::RadiationComponent::Total,
        necwb::analysis::DirectionalEvaluationMode::StrongestInAzimuthCut, 40.0);
    const auto el50Hemisphere = necwb::analysis::radiationTrackedCutFrequencyMetrics(el50,
        necwb::analysis::RadiationComponent::Total,
        necwb::analysis::DirectionalEvaluationMode::StrongestInAzimuthCut, 40.0,
        necwb::analysis::FrontToRearRegion::RearHemisphere3D);
    expect(el50InCut.front().frontToRearDb
            && std::abs(*el50InCut.front().frontToRearDb - 6.0) < 1.0e-12
            && !el50Hemisphere.front().frontToRearDb,
        "in-cut F/R still works above El 45 degrees");

    // The optimizer's own deck holds only the azimuth cut, where the two rules agree at the
    // horizon; with the same samples the optimizer and the display report the same F/R.
    necwb::analysis::AnalysisResult cutOnly;
    for (const auto& sample : samples)
        if (sample.patternIndex == 0) cutOnly.radiation.push_back(sample);
    necwb::analysis::OptimizationObjectiveSpec objective{
        .kind = necwb::analysis::OptimizationObjectiveKind::SwrAtFrequency,
        .targetFrequencyMHz = 146.0,
        .swrWeight = 0.0,
        .frontToRearWeight = 1.0,
        .forwardThetaDegrees = 90.0,
        .forwardPhiDegrees = 0.0,
    };
    const auto display = necwb::analysis::radiationFrequencyMetrics(cutOnly.radiation,
        necwb::analysis::RadiationComponent::Total, 90.0, 0.0);
    const auto specified = necwb::analysis::evaluateOptimizationObjective(cutOnly, objective);
    objective.directionalEvaluationMode =
        necwb::analysis::DirectionalEvaluationMode::StrongestInAzimuthCut;
    const auto tracked = necwb::analysis::evaluateOptimizationObjective(cutOnly, objective);
    expect(display.size() == 1 && display.front().frontToRearDb
            && specified && specified->frontToRearDb
            && tracked && tracked->frontToRearDb
            && *specified->frontToRearDb == *display.front().frontToRearDb
            && *tracked->frontToRearDb == *display.front().frontToRearDb
            && std::abs(*display.front().frontToRearDb - 18.0) < 1.0e-12,
        "optimizer F/R matches the displayed F/R on the same horizon cut");

    auto elevatedObjective = objective;
    elevatedObjective.forwardThetaDegrees = 60.0;
    necwb::analysis::AnalysisResult elevated;
    elevated.radiation = el30;
    const auto elevatedScore = necwb::analysis::evaluateOptimizationObjective(
        elevated, elevatedObjective);
    const auto elevatedDisplay = necwb::analysis::radiationFrequencyMetrics(el30,
        necwb::analysis::RadiationComponent::Total, 60.0, 0.0);
    elevatedObjective.frontToRearRegion = necwb::analysis::FrontToRearRegion::RearHemisphere3D;
    const auto elevatedHemisphereScore = necwb::analysis::evaluateOptimizationObjective(
        elevated, elevatedObjective);
    expect(elevatedScore && elevatedScore->frontToRearDb
            && *elevatedScore->frontToRearDb == *elevatedDisplay.front().frontToRearDb
            && elevatedHemisphereScore && elevatedHemisphereScore->frontToRearDb
            && std::abs(*elevatedHemisphereScore->frontToRearDb - 18.0) < 1.0e-12,
        "optimizer F/R matches the display on an elevated cut unless 3D is chosen");

    const std::string groundDeck = "GW 1 11 -5 0 10 5 0 10 0.001\nGE 1\nGN 2 0 0 0 13 0.005\n"
        "EX 0 1 6 0 1 0\nFR 0 1 0 0 14.2 0\nEN\n";
    necwb::analysis::OptimizationObjectiveSpec deckObjective{
        .kind = necwb::analysis::OptimizationObjectiveKind::SwrAtFrequency,
        .targetFrequencyMHz = 14.2,
        .frontToRearWeight = 1.0,
        .forwardThetaDegrees = 70.0,
        .forwardPhiDegrees = 90.0,
        .directionalEvaluationMode =
            necwb::analysis::DirectionalEvaluationMode::StrongestInAzimuthCut,
    };
    const auto inCutDeck = necwb::analysis::prepareOptimizationInput(groundDeck,
        {necwb::analysis::FrequencyPlanMode::Explicit, {14.2}, {}}, deckObjective);
    deckObjective.frontToRearRegion = necwb::analysis::FrontToRearRegion::RearHemisphere3D;
    const auto hemisphereDeck = necwb::analysis::prepareOptimizationInput(groundDeck,
        {necwb::analysis::FrequencyPlanMode::Explicit, {14.2}, {}}, deckObjective);
    expect(inCutDeck.find("RP 0 19 72") == std::string::npos
            && hemisphereDeck.find("RP 0 19 72 1000 0 0 5 5") != std::string::npos,
        "3D rear-hemisphere F/R requests an above-ground grid only when chosen");

    expect(necwb::analysis::frontToRearDefinition(
               necwb::analysis::DirectionalEvaluationMode::SpecifiedDirection)
                .find("azimuth more than 90°") != std::string::npos
            && necwb::analysis::frontToRearDefinition(
                necwb::analysis::DirectionalEvaluationMode::StrongestInElevationCut)
                .find("high angles") != std::string::npos
            && necwb::analysis::frontToRearDefinition(
                necwb::analysis::DirectionalEvaluationMode::StrongestInAzimuthCut)
                == necwb::analysis::frontToRearDefinition(
                    necwb::analysis::DirectionalEvaluationMode::SpecifiedDirection)
            && necwb::analysis::frontToRearDefinition(
                necwb::analysis::DirectionalEvaluationMode::StrongestInAzimuthCut,
                necwb::analysis::FrontToRearRegion::RearHemisphere3D)
                .starts_with("F/R (3D rear hemisphere)")
            && necwb::analysis::frontToBackDefinition().find("azimuth + 180°")
                != std::string::npos,
        "F/B and F/R definitions say what is compared");
}

void testPatternRequestPresets()
{
    const auto freeSpaceGrid = necwb::analysis::fullPatternRequest(false);
    const auto groundGrid = necwb::analysis::fullPatternRequest(true);
    expect(freeSpaceGrid.thetaCount == 37 && freeSpaceGrid.phiCount == 72
            && freeSpaceGrid.thetaStep == 5.0 && freeSpaceGrid.phiStep == 5.0
            && groundGrid.thetaCount == 19 && groundGrid.phiCount == 72,
        "the full grid is 5 by 5 degrees and stops at the horizon over ground");
    const auto azimuth = necwb::analysis::azimuthCutRequest(10.0);
    expect(azimuth.thetaCount == 1 && azimuth.thetaStart == 80.0
            && azimuth.phiCount == 360 && azimuth.phiStep == 1.0,
        "an azimuth cut at El 10 degrees is NEC theta 80");
    const auto elevation = necwb::analysis::elevationCutRequest(45.0, true);
    const auto freeElevation = necwb::analysis::elevationCutRequest(45.0, false);
    expect(elevation.thetaCount == 91 && elevation.thetaStep == 1.0
            && elevation.phiCount == 2 && elevation.phiStart == 45.0
            && elevation.phiStep == 180.0 && freeElevation.thetaCount == 181,
        "an elevation cut covers front and back, above the horizon over ground");
    const auto behind = necwb::analysis::elevationCutRequest(270.0, true);
    expect(behind.phiStart == 90.0 && behind.phiStep == 180.0,
        "an elevation cut past Az 180 uses the same plane from its other side");
    const auto cuts = necwb::analysis::cutsThroughPeak({12.0, 30.0}, true);
    expect(cuts[0].thetaStart == 78.0 && cuts[0].phiCount == 360
            && cuts[1].phiStart == 30.0 && cuts[1].thetaCount == 91,
        "cuts through the peak cross at its elevation and azimuth");
    necwb::model::ModelSetup setup;
    const auto freeSpace = !necwb::analysis::hasGroundBelow(setup);
    setup.ground = necwb::model::GroundDefinition{};
    const auto explicitFreeSpace = !necwb::analysis::hasGroundBelow(setup);
    setup.ground->type = necwb::model::GroundType::SommerfeldNorton;
    expect(freeSpace && explicitFreeSpace && necwb::analysis::hasGroundBelow(setup)
            && necwb::analysis::defaultCutElevation(true) == 10.0
            && necwb::analysis::defaultCutElevation(false) == 0.0,
        "ground detection and default cut elevation");
}

void testSourceChanges()
{
    const std::string before = "CM yagi\nSY len=5, gap=0.1\nGW 1 11 0 0 -len 0 0 len 0.001\n"
        "GE 0\nEX 0 1 6 0 1 0\nFR 0 1 0 0 14.1 0\nEN\n";
    expect(necwb::nec::describeSourceChanges(before, before).empty(),
        "an unchanged deck has no changes");
    // The optimized variable's value, comments and spacing are not changes.
    auto applied = before;
    applied.replace(applied.find("len=5"), 5, "len=5.2");
    applied.replace(applied.find("CM yagi"), 7, "CM yagi, tuned");
    applied.replace(applied.find("GE 0"), 4, "GE  0");
    expect(necwb::nec::describeSourceChanges(before, applied, {"LEN"}).empty(),
        "an applied value of an optimized variable is not a change");
    auto edited = applied;
    edited.replace(edited.find("0.001"), 5, "0.002");
    edited.replace(edited.find("gap=0.1"), 7, "gap=0.2, h=3");
    edited.replace(edited.find("FR 0 1 0 0 14.1 0\n"), 18, "");
    const auto changes = necwb::nec::describeSourceChanges(before, edited, {"len"});
    const std::vector<std::string> expected{"Variable gap: 0.1 → 0.2", "Variable h added (= 3)",
        "GW (line 3), field 9: 0.001 → 0.002", "FR (line 6) removed"};
    expect(changes == expected, "changed variables and fields and a removed card are listed");
}

void testRearBoundaryAndHighAngleSteps()
{
    using necwb::analysis::RadiationSample;
    // Front at the horizon; a strong zenith sample is exactly 90 degrees away, and strong
    // side samples sit exactly at Az 90 and 270. None of them is behind the antenna.
    std::vector<RadiationSample> samples;
    for (auto phi = 0.0; phi < 360.0; phi += 90.0) {
        const auto gain = phi == 0.0 ? 8.0 : phi == 180.0 ? -10.0 : 3.0;
        samples.push_back({.frequencyMHz = 146.0, .thetaDegrees = 90.0, .phiDegrees = phi,
            .totalGainDb = gain});
    }
    samples.push_back({.frequencyMHz = 146.0, .thetaDegrees = 0.0, .phiDegrees = 0.0,
        .totalGainDb = 4.0});
    samples.push_back({.frequencyMHz = 146.0, .thetaDegrees = 45.0, .phiDegrees = 180.0,
        .totalGainDb = -1.0});
    const auto inCut = necwb::analysis::radiationFrequencyMetrics(samples,
        necwb::analysis::RadiationComponent::Total, 90.0, 0.0);
    const auto hemisphere = necwb::analysis::radiationFrequencyMetrics(samples,
        necwb::analysis::RadiationComponent::Total, 90.0, 0.0,
        necwb::analysis::FrontToRearRegion::RearHemisphere3D);
    expect(inCut.front().frontToRearDb
            && std::abs(*inCut.front().frontToRearDb - 18.0) < 1.0e-12
            && hemisphere.front().frontToRearDb
            && std::abs(*hemisphere.front().frontToRearDb - 9.0) < 1.0e-12,
        "rear means strictly more than 90 degrees: sides and zenith are not rear");

    // A 10-degree phi step is about 1.7 degrees apart at El 80 but nearly 10 at El 10.
    const auto stepAt = [](double peakTheta) {
        std::vector<RadiationSample> grid;
        for (const auto theta : {peakTheta - 1.0, peakTheta, peakTheta + 1.0}) {
            for (auto phi = 0.0; phi < 360.0; phi += 10.0) {
                grid.push_back({.frequencyMHz = 146.0, .thetaDegrees = theta,
                    .phiDegrees = phi, .totalGainDb = theta == peakTheta && phi == 0.0
                        ? 5.0 : 0.0});
            }
        }
        const auto peak = std::ranges::find_if(grid, [peakTheta](const auto& sample) {
            return sample.thetaDegrees == peakTheta && sample.phiDegrees == 0.0;
        });
        return necwb::analysis::patternStepAround(grid, *peak);
    };
    const auto highAngle = stepAt(10.0);
    const auto lowAngle = stepAt(80.0);
    // At El 80 the widest true spacing is the 1-degree theta step, not the 1.7-degree
    // phi step; at El 10 the 10-degree phi step dominates and is quoted as typed.
    expect(highAngle && highAngle->spacingDegrees < 2.0
            && necwb::analysis::sampleStepPrecision(highAngle->spacingDegrees)
                == necwb::analysis::SampleStepPrecision::Fine
            && lowAngle && lowAngle->rpStepDegrees == 10.0
            && necwb::analysis::sampleStepPrecision(lowAngle->spacingDegrees)
                == necwb::analysis::SampleStepPrecision::Coarse,
        "azimuth steps count as their true spacing near the zenith");
    const auto nearZenith = necwb::analysis::formatGain({.gainDb = 5.0, .thetaDegrees = 10.0,
        .phiDegrees = 0.0, .sampleStep = highAngle});
    const auto lowLobe = necwb::analysis::formatGain({.gainDb = 5.0, .thetaDegrees = 80.0,
        .phiDegrees = 0.0, .sampleStep = lowAngle});
    expect(nearZenith.text == "5.000 dBi @ El 80°, Az 0°"
            && lowLobe.text == "5.000 dBi @ El 10°, Az 0° (sampled, RP step 10°)",
        "notes quote the RP step as typed, judged by the true spacing");
}

// SY functions as in 4nec2 (degrees, BASIC's int and fix, sqr and atn), the Workbench extras,
// a built-in pi a deck may redefine, and every error reported, never resolved.
void testSymbolFunctions()
{
    const auto value = [](const std::string& expression) -> std::optional<double> {
        const auto resolution = necwb::nec::NecSymbolResolver{}.resolve(
            "SY a=3, b=4\nSY v=" + expression + "\nGE 0\nEN\n");
        if (!resolution.ok() || resolution.definitions.size() != 3) return std::nullopt;
        return resolution.definitions.back().value;
    };
    const auto near = [&value](const std::string& expression, double expected) {
        const auto found = value(expression);
        return found && std::abs(*found - expected) <= 1e-12 * std::max(1.0, std::abs(expected));
    };
    expect(near("sin(30)", 0.5) && near("cos(60)", 0.5) && near("tan(45)", 1.0)
            && value("sin(180)") == 0.0 && value("cos(90)") == 0.0 && value("cos(-180)") == -1.0
            && value("sin(450)") == 1.0,
        "sin, cos and tan take degrees, exact at multiples of 90");
    expect(near("atn(1)", 45.0) && near("atan(-1)", -45.0) && near("asin(0.5)", 30.0)
            && near("acos(0.5)", 60.0) && near("acos(-1)", 180.0),
        "atn, atan, asin and acos give degrees");
    expect(near("sqr(2)", std::numbers::sqrt2) && near("sqrt(16)", 4.0) && near("exp(1)", std::numbers::e)
            && near("log(exp(2))", 2.0) && near("log10(1000)", 3.0) && near("abs(-2.5)", 2.5),
        "sqr, sqrt, exp, log (natural), log10 and abs");
    expect(value("sgn(-3)") == -1.0 && value("sgn(0)") == 0.0 && value("sgn(2)") == 1.0
            && value("int(2.7)") == 2.0 && value("int(-2.5)") == -3.0
            && value("fix(2.7)") == 2.0 && value("fix(-2.5)") == -2.0,
        "sgn, and int rounding down and fix dropping the fraction, as in BASIC");
    expect(near("sqr(a^2+b^2)", 5.0) && near("sqr(abs(-a*a - b*b))", 5.0)
            && near("SIN(30) + Sqr ( 16 )", 4.5) && near("atn(sqr(3))", 60.0),
        "functions nest, take spaces before their bracket and any case");
    expect(near("sqr(4)^3", 8.0) && near("-sqr(4)^2", -4.0) && near("2^sqr(9)", 8.0) && near("2*sin(30)^2", 0.5)
            && near("1+sqr(9)*2", 7.0) && near("sqr(4)/2^2", 0.5),
        "a function call binds like a bracket in the usual precedence");
    expect(near("pi", std::numbers::pi) && near("2*PI", 2.0 * std::numbers::pi) && near("cos(pi)", std::cos(std::numbers::pi * std::numbers::pi / 180.0)),
        "pi is built in");
    const auto ownPi = necwb::nec::NecSymbolResolver{}.resolve("SY pi=3\nSY v=2*pi\nGW 1 11 0 0 0 pi 0 0 0.001\nGE 0\nEN\n");
    expect(ownPi.ok() && ownPi.definitions.size() == 2 && ownPi.definitions.back().value == 6.0
            && ownPi.generatedDeck.find("GW 1 11 0 0 0 3 0 0 0.001") != std::string::npos,
        "a deck's own SY pi replaces the built-in one, with no duplicate warning");
    const auto namedLikeFunctions = necwb::nec::NecSymbolResolver{}.resolve("SY int=5, log=2\nSY v=int*log + int(log*1.6)\nGE 0\nEN\n");
    expect(namedLikeFunctions.ok() && namedLikeFunctions.definitions.back().value == 13.0,
        "a symbol named like a function is still a symbol where no bracket follows");

    // Every error is a diagnostic, and the field is left as written, never a NaN.
    const auto fails = [](const std::string& expression, const std::string& reason) {
        const auto inSy = necwb::nec::NecSymbolResolver{}.resolve("SY v=" + expression + "\nGE 0\nEN\n");
        const auto inField = necwb::nec::NecSymbolResolver{}.resolve(
            "GW 1 11 0 0 0 " + expression + " 0 0 0.001\nGE 0\nEN\n");
        const auto reported = [&reason](const auto& resolution) {
            return resolution.diagnostics.size() == 1
                && resolution.diagnostics.front().message.find(reason) != std::string::npos;
        };
        const auto ok = reported(inSy) && inSy.definitions.empty() && reported(inField)
            && inField.generatedDeck.find("0 0 0 " + expression + " 0 0") != std::string::npos
            && inField.generatedDeck.find("nan") == std::string::npos
            && inField.generatedDeck.find("inf") == std::string::npos;
        if (!ok) std::cerr << "  " << expression << ": "
                           << (inSy.diagnostics.empty() ? std::string{"(none)"} : inSy.diagnostics.front().message) << '\n';
        return ok;
    };
    expect(fails("foo(2)", "unknown function foo") && fails("Sinh(1)", "unknown function Sinh"),
        "an unknown function is reported");
    expect(fails("sqr()", "sqr takes one argument") && fails("sqr(1;2)", "missing closing parenthesis")
            && fails("sqr(2", "missing closing parenthesis"),
        "a missing argument or bracket is reported");
    expect(fails("mod(7)", "mod takes two arguments, which Workbench does not support yet")
            && fails("min(1)", "min takes two arguments") && fails("MAX(1)", "MAX takes two arguments"),
        "mod, min and max say they are not supported yet");
    expect(fails("sqr(-1)", "square root of a negative number") && fails("sqrt(-0.5)", "square root")
            && fails("log(0)", "log needs a value above 0") && fails("log10(-1)", "log10 needs a value above 0")
            && fails("asin(1.5)", "asin needs a value from -1 to 1") && fails("acos(-2)", "acos needs")
            && fails("tan(90)", "tan of 90 degrees is infinite") && fails("tan(-270)", "is infinite")
            && fails("exp(1000)", "exp(1000) is too large"),
        "a math error is reported");
    // An operator reports its own non-finite result, so no function can hide it.
    expect(fails("(-1)^0.5", "(-1)^0.5 is not a real number") && fails("10^1000", "10^1000 is too large")
            && fails("1e300*1e300", "is too large") && fails("-1e308-1e308", "(-1e+308)-1e+308 is too large")
            && fails("1e308+1e308", "is too large") && fails("1e300/1e-300", "is too large"),
        "an operator with a non-finite result is an error");
    expect(fails("sgn((-1)^0.5)", "(-1)^0.5 is not a real number") && fails("atn(10^1000)", "10^1000 is too large")
            && fails("abs(2^2000)", "is too large") && fails("int(0*(-8)^(1/3))", "is not a real number"),
        "a function never hides a non-finite argument");
    const auto twoArguments = necwb::nec::NecSymbolResolver{}.resolve("SY v=sqr(1,2)\nGE 0\nEN\n");
    expect(!twoArguments.ok() && twoArguments.definitions.empty(),
        "a second argument is never resolved");

    // A symbol named like a function is still a symbol where no ( follows it.
    const std::string functionNamed = "SY int=5\nSY v=int*2+int(3.2)+INT (1.5)\nGW 1 11 0 0 0 v 0 0 0.001\nGE 0\nEN\n";
    const auto withoutInt = necwb::nec::removeSymbolDefinition(functionNamed, 1, "int");
    expect(withoutInt && necwb::nec::symbolReferenceCount(*withoutInt, "int") == 1
            && necwb::nec::inlineSymbolReferences(*withoutInt, "int", 5.0)
                == "SY v=5*2+int(3.2)+INT (1.5)\nGW 1 11 0 0 0 v 0 0 0.001\nGE 0\nEN\n"
            && necwb::nec::NecSymbolResolver{}.resolve(
                necwb::nec::inlineSymbolReferences(*withoutInt, "int", 5.0)).ok(),
        "deleting a symbol named like a function leaves its calls alone");
    const auto renamedInt = necwb::nec::replaceSymbolDefinition(functionNamed, 1, "int", "n", "5");
    expect(renamedInt && renamedInt->find("SY n=5\nSY v=int*2+int(3.2)+INT (1.5)") == 0,
        "renaming a symbol named like a function leaves the calls alone");
    using necwb::nec::ExpressionContext;
    expect(necwb::nec::namesFunctionCall("int (3)", 3, ExpressionContext::SymbolLine)
            && necwb::nec::namesFunctionCall("int(3)", 3, ExpressionContext::SymbolLine)
            && necwb::nec::namesFunctionCall("int(3)", 3, ExpressionContext::CardField)
            && !necwb::nec::namesFunctionCall("int (3)", 3, ExpressionContext::CardField)
            && !necwb::nec::namesFunctionCall("int*2", 3, ExpressionContext::SymbolLine)
            && !necwb::nec::namesFunctionCall("int", 3, ExpressionContext::SymbolLine),
        "a name followed by ( calls a function, at once in a card field");
    // Card fields end at a space, so len and (2) are two fields, and len is a use.
    const std::string spacedField = "SY len=5\nGW 1 11 0 0 0 len (2) 0 .001\nGE 0\nEN\n";
    const auto withoutLen = necwb::nec::removeSymbolDefinition(spacedField, 1, "len");
    const auto inlinedLen = withoutLen ? necwb::nec::inlineSymbolReferences(*withoutLen, "len", 5.0)
                                       : std::string{};
    expect(necwb::nec::NecSymbolResolver{}.resolve(spacedField).ok() && withoutLen
            && necwb::nec::symbolReferenceCount(*withoutLen, "len") == 1
            && inlinedLen == "GW 1 11 0 0 0 5 (2) 0 .001\nGE 0\nEN\n"
            && necwb::nec::NecSymbolResolver{}.resolve(inlinedLen).ok(),
        "a symbol before a bracketed card field is a use, and deleting it writes its value");
    // An SY assignment ends only at a comma, so there len (2) calls len, for the parser and the
    // editor alike: not a use of the symbol, and an unknown function.
    const std::string spacedSy = "SY len=5\nSY v=len (2)\nGE 0\nEN\n";
    const auto spacedSyResolved = necwb::nec::NecSymbolResolver{}.resolve(spacedSy);
    const auto spacedSyWithout = necwb::nec::removeSymbolDefinition(spacedSy, 1, "len");
    expect(!spacedSyResolved.ok()
            && spacedSyResolved.diagnostics.front().message.find("unknown function len") != std::string::npos
            && spacedSyWithout && necwb::nec::symbolReferenceCount(*spacedSyWithout, "len") == 0,
        "on an SY line a symbol before a bracket is read as a call by the parser and the editor");

    // Make Variable asks only for real names.
    expect(necwb::nec::undefinedSymbols("sqr(len^2 + w^2) * PI + sin (ang) + mod(x)", {})
            == std::vector<std::string>{"len", "w", "ang", "x"},
        "function calls and pi need no definition");
    const auto functions = necwb::nec::expressionFunctionNames();
    expect(std::ranges::find(functions, "sqr") != functions.end() && functions.size() == 16,
        "the completer's functions are listed");

    // The inverted V example resolves exactly as it did with ^0.5.
    std::ifstream file(NECWB_SOURCE_DIR "/examples/40m-inverted-v.nec", std::ios::binary);
    const std::string example{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
    auto before = example;
    const std::string sqrForm = "run=sqr(leg^2-drop^2)";
    if (const auto at = before.find(sqrForm); at != std::string::npos)
        before.replace(at, sqrForm.size(), "run=(leg^2-drop^2)^0.5");
    const auto now = necwb::nec::NecSymbolResolver{}.resolve(example);
    const auto then = necwb::nec::NecSymbolResolver{}.resolve(before);
    expect(example.find(sqrForm) != std::string::npos && before != example && now.ok() && then.ok()
            && now.generatedDeck == then.generatedDeck && !now.generatedDeck.empty(),
        "the inverted V's resolved deck is the same with sqr as with ^0.5");
}

// Measured files (alpha.7): dropped samples counted and marked as gaps, the option line kept for
// Info…, the readout's coverage rule, and no non-finite impedance reaching a plot.
void testMeasuredSamples()
{
    using namespace necwb::analysis;
    const auto close = [](double first, double second) { return std::abs(first - second) < 1.0e-9; };
    // An ideal open at 14.2 MHz is dropped, and the sample after it starts a new piece.
    const auto parse = parseTouchstoneS1p("# MHz S RI R 50\n14.0 0 0\n14.1 0.1 0\n14.2 1 0\n"
                                          "14.3 0 0.1\n14.4 0 0\n");
    auto dropped = -1;
    std::vector<double> droppedMHz;
    const auto points = parse.file ? measuredImpedances(*parse.file, &dropped, &droppedMHz)
                                   : std::vector<MeasuredImpedance>{};
    expect(droppedMHz.size() == 1 && close(droppedMHz.front(), 14.2),
        "Measured: a dropped sample's frequency is kept as a hole");
    expect(points.size() == 4 && dropped == 1 && !points[0].gapBefore && !points[1].gapBefore
            && points[2].gapBefore && close(points[2].frequencyMHz, 14.3) && !points[3].gapBefore,
        "Measured: a dropped sample is counted and the trace breaks after it");
    expect(parse.file && parse.file->frequencyUnit == "MHz" && parse.file->format == "RI",
        "Measured: the option line's unit and format are kept");
    const auto defaults = parseTouchstoneS1p("#\n0.144 0 0\n");
    expect(defaults.file && defaults.file->frequencyUnit == "GHz" && defaults.file->format == "MA",
        "Measured: GHz and MA when the option line gives none");
    // A dropped first sample is no break: there is nothing before it.
    const auto first = parseTouchstoneS1p("# MHz S RI R 50\n1 1 0\n2 0 0\n3 0 0\n");
    const auto firstPoints = first.file ? measuredImpedances(*first.file) : std::vector<MeasuredImpedance>{};
    expect(firstPoints.size() == 2 && !firstPoints[0].gapBefore,
        "Measured: a dropped first sample breaks nothing");

    // The readout's rule on 14.0, 14.1, 14.3, 14.4 (14.2 dropped).
    const std::vector<double> frequencies{14.0, 14.1, 14.3, 14.4};
    const auto near = [&frequencies](double at) {
        return measuredSampleNear(frequencies.size(),
            [&frequencies](std::size_t index) { return frequencies[index]; }, at);
    };
    const auto exact = near(14.1);
    expect(exact.index == 1u && exact.covered && close(exact.deltaMHz, 0.0),
        "Measured: At: on a sample is covered with no gap");
    const auto offset = near(14.105);
    expect(offset.index == 1u && offset.covered && close(offset.deltaMHz, 0.005),
        "Measured: within half the spacing the nearest sample stands, with its Δ");
    const auto hole = near(14.2);
    expect(hole.index && !hole.covered,
        "Measured: the middle of a hole left by a dropped sample has no measurement");
    const auto edge = near(14.25);
    expect(edge.index == 2u && edge.covered && close(edge.deltaMHz, -0.05),
        "Measured: half the smaller neighbouring spacing still counts");
    const auto below = near(13.9);
    const auto above = near(14.6);
    expect(below.index == 0u && !below.covered && above.index == 3u && !above.covered,
        "Measured: outside the file nothing is covered");
    // A dropped sample is a hole the valid ones' spacing counts: 14.0 and 14.2 with an ideal
    // open at 14.1 cover 14.0–14.05 and 14.15–14.2, nothing nearer the open.
    const std::vector<double> ends{14.0, 14.2};
    const std::vector<double> openMHz{14.1};
    const auto around = [&ends, &openMHz](double at) {
        return measuredSampleNear(ends.size(),
            [&ends](std::size_t index) { return ends[index]; }, at, openMHz);
    };
    expect(!around(14.1).covered && !around(14.07).covered && !around(14.13).covered,
        "Measured: nearer a dropped sample than a valid one has no measurement");
    expect(around(14.0).covered && around(14.2).covered && around(14.05).covered
            && around(14.15).covered && close(around(14.04).deltaMHz, 0.04),
        "Measured: within half the spacing to a dropped neighbour the sample stands");
    const auto ignoredHoles = measuredSampleNear(ends.size(),
        [&ends](std::size_t index) { return ends[index]; }, 14.1);
    expect(ignoredHoles.covered, "Measured: with no holes given the old rule holds");
    const std::vector<double> one{14.1};
    const auto lone = [&one](double at) {
        return measuredSampleNear(1, [&one](std::size_t index) { return one[index]; }, at);
    };
    expect(lone(14.1).covered && !lone(14.101).covered && !measuredSampleNear(0, {}, 14.0).index,
        "Measured: one sample covers only its own frequency; none covers nothing");

    // Never infinite or NaN: Γ a hair from 1, a NaN, a chain that cannot be worked out.
    expect(!impedanceFromReflection({1.0, 1.0e-310}, 50.0)
            && !finiteImpedance(std::complex<double>{std::nan(""), 0.0})
            && finiteImpedance(std::complex<double>{50.0, -5.0}),
        "Measured: an impedance that overflows is no impedance");
    FeedPlanes planes;
    expect(!planes.measured(14.0, 50.0, {std::nan(""), 0.0})
            && !planes.model(14.0, 50.0, {0.0, std::numeric_limits<double>::infinity()}),
        "Measured: the planes never pass on a non-finite impedance");
}

// The feed system recorded with a measured file: canonical lines in electrical order and their
// hash, the same for the same network however it is listed.
void testFeedChainFingerprint()
{
    using namespace necwb::nec;
    using namespace necwb::model;
    const std::string tail = "CE\nGW 1 21 0 -10 10 0 10 10 .001\nGE 0\nEX 0 1 11 0 1 0\nEN\n";
    const auto read = [](const std::string& deck) { return readFeedChain(NecParser{}.parse(deck)).chain; };
    const std::string lines = "CM NECWB feed balun 4:1 at=feedpoint loss=0.2dB\n"
                              "CM NECWB feed line RG-213 length=66ft\n"
                              "CM NECWB match feedpoint series-l 1.2uH q=200\n"
                              "CM NECWB match 10ft open-stub RG-213 length=2.4ft\n"
                              "CM NECWB match 25ft shunt-c 120pF\n"
                              "CM NECWB match radio transformer 2:1\n";
    // The same network listed in another order.
    const std::string shuffled = "CM NECWB match radio transformer 2:1\n"
                                 "CM NECWB match 25ft shunt-c 120pF\n"
                                 "CM NECWB feed line RG-213 length=66ft\n"
                                 "CM NECWB match 10ft open-stub RG-213 length=2.4ft\n"
                                 "CM NECWB match feedpoint series-l 1.2uH q=200\n"
                                 "CM NECWB feed balun 4:1 at=feedpoint loss=0.2dB\n";
    const auto chain = read(lines + tail);
    const auto other = read(shuffled + tail);
    const auto print = feedChainFingerprint(chain);
    expect(chain && other && *chain == *other && print == feedChainFingerprint(other),
        "Fingerprint: the same network listed in another order has the same lines and hash");
    const auto order = [&print] {
        std::string text;
        for (const auto& line : print.lines) text += line + "\n";
        return text;
    }();
    const auto at = [&order](std::string_view part) { return order.find(part); };
    expect(print.lines.size() >= 5 && print.hash.size() == 16
            && at("series-l") < at("balun") && at("balun") < at("open-stub")
            && at("open-stub") < at("shunt-c") && at("shunt-c") < at("transformer")
            && std::ranges::all_of(print.lines,
                [](const auto& line) { return line.starts_with("CM NECWB "); }),
        "Fingerprint: CM NECWB lines in electrical order, the balun among the parts");
    auto tuned = *chain;
    for (auto& part : tuned.match) {
        if (part.kind == MatchKind::ShuntCapacitor) part.value *= 1.5;
    }
    expect(feedChainFingerprint(tuned).hash != print.hash,
        "Fingerprint: changing a part changes the hash");
    const auto none = feedChainFingerprint(std::nullopt);
    expect(none.lines.empty() && none.hash == feedChainHash({}) && none.hash != print.hash
            && feedChainFingerprint(FeedChain{}) == none,
        "Fingerprint: no feed system has no lines and the hash of nothing");
    // The hash is saved, so it must not change between versions or platforms.
    expect(feedChainHash({}) == "cbf29ce484222325" && feedChainHash({"a"}) == "089bdc07b544e7b2",
        "Fingerprint: FNV-1a 64, as saved");
}

// ↑ and ↓ on the Feed page (alpha.7): within a place they swap; at a place's edge they move the
// part to the neighbouring place, Feedpoint, each occupied distance, Radio.
void testFeedPartSteps()
{
    using namespace necwb::analysis;
    using namespace necwb::nec;
    using namespace necwb::model;
    const std::string tail = "CE\nGW 1 21 0 -10 10 0 10 10 .001\nGE 0\nEX 0 1 11 0 1 0\nEN\n";
    const auto read = [](const std::string& deck) { return *readFeedChain(NecParser{}.parse(deck)).chain; };
    const std::string example = "CM NECWB feed balun 4:1 at=feedpoint loss=0.2dB\n"
                                "CM NECWB feed line RG-213 length=66ft\n"
                                "CM NECWB match feedpoint series-l 1.2uH q=200\n"
                                "CM NECWB match 10ft open-stub RG-213 length=2.4ft\n"
                                "CM NECWB match 25ft shunt-c 120pF\n"
                                "CM NECWB match radio transformer 2:1\n" + tail;
    auto chain = read(example);
    const auto rowsText = [](const FeedChain& shown) {
        std::string text;
        for (const auto& row : networkRows(shown)) {
            switch (row.kind) {
            case NetworkRow::Kind::Antenna: text += "ANT "; break;
            case NetworkRow::Kind::Radio: text += "RADIO"; break;
            case NetworkRow::Kind::Slice:
                text += std::to_string(static_cast<int>(std::lround(row.fromMeters / 0.3048))) + "-"
                    + std::to_string(static_cast<int>(std::lround(row.toMeters / 0.3048))) + " ";
                break;
            case NetworkRow::Kind::Part: text += row.label + (row.warning.empty() ? " " : "! "); break;
            }
        }
        return text;
    };
    const auto idOf = [&chain](std::string_view label) {
        const auto labels = partLabels(chain);
        return chain.match[static_cast<std::size_t>(std::ranges::find(labels, label) - labels.begin())].id;
    };
    const auto l1 = idOf("L1");
    const auto t5 = idOf("T5");
    expect(!canStepPart(chain, l1, -1) && canStepPart(chain, l1, 1) && canStepPart(chain, t5, -1)
            && !canStepPart(chain, t5, 1) && canStepPart(chain, idOf("OS3"), -1)
            && canStepPart(chain, idOf("OS3"), 1) && canStepPart(chain, idOf("B2"), 1),
        "Feed steps: only the very first part has no ↑ and the very last no ↓");
    // The transformer alone at the radio: ↑ takes it to 25 ft, last there; then it swaps with
    // the shunt C; then on to 10 ft, last; past the stub; then to the feedpoint, last.
    std::vector<std::string> seen;
    for (auto step = 0; step < 7; ++step) {
        if (!stepPart(chain, t5, -1)) break;
        seen.push_back(rowsText(chain));
    }
    const std::vector<std::string> expected{
        "ANT L1 B2 0-10 OS3 10-25 C4 T5 25-66 RADIO",
        "ANT L1 B2 0-10 OS3 10-25 T4 C5 25-66 RADIO",
        "ANT L1 B2 0-10 OS3 T4 10-25 C5 25-66 RADIO",
        "ANT L1 B2 0-10 T3 OS4 10-25 C5 25-66 RADIO",
        "ANT L1 B2 T3 0-10 OS4 10-25 C5 25-66 RADIO",
        "ANT L1 T2 B3 0-10 OS4 10-25 C5 25-66 RADIO",
        "ANT T1 L2 B3 0-10 OS4 10-25 C5 25-66 RADIO",
    };
    expect(seen == expected && !canStepPart(chain, t5, -1) && !stepPart(chain, t5, -1),
        "Feed steps: ↑ walks a part from the radio to the feedpoint, place by place");
    const auto t = partIndex(chain, t5);
    expect(t && chain.match[*t].place == MatchPlace::Feedpoint,
        "Feed steps: it ends at the feedpoint");
    // And ↓ walks it back, landing first at each place.
    std::vector<std::string> back;
    while (stepPart(chain, t5, 1)) back.push_back(rowsText(chain));
    expect(back.size() == 7 && back[2] == "ANT L1 B2 0-10 T3 OS4 10-25 C5 25-66 RADIO"
            && back[4] == "ANT L1 B2 0-10 OS3 10-25 T4 C5 25-66 RADIO"
            && back.back() == "ANT L1 B2 0-10 OS3 10-25 C4 25-66 T5 RADIO"
            && chain.match[*partIndex(chain, t5)].place == MatchPlace::Radio,
        "Feed steps: ↓ walks it back, first at each place");
    // Along the line it takes the distance (and unit) of the parts there.
    stepPart(chain, t5, -1);
    const auto& moved = chain.match[*partIndex(chain, t5)];
    expect(moved.place == MatchPlace::Along && std::abs(moved.distanceMeters - 25 * 0.3048) < 1e-9
            && moved.distanceInFeet,
        "Feed steps: a part moved onto the line takes the distance of the parts there");
    // Every step survives the deck.
    const auto written = withFeedChain(example, chain);
    expect(read(written) == chain, "Feed steps: the moved part reads back where it was put");

    // No line: Feedpoint and Radio are neighbours.
    auto bare = read("CM NECWB match feedpoint series-l 1uH\nCM NECWB match radio shunt-c 100pF\n" + tail);
    const auto l = bare.match[0].id;
    expect(stepPart(bare, l, 1) && bare.match[*partIndex(bare, l)].place == MatchPlace::Radio
            && electricalOrder(bare).front() == *partIndex(bare, l) && canStepPart(bare, l, 1)
            && stepPart(bare, l, -1) && bare.match[*partIndex(bare, l)].place == MatchPlace::Feedpoint
            && !canStepPart(bare, l, -1),
        "Feed steps: with no line ↓ goes from the feedpoint to the radio, first there, and back");
    // A line, but no part along it: straight from one end to the other too.
    auto ends = read("CM NECWB feed line RG-213 length=66ft\nCM NECWB match radio shunt-c 100pF\n" + tail);
    const auto c = ends.match[0].id;
    expect(stepPart(ends, c, -1) && ends.match[0].place == MatchPlace::Feedpoint,
        "Feed steps: an empty line has no stop of its own; At places a part along it");
}

auto main() -> int
{
    testMeasuredSamples();
    testFeedChainFingerprint();
    testFeedPartSteps();
    testReferenceRunSelection();
    testSegmentCurrentDisplay();
    testHistoricalOverlayCompatibility();
    testModelBounds();
    testModelSummaries();
    testOptimizationBaselineFingerprint();
    testOptimizationBaselineCompatibility();
    testOptimizationPresets();
    testRoundTripPreservesSource();
    testUtf8BomParsing();
    testLegacyFreeFormatParsing();
    testSourceLineEditing();
    testSourceDocumentCache();
    testKnownCardsAreRecognized();
    testCompleteNec2CardCatalog();
    testSymbolResolution();
    testSymbolFunctions();
    testCardFieldEditingPreservesExpressions();
    testWireConversion();
    testInvalidWireIsDiagnosed();
    testGeometryScaleConversion();
    testGeneratedWireGeometryConversion();
    testGeometryTransformConversion();
    testSurfacePatchConversion();
    testValidModelCheck();
    testStaticModelAdequacyChecks();
    testCardValidation();
    testGenericKnownCardValidation();
    testGeometryCardOrdering();
    testDeckStructureValidation();
    testControlCardSequence();
    testBackendCompatibilityProfiles();
    testIncompleteModelCheck();
    testOrthographicProjection();
    testWireLookupAndWriting();
    testProjectionBoundsAndDistance();
    testLengthUnitConversions();
    testWireGaugeConversions();
    testAutoSegmentation();
    testStructuredModelSetup();
    testGroundSetup();
    testAnalysisRequests();
    testLoadsAndTransmissionLines();
    testNetworkDefinitions();
    testSharedSegmentDescriptions();
    testSolverCommand();
    testRadiationSweepSolverInput();
    testNecOutputParsing();
    testRepeatedSolveParsing();
    testMultiSolveDeckCheck();
    testRequestRewriteCheck();
    testSolveOutcome();
    testOptimizationObjectives();
    testAdaptiveSearch();
    testNelderMeadSearch();
    testDifferentialEvolutionSearch();
    testFrequencyPlans();
    testAverageGainClassificationIds();
    testAverageGainTestPreparation();
    testSegmentationConvergencePreparation();
    testSymbolicSegments();
    testIntegerFieldTolerance();
    testAutoSegmentationSymbols();
    testSharedTagReferences();
    testUnrenderedSegmentNumbering();
    testGainDirectionFormatting();
    testPatternSampleStep();
    testFrontToRearDefinitions();
    testPatternRequestPresets();
    testRearBoundaryAndHighAngleSteps();
    testSourceChanges();
    testSmithChartMath();
    testFrequencyBands();
    testSmithView();
    testOverlayFeedpointMatching();
    testFeedChainUnknownLines();
    testFeedChainHandWritten();
    testTouchstoneParsing();
    testTransmissionLineMath();
    testFeedChainMath();
    testFeedPlanesAfterTuning();
    testFeedChainComments();
    testMatchNetwork();
    testMatchNetworkComments();
    testFeedChainOrder();
    testFeedChainEdits();
    testFeedChainBadValues();
    testFeedChainPositions();
    testSingleStubMatch();
    testPartPositionDrag();
    testBalunMismatch();
    testFeedChainSlices();

    if (failures != 0) {
        std::cerr << failures << " test assertion(s) failed\n";
        return EXIT_FAILURE;
    }
    std::cout << "All core tests passed\n";
    return EXIT_SUCCESS;
}
