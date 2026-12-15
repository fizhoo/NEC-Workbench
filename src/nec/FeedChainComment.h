#pragma once

#include "model/FeedChain.h"
#include "nec/NecDocument.h"

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace necwb::nec {

// The feed chain lives in the deck as comment lines in the opening CM block, which every NEC
// program reads past, and which Workbench keeps out of the solver's input:
//
//   CM NECWB feed balun 4:1 at=feedpoint loss=0.2dB
//   CM NECWB feed line RG-213 length=66ft
//   CM NECWB feed line custom z0=50 vf=0.66 length=20m
//   CM NECWB feed loss 1.1dB/100ft@10MHz 3.8dB/100ft@100MHz
//   CM NECWB feed source 1 11
//
// "loss" belongs to a custom line, its second point being optional; "source" names the
// source by tag and segment when the deck has more than one. The balun ratio is antenna
// side : radio side.

// A CM line that starts "NECWB": Workbench's own, which no solver is given.
[[nodiscard]] auto isWorkbenchComment(std::string_view line) -> bool;

struct FeedChainIssue {
    std::size_t lineNumber{};
    std::string message;
};

struct FeedChainRead {
    // Nothing when the deck has no feed lines.
    std::optional<model::FeedChain> chain;
    // Lines that could not be read; the chain holds what the others say.
    std::vector<FeedChainIssue> issues;
    // Every feed line, by line number.
    std::vector<std::size_t> lineNumbers;
};

[[nodiscard]] auto readFeedChain(const NecDocument& document) -> FeedChainRead;
// The lines that describe a chain, without line endings; none for an empty chain.
[[nodiscard]] auto feedChainLines(const model::FeedChain& chain) -> std::vector<std::string>;
// The source with its feed lines replaced by the chain's, or removed for nothing or an empty
// chain. New lines go where the first old one was, else at the end of the opening comment
// block, before its CE; a deck with no opening block gets one, ended by CE. Removing the last
// feed lines from a block that holds nothing else removes its CE too, giving back the deck as
// it was before the chain was added.
[[nodiscard]] auto withFeedChain(std::string_view source,
    const std::optional<model::FeedChain>& chain) -> std::string;

}
