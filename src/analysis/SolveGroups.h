#pragma once

#include "analysis/AnalysisResult.h"

#include <string>

namespace necwb::analysis {

// A deck can solve the same frequencies again after changing the model (FR, XQ, LD, FR, XQ).
// The parser numbers each such solve; these pick one out so that no view mixes them.

// How many solves the result holds: 1 for an ordinary deck, 0 with no results.
[[nodiscard]] auto solveCount(const AnalysisResult& result) -> int;
// The values of one solve (0-based) as a result of its own, numbered as an ordinary run's:
// every value in solve 0, and each frequency's RP tables counted from 0.
[[nodiscard]] auto resultForSolve(const AnalysisResult& result, int solve) -> AnalysisResult;
// The deck's last solve: the model as its last cards leave it. The result itself when it has
// only one.
[[nodiscard]] auto lastSolve(AnalysisResult result) -> AnalysisResult;
// What changed before a solve, as "after LD, EX"; empty for the first solve or when the
// solver did not echo the cards.
[[nodiscard]] auto solveChangeText(const AnalysisResult& result, int solve) -> std::string;

}
