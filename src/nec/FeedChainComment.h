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
//   CM NECWB match 10ft open-stub RG-213 length=2.4ft
//   CM NECWB match radio short-stub custom z0=50 vf=0.66 loss=0.5dB/100ft@10MHz length=1.6m
//   CM NECWB match radio balun 4:1 loss=0.2dB
//
// "loss" belongs to a custom line, its second point being optional; "source" names the
// source by tag and segment when the deck has more than one. The balun ratio is antenna
// side : radio side. A "match" line is one part: its place (feedpoint, radio, or a distance
// from the antenna along the line such as 10ft or 3.2m), its kind (series-l, shunt-l,
// series-c, shunt-c, series-r, shunt-r, transformer, line, open-stub, short-stub, balun) and
// its value, with q= for an inductor or capacitor and loss=<dB> for the balun; a line or stub
// is written like a feed line, a custom one with an optional loss= (lossless without). Parts
// at the same place are in the order listed, from the antenna toward the radio. The balun has
// two spellings: "feed balun … at=" puts it last among the feedpoint parts or first among the
// radio ones, as every deck before positioned parts has it, and "match <place> balun" puts it
// where it is listed. docs/design/feed-chain-order.md has the whole grammar.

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
    // Read, but without effect: a loss line for a preset line, or a balun another one
    // overrides. Kept unless a line of its kind is written in its place.
    bool ignored{};
};

struct FeedChainRead {
    // Nothing when the deck has no feed lines.
    std::optional<model::FeedChain> chain;
    // Lines that could not be read, or that were read with a warning (a part along the line
    // where it cannot be, a balun another one overrides); the chain holds what the others say.
    std::vector<FeedChainIssue> issues;
    // Every feed and match line, by line number, whether it could be read or not.
    std::vector<std::size_t> lineNumbers;
    // The lines that were read, in order. A line missing here (unreadable, or written by a
    // newer Workbench) is never changed or removed when the chain is written.
    std::vector<FeedChainLine> readLines;
    // The balun that counts is written as a match line.
    bool orderedBalun{};
};

[[nodiscard]] auto readFeedChain(const NecDocument& document) -> FeedChainRead;
// The lines that describe a chain, without line endings; none for an empty chain. The balun is
// written as a feed line when it is last at the feedpoint end or first at the radio end, the
// places that spelling gives it, unless orderedBalun asks for a match line; otherwise as a match
// line, among the others in list order.
[[nodiscard]] auto feedChainLines(const model::FeedChain& chain, bool orderedBalun = false)
    -> std::vector<std::string>;
// A feed system as the measured file remembers it (docs/design/feed-chain-order.md §19): its
// canonical lines, the parts in electrical order and the balun spelled as a match line among
// them, so two chains that are the same network (==) give the same lines; and a hash of them
// that tells whether the feed system has changed since. No chain, or an empty one, has no lines
// and the hash of nothing.
struct FeedChainFingerprint {
    std::vector<std::string> lines{};
    std::string hash{};
    auto operator==(const FeedChainFingerprint&) const -> bool = default;
};
[[nodiscard]] auto feedChainFingerprint(const std::optional<model::FeedChain>& chain)
    -> FeedChainFingerprint;
// The hash of some canonical lines: 16 hex digits of a 64-bit FNV-1a over the lines, each
// ended by a newline. Stable across platforms and runs, as it is saved.
[[nodiscard]] auto feedChainHash(const std::vector<std::string>& lines) -> std::string;

// The source with its feed and match lines changed to say the chain, or removed for nothing or
// an empty chain, changing as few lines as it can: a line that says the same keeps its text, a
// changed one is replaced where it stands, and a new one goes beside its neighbours. A feed or
// match line that could not be read is kept as it is, where it is. With no readable lines, new
// ones go where the first unreadable one is, else at the end of the opening comment block,
// before its CE; a deck with no opening block gets one, ended by CE. Removing the last feed
// lines from a block that holds nothing else removes its CE too, giving back the deck as it
// was before the chain was added. A balun line another one overrides is kept while it stays
// overridden; when it would count once written (the balun removed, or the one that counts
// written above it), every balun line but the one that counts is removed, so the deck never
// reads back a balun other than the chain's.
[[nodiscard]] auto withFeedChain(std::string_view source,
    const std::optional<model::FeedChain>& chain) -> std::string;

}
