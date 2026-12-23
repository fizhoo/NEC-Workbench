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
//   CM NECWB match feedpoint shunt-c 120pF q=500
//   CM NECWB match feedpoint series-l 1.2uH
//   CM NECWB match radio short-stub custom z0=50 vf=0.66 loss=0.5dB/100ft@10MHz length=1.6m
//
// "loss" belongs to a custom line, its second point being optional; "source" names the
// source by tag and segment when the deck has more than one. The balun ratio is antenna
// side : radio side. A "match" line is one part of the matching network: its place
// (feedpoint or radio), its kind (series-l, shunt-l, series-c, shunt-c, series-r, shunt-r,
// transformer, line, open-stub, short-stub) and its value, with q= for an inductor or
// capacitor; a line or stub is written like a feed line, a custom one with an optional
// loss= (lossless without). Each place's parts are listed from the antenna toward the radio.

// A CM line that starts "NECWB": Workbench's own, which no solver is given.
[[nodiscard]] auto isWorkbenchComment(std::string_view line) -> bool;

struct FeedChainIssue {
    std::size_t lineNumber{};
    std::string message;
};

// A feed or match line that was read, with its meaning as Workbench writes it.
struct FeedChainLine {
    std::size_t lineNumber{};
    std::string canonical;
    // Read, but without effect: a loss line for a preset line. Kept unless a loss is written.
    bool ignored{};
};

struct FeedChainRead {
    // Nothing when the deck has no feed lines.
    std::optional<model::FeedChain> chain;
    // Lines that could not be read; the chain holds what the others say.
    std::vector<FeedChainIssue> issues;
    // Every feed and match line, by line number, whether it could be read or not.
    std::vector<std::size_t> lineNumbers;
    // The lines that were read, in order. A line missing here (unreadable, or written by a
    // newer Workbench) is never changed or removed when the chain is written.
    std::vector<FeedChainLine> readLines;
};

[[nodiscard]] auto readFeedChain(const NecDocument& document) -> FeedChainRead;
// The lines that describe a chain, without line endings; none for an empty chain.
[[nodiscard]] auto feedChainLines(const model::FeedChain& chain) -> std::vector<std::string>;
// The source with its feed and match lines changed to say the chain, or removed for nothing or
// an empty chain, changing as few lines as it can: a line that says the same keeps its text, a
// changed one is replaced where it stands, and a new one goes beside its neighbours. A feed or
// match line that could not be read is kept as it is, where it is. With no readable lines, new
// ones go where the first unreadable one is, else at the end of the opening comment block,
// before its CE; a deck with no opening block gets one, ended by CE. Removing the last feed
// lines from a block that holds nothing else removes its CE too, giving back the deck as it
// was before the chain was added.
[[nodiscard]] auto withFeedChain(std::string_view source,
    const std::optional<model::FeedChain>& chain) -> std::string;

}
