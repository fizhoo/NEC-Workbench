#include "analysis/SolveGroups.h"

#include <algorithm>
#include <map>
#include <utility>

namespace necwb::analysis {
namespace {

template <typename Values>
auto valuesOfSolve(const Values& values, int solve) -> Values
{
    Values kept;
    for (const auto& value : values) {
        if (value.solve != solve) continue;
        kept.push_back(value);
        kept.back().solve = 0;
    }
    return kept;
}

}

auto solveCount(const AnalysisResult& result) -> int
{
    auto count = static_cast<int>(result.solveChanges.size());
    const auto include = [&count](const auto& values) {
        for (const auto& value : values) count = std::max(count, value.solve + 1);
    };
    include(result.feedpoints);
    include(result.currents);
    include(result.radiation);
    return count;
}

auto resultForSolve(const AnalysisResult& result, int solve) -> AnalysisResult
{
    AnalysisResult kept;
    kept.feedpoints = valuesOfSolve(result.feedpoints, solve);
    kept.currents = valuesOfSolve(result.currents, solve);
    kept.radiation = valuesOfSolve(result.radiation, solve);
    std::map<std::pair<double, int>, int> patternNumbers;
    std::map<double, int> patternsAt;
    for (auto& sample : kept.radiation) {
        const auto [number, added] = patternNumbers.try_emplace(
            {sample.frequencyMHz, sample.patternIndex}, patternsAt[sample.frequencyMHz]);
        if (added) ++patternsAt[sample.frequencyMHz];
        sample.patternIndex = number->second;
    }
    if (hasUsableResults(kept)) kept.solveChanges.emplace_back();
    kept.averagePowerGain = result.averagePowerGain;
    kept.averagingSolidAnglePi = result.averagingSolidAnglePi;
    kept.referenceImpedanceOhms = result.referenceImpedanceOhms;
    return kept;
}

auto lastSolve(AnalysisResult result) -> AnalysisResult
{
    const auto count = solveCount(result);
    return count <= 1 ? std::move(result) : resultForSolve(result, count - 1);
}

auto solveChangeText(const AnalysisResult& result, int solve) -> std::string
{
    if (solve < 0 || solve >= static_cast<int>(result.solveChanges.size())) return {};
    const auto& cards = result.solveChanges[static_cast<std::size_t>(solve)];
    if (cards.empty()) return {};
    std::string text = "after ";
    for (std::size_t index = 0; index < cards.size(); ++index) {
        if (index != 0) text += ", ";
        text += cards[index];
    }
    return text;
}

}
