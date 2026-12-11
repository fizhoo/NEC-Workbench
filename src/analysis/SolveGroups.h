#pragma once

#include "analysis/AnalysisResult.h"
#include "nec/NecCard.h"
#include "nec/NecDocument.h"

#include <string>
#include <string_view>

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
// Cards after which a solve gives a new solution: loads, excitation, ground, lines, networks,
// kernel and interaction settings, and a new structure. FR, XQ, RP, PT, PQ, NE and NH only
// ask for (or print) a solution.
[[nodiscard]] auto isModelChangingCard(std::string_view mnemonic) -> bool;
// Whether the deck solves more than one configuration: a model-changing card between two
// execution cards (XQ, RP, NE, NH). A card before the first execution, or after the last one
// (where EN only ends the run), does not count. Workflows that strip and re-insert the
// deck's FR/XQ/RP cards cannot keep those configurations apart.
[[nodiscard]] auto changesModelBetweenSolves(std::string_view source) -> bool;
[[nodiscard]] auto changesModelBetweenSolves(const nec::NecDocument& document) -> bool;
// The cards a workflow that writes its own requests removes from the deck: FR, RP and XQ.
// Every request builder strips these; the Average Gain Test also replaces the ground (GN).
[[nodiscard]] auto isReplacedRequestCard(nec::NecCardKind kind) -> bool;
// nec2c reads consecutive LD cards as one group, likewise EX cards and NT/TL cards; any other
// card between two of them starts a new group, and the cards before it are dropped. The group
// ("LD", "EX" or "NT/TL") that removing the deck's request cards (and GN, with
// `removesGround`) would join, so that a temporary deck solves cards the deck itself drops;
// empty when there is none.
[[nodiscard]] auto groupJoinedByRemovingRequests(std::string_view source,
    bool removesGround = false) -> std::string;
[[nodiscard]] auto groupJoinedByRemovingRequests(const nec::NecDocument& document,
    bool removesGround = false) -> std::string;

// Why a workflow cannot replace the deck's FR, RP and XQ cards with its own.
enum class RequestRewriteBlock {
    None,
    // changesModelBetweenSolves
    SeveralConfigurations,
    // groupJoinedByRemovingRequests; `group` names the group
    JoinsCardGroup
};
struct RequestRewriteCheck {
    RequestRewriteBlock block{RequestRewriteBlock::None};
    std::string group;
};
[[nodiscard]] auto checkRequestRewrite(std::string_view source, bool removesGround = false)
    -> RequestRewriteCheck;
// What changed before a solve, as "after LD, EX"; empty for the first solve or when the
// solver did not echo the cards.
[[nodiscard]] auto solveChangeText(const AnalysisResult& result, int solve) -> std::string;

}
