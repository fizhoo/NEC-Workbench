#include "nec/FeedChainComment.h"

#include "nec/NecParser.h"
#include "nec/NecSourceEditor.h"
#include "nec/ParseNumber.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <map>
#include <span>
#include <sstream>
#include <utility>

namespace necwb::nec {
namespace {

auto lower(std::string_view text) -> std::string
{
    std::string result(text);
    std::ranges::transform(result, result.begin(),
        [](unsigned char character) { return static_cast<char>(std::tolower(character)); });
    return result;
}

auto tokens(std::string_view line) -> std::vector<std::string_view>
{
    std::vector<std::string_view> result;
    std::size_t at = 0;
    while (at < line.size()) {
        while (at < line.size() && std::isspace(static_cast<unsigned char>(line[at]))) ++at;
        const auto start = at;
        while (at < line.size() && !std::isspace(static_cast<unsigned char>(line[at]))) ++at;
        if (at > start) result.push_back(line.substr(start, at - start));
    }
    return result;
}

// The words after CM, or nothing for a line that is not a CM card.
auto commentWords(std::string_view line) -> std::optional<std::vector<std::string_view>>
{
    if (line.starts_with("\xEF\xBB\xBF")) line.remove_prefix(3);
    const auto first = line.find_first_not_of(" \t");
    if (first == std::string_view::npos || line.size() - first < 2
        || lower(line.substr(first, 2)) != "cm")
        return std::nullopt;
    return tokens(line.substr(first + 2));
}

auto withoutSuffix(std::string_view text, std::string_view suffix) -> std::string_view
{
    if (text.size() >= suffix.size()
        && lower(text.substr(text.size() - suffix.size())) == lower(suffix))
        text.remove_suffix(suffix.size());
    return text;
}

auto number(std::string_view text) -> std::optional<double>
{
    double value{};
    if (!parseNumber(text, value)) return std::nullopt;
    return value;
}

auto format(double value) -> std::string
{
    std::ostringstream output;
    output.precision(10);
    output << value;
    return output.str();
}

// "4:1" or "2.25:1"; a bare number is the ratio to 1.
auto ratio(std::string_view text) -> std::optional<double>
{
    const auto colon = text.find(':');
    if (colon == std::string_view::npos) return number(text);
    const auto antenna = number(text.substr(0, colon));
    const auto radio = number(text.substr(colon + 1));
    if (!antenna || !radio || *radio <= 0.0) return std::nullopt;
    return *antenna / *radio;
}

// "1.1dB/100ft@10MHz".
auto lossPoint(std::string_view text) -> std::optional<model::LineLossPoint>
{
    const auto at = text.find('@');
    if (at == std::string_view::npos) return std::nullopt;
    const auto loss = number(withoutSuffix(withoutSuffix(text.substr(0, at), "/100ft"), "dB"));
    const auto frequency = number(withoutSuffix(text.substr(at + 1), "MHz"));
    if (!loss || !frequency || *loss < 0.0 || *frequency <= 0.0) return std::nullopt;
    return model::LineLossPoint{*frequency, *loss};
}

struct KeyValue {
    std::string key;
    std::string_view value;
};

auto keyValue(std::string_view word) -> std::optional<KeyValue>
{
    const auto equals = word.find('=');
    if (equals == std::string_view::npos || equals == 0) return std::nullopt;
    return KeyValue{lower(word.substr(0, equals)), word.substr(equals + 1)};
}

// A line's words: its type, then length= and, for a custom line, z0= and vf=; inlineLoss also
// takes a custom line's loss=, without which it is lossless.
// A match line (a part) keeps a number out of range, such as a negative length or a Z0 of 0, which
// model::partProblem then reports, so the part stays listed; the main feed line refuses it.
auto readLine(std::span<const std::string_view> words, const std::string& what, bool inlineLoss,
    model::FeedLine& line) -> std::optional<std::string>
{
    const auto part = inlineLoss;
    if (words.empty()) return what + " needs a type: a preset name or custom";
    const auto custom = lower(words[0]) == model::CustomLineType;
    if (custom) {
        line.type = model::CustomLineType;
    } else if (const auto* preset = model::findFeedLinePreset(words[0])) {
        line.type = std::string(preset->name);
    } else {
        return "Unknown " + lower(what) + " type \"" + std::string(words[0]) + "\"";
    }
    auto hasLength = false;
    for (const auto word : words.subspan(1)) {
        const auto pair = keyValue(word);
        if (pair && pair->key == "length") {
            const auto feet = lower(pair->value).ends_with("ft");
            const auto meters = !feet && lower(pair->value).ends_with('m');
            const auto value = number(pair->value.substr(0, pair->value.size()
                - (feet ? 2 : meters ? 1 : 0)));
            if (!value || (!part && *value < 0.0) || (!feet && !meters))
                return what + " length must be 0 or more, in ft or m";
            line.lengthInFeet = feet;
            line.lengthMeters = feet ? *value * 0.3048 : *value;
            hasLength = true;
        } else if (custom && pair && pair->key == "z0") {
            const auto value = number(withoutSuffix(pair->value, "ohm"));
            if (!value || (!part && *value <= 0.0)) return what + " z0 must be above 0 Ω";
            line.characteristicImpedanceOhms = *value;
        } else if (custom && pair && pair->key == "vf") {
            const auto value = number(pair->value);
            if (!value || (!part && (*value <= 0.0 || *value > 1.0)))
                return what + " vf must be above 0 and at most 1";
            line.velocityFactor = *value;
        } else if (custom && inlineLoss && pair && pair->key == "loss") {
            const auto point = lossPoint(pair->value);
            if (!point) return what + " loss: expected such as loss=1.1dB/100ft@10MHz";
            line.loss = *point;
        } else {
            return what + ": unknown \"" + std::string(word) + "\"; expected length="
                + (custom ? inlineLoss ? ", z0=, vf= or loss=" : ", z0= or vf=" : "");
        }
    }
    if (!hasLength) return what + " needs length=<ft or m>";
    return std::nullopt;
}

struct MatchKindName {
    model::MatchKind kind;
    std::string_view name;
};

constexpr std::array MatchKindNames{
    MatchKindName{model::MatchKind::SeriesInductor, "series-l"},
    MatchKindName{model::MatchKind::ShuntInductor, "shunt-l"},
    MatchKindName{model::MatchKind::SeriesCapacitor, "series-c"},
    MatchKindName{model::MatchKind::ShuntCapacitor, "shunt-c"},
    MatchKindName{model::MatchKind::SeriesResistor, "series-r"},
    MatchKindName{model::MatchKind::ShuntResistor, "shunt-r"},
    MatchKindName{model::MatchKind::Transformer, "transformer"},
    MatchKindName{model::MatchKind::SeriesLine, "line"},
    MatchKindName{model::MatchKind::OpenStub, "open-stub"},
    MatchKindName{model::MatchKind::ShortStub, "short-stub"},
    MatchKindName{model::MatchKind::Balun, "balun"},
};

auto matchKindName(model::MatchKind kind) -> std::string_view
{
    return std::ranges::find(MatchKindNames, kind, &MatchKindName::kind)->name;
}

struct UnitScale {
    std::string_view suffix;
    double scale;
};

// A value with one of its units, such as 1.2uH or 120pF; the longest suffix that fits wins.
auto withUnit(std::string_view text, std::span<const UnitScale> units) -> std::optional<double>
{
    for (const auto& unit : units) {
        if (text.size() <= unit.suffix.size()
            || lower(text.substr(text.size() - unit.suffix.size())) != lower(unit.suffix))
            continue;
        const auto value = number(text.substr(0, text.size() - unit.suffix.size()));
        if (value) return *value * unit.scale;
    }
    return std::nullopt;
}

constexpr std::array InductanceUnits{UnitScale{"pH", 1e-12}, UnitScale{"nH", 1e-9},
    UnitScale{"uH", 1e-6}, UnitScale{"\xC2\xB5H", 1e-6}, UnitScale{"mH", 1e-3}, UnitScale{"H", 1.0}};
constexpr std::array CapacitanceUnits{UnitScale{"pF", 1e-12}, UnitScale{"nF", 1e-9},
    UnitScale{"uF", 1e-6}, UnitScale{"\xC2\xB5" "F", 1e-6}, UnitScale{"mF", 1e-3}, UnitScale{"F", 1.0}};
constexpr std::array ResistanceUnits{UnitScale{"kohm", 1e3}, UnitScale{"ohm", 1.0},
    UnitScale{"\xCE\xA9", 1.0}};

// A distance along the line, "10ft" or "3.2m": meters, and whether it was in feet. Nothing
// for anything else; a negative one is refused by the caller.
auto distance(std::string_view text) -> std::optional<std::pair<double, bool>>
{
    const auto feet = lower(text).ends_with("ft");
    const auto meters = !feet && lower(text).ends_with('m');
    if (!feet && !meters) return std::nullopt;
    const auto value = number(text.substr(0, text.size() - (feet ? 2 : 1)));
    if (!value || !std::isfinite(*value)) return std::nullopt;
    return std::pair{feet ? *value * 0.3048 : *value, feet};
}

// "feedpoint", "radio", or a distance along the line.
auto readPlace(std::string_view text, model::MatchElement& element) -> std::optional<std::string>
{
    const auto place = lower(text);
    if (place == "feedpoint") {
        element.place = model::MatchPlace::Feedpoint;
    } else if (place == "radio") {
        element.place = model::MatchPlace::Radio;
    } else if (const auto along = distance(text)) {
        if (along->first < 0.0)
            return std::string("Match part: a distance along the line must be 0 or more, in ft or m");
        element.place = model::MatchPlace::Along;
        element.distanceMeters = along->first;
        element.distanceInFeet = along->second;
    } else {
        return "Match part: unknown place \"" + std::string(text)
            + "\"; expected feedpoint, radio or a distance such as 10ft or 3m";
    }
    return std::nullopt;
}

auto placeText(const model::MatchElement& element) -> std::string
{
    switch (element.place) {
    case model::MatchPlace::Feedpoint: return "feedpoint";
    case model::MatchPlace::Radio: return "radio";
    case model::MatchPlace::Along: break;
    }
    return element.distanceInFeet ? format(element.distanceMeters / 0.3048) + "ft"
                                  : format(element.distanceMeters) + "m";
}

// A balun's "loss=0.2dB": any number, a negative one kept for model::partProblem to report.
auto balunLoss(std::string_view text) -> std::optional<double>
{
    return number(withoutSuffix(text, "dB"));
}

// "match feedpoint shunt-c 120pF q=500", "match radio line RG-213 length=2m",
// "match 10ft open-stub RG-213 length=2.4ft", "match feedpoint balun 4:1 loss=0.2dB".
auto readMatch(std::span<const std::string_view> words, model::MatchElement& element)
    -> std::optional<std::string>
{
    if (words.size() < 2)
        return std::string("Match part needs a place and a kind, such as feedpoint shunt-c 120pF");
    if (auto error = readPlace(words[0], element)) return error;
    const auto kind = std::ranges::find(MatchKindNames, lower(words[1]), &MatchKindName::name);
    if (kind == MatchKindNames.end()) {
        return "Match part: unknown kind \"" + std::string(words[1]) + "\"; expected series-l, "
               "shunt-l, series-c, shunt-c, series-r, shunt-r, transformer, line, open-stub, "
               "short-stub or balun";
    }
    element.kind = kind->kind;
    const auto rest = words.subspan(2);
    if (model::isLineElement(element.kind)) return readLine(rest, "Match line", true, element.line);
    if (element.kind == model::MatchKind::Balun) {
        // A ratio of 0 or less is kept, listed and reported (model::partProblem).
        const auto value = rest.empty() ? std::nullopt : ratio(rest[0]);
        if (!value)
            return std::string("Match balun needs a ratio such as 4:1 (antenna side : radio side)");
        element.value = *value;
        for (const auto word : rest.subspan(1)) {
            const auto pair = keyValue(word);
            const auto loss = pair && pair->key == "loss" ? balunLoss(pair->value) : std::nullopt;
            if (!loss) {
                return "Match balun: unknown \"" + std::string(word)
                    + "\"; expected loss=<dB>";
            }
            element.lossDb = *loss;
        }
        return std::nullopt;
    }
    if (rest.empty()) return "Match " + std::string(kind->name) + " needs a value";
    using model::MatchKind;
    std::optional<double> value;
    std::string expected;
    switch (element.kind) {
    case MatchKind::SeriesInductor:
    case MatchKind::ShuntInductor:
        value = withUnit(rest[0], InductanceUnits);
        expected = "an inductance such as 1.2uH";
        break;
    case MatchKind::SeriesCapacitor:
    case MatchKind::ShuntCapacitor:
        value = withUnit(rest[0], CapacitanceUnits);
        expected = "a capacitance such as 120pF";
        break;
    case MatchKind::SeriesResistor:
    case MatchKind::ShuntResistor:
        value = withUnit(rest[0], ResistanceUnits);
        expected = "a resistance such as 10ohm";
        break;
    default:
        value = ratio(rest[0]);
        expected = "a ratio such as 4:1 (antenna side : radio side)";
        break;
    }
    // A value of 0 or less is kept, listed and reported (model::partProblem).
    if (!value) return "Match " + std::string(kind->name) + " needs " + expected;
    element.value = *value;
    for (const auto word : rest.subspan(1)) {
        const auto pair = keyValue(word);
        double q{};
        if (!model::isReactiveElement(element.kind) || !pair || pair->key != "q"
            || !parseNumber(pair->value, q)) {
            return "Match " + std::string(kind->name) + ": unknown \"" + std::string(word) + "\""
                + (model::isReactiveElement(element.kind) ? "; expected q=<above 0>" : "");
        }
        element.q = q;
    }
    return std::nullopt;
}

auto lineText(const model::FeedLine& line, bool inlineLoss) -> std::string
{
    const auto custom = line.type == model::CustomLineType;
    auto text = line.type;
    if (custom) {
        text += " z0=" + format(line.characteristicImpedanceOhms)
            + " vf=" + format(line.velocityFactor);
        if (inlineLoss && line.loss.dbPer100Feet > 0.0) {
            text += " loss=" + format(line.loss.dbPer100Feet) + "dB/100ft@"
                + format(line.loss.frequencyMHz) + "MHz";
        }
    }
    text += " length=" + (line.lengthInFeet ? format(line.lengthMeters / 0.3048) + "ft"
                                            : format(line.lengthMeters) + "m");
    return text;
}

auto matchText(const model::MatchElement& element) -> std::string
{
    using model::MatchKind;
    auto text = "CM NECWB match " + placeText(element) + " "
        + std::string(matchKindName(element.kind)) + " ";
    if (model::isLineElement(element.kind)) return text + lineText(element.line, true);
    if (element.kind == MatchKind::Balun) {
        text += format(element.value) + ":1";
        if (element.lossDb != 0.0) text += " loss=" + format(element.lossDb) + "dB";
        return text;
    }
    switch (element.kind) {
    case MatchKind::SeriesInductor:
    case MatchKind::ShuntInductor:
        text += element.value < 1e-6 ? format(element.value * 1e9) + "nH"
                                     : format(element.value * 1e6) + "uH";
        break;
    case MatchKind::SeriesCapacitor:
    case MatchKind::ShuntCapacitor:
        text += element.value < 1e-9 ? format(element.value * 1e12) + "pF"
                                     : format(element.value * 1e9) + "nF";
        break;
    case MatchKind::SeriesResistor:
    case MatchKind::ShuntResistor: text += format(element.value) + "ohm"; break;
    default: text += format(element.value) + ":1"; break;
    }
    if (element.q && model::isReactiveElement(element.kind)) text += " q=" + format(*element.q);
    return text;
}

// The balun in its first spelling, which says it is the last part at the feedpoint end or the
// first at the radio end.
auto balunText(const model::MatchElement& balun) -> std::string
{
    auto text = "CM NECWB feed balun " + format(balun.value) + ":1 at="
        + (balun.place == model::MatchPlace::Radio ? "radio" : "feedpoint");
    if (balun.lossDb != 0.0) text += " loss=" + format(balun.lossDb) + "dB";
    return text;
}

auto feedLineText(const model::FeedLine& line) -> std::string
{
    return "CM NECWB feed line " + lineText(line, false);
}

auto lossText(std::span<const model::LineLossPoint> points) -> std::string
{
    std::string text = "CM NECWB feed loss";
    for (const auto& point : points) {
        text += " " + format(point.dbPer100Feet) + "dB/100ft@" + format(point.frequencyMHz)
            + "MHz";
    }
    return text;
}

auto sourceText(std::pair<int, int> source) -> std::string
{
    return "CM NECWB feed source " + std::to_string(source.first) + " "
        + std::to_string(source.second);
}

class LineReader {
public:
    LineReader(model::FeedChain& chain, bool& hasLoss, std::vector<model::LineLossPoint>& loss,
        std::optional<model::MatchElement>& balun)
        : chain_(chain), hasLoss_(hasLoss), loss_(loss), balun_(balun)
    {
    }

    // The reason a line was refused, or nothing.
    auto read(std::span<const std::string_view> words) -> std::optional<std::string>
    {
        if (words.empty()) return "Feed line names nothing: balun, line, loss or source";
        const auto kind = lower(words[0]);
        const auto rest = words.subspan(1);
        if (kind == "balun") return balun(rest);
        if (kind == "line") return line(rest);
        if (kind == "loss") return loss(rest);
        if (kind == "source") return source(rest);
        return "Unknown feed item \"" + std::string(words[0])
            + "\": expected balun, line, loss or source";
    }

private:
    auto balun(std::span<const std::string_view> words) -> std::optional<std::string>
    {
        model::MatchElement balun;
        balun.kind = model::MatchKind::Balun;
        const auto value = words.empty() ? std::nullopt : ratio(words[0]);
        if (!value)
            return std::string("Feed balun needs a ratio such as 4:1 (antenna side : radio side)");
        balun.value = *value;
        for (const auto word : words.subspan(1)) {
            const auto pair = keyValue(word);
            if (pair && pair->key == "at" && lower(pair->value) == "feedpoint") {
                balun.place = model::MatchPlace::Feedpoint;
            } else if (pair && pair->key == "at" && lower(pair->value) == "radio") {
                balun.place = model::MatchPlace::Radio;
            } else if (pair && pair->key == "at" && distance(pair->value)) {
                return "Feed balun: at= is feedpoint or radio; a balun along the line is written "
                       "as a match part, such as CM NECWB match "
                    + std::string(pair->value) + " balun " + std::string(words[0]);
            } else if (pair && pair->key == "loss") {
                const auto loss = balunLoss(pair->value);
                if (!loss) return "Feed balun loss: expected such as loss=0.2dB";
                balun.lossDb = *loss;
            } else {
                return "Feed balun: unknown \"" + std::string(word)
                    + "\"; expected at=feedpoint, at=radio or loss=<dB>";
            }
        }
        balun_ = balun;
        return std::nullopt;
    }

    auto line(std::span<const std::string_view> words) -> std::optional<std::string>
    {
        model::FeedLine line;
        if (auto error = readLine(words, "Feed line", false, line)) return error;
        chain_.line = line;
        return std::nullopt;
    }

    auto loss(std::span<const std::string_view> words) -> std::optional<std::string>
    {
        if (words.empty() || words.size() > 2)
            return std::string("Feed loss needs one or two points such as 1.1dB/100ft@10MHz");
        std::vector<model::LineLossPoint> points;
        for (const auto word : words) {
            const auto point = lossPoint(word);
            if (!point) return "Feed loss: cannot read \"" + std::string(word)
                + "\"; expected such as 1.1dB/100ft@10MHz";
            points.push_back(*point);
        }
        if (points.size() == 2 && points[0].frequencyMHz == points[1].frequencyMHz)
            return std::string("Feed loss: the two points need different frequencies");
        loss_ = std::move(points);
        hasLoss_ = true;
        return std::nullopt;
    }

    auto source(std::span<const std::string_view> words) -> std::optional<std::string>
    {
        int tag{};
        int segment{};
        if (words.size() != 2 || !parseNumber(words[0], tag) || !parseNumber(words[1], segment)
            || tag < 1 || segment < 1)
            return std::string("Feed source needs a tag and a segment, such as 1 11");
        chain_.source = std::pair{tag, segment};
        return std::nullopt;
    }

    model::FeedChain& chain_;
    bool& hasLoss_;
    std::vector<model::LineLossPoint>& loss_;
    std::optional<model::MatchElement>& balun_;
};

// The words after "NECWB <item>", or nothing for another line.
auto workbenchWords(std::string_view line, std::string_view item)
    -> std::optional<std::vector<std::string_view>>
{
    auto words = commentWords(line);
    if (!words || words->size() < 2 || lower((*words)[0]) != "necwb" || lower((*words)[1]) != item)
        return std::nullopt;
    words->erase(words->begin(), words->begin() + 2);
    return words;
}

// What a written line is about: "match" for a matching part, else the feed item (balun, line,
// loss or source), so a changed value replaces the line that held the old one.
auto lineItem(std::string_view line) -> std::string_view
{
    const auto words = tokens(line);
    if (words.size() < 3) return {};
    return words[2] == "match" ? words[2] : words.size() > 3 ? words[3] : std::string_view{};
}

}

auto isWorkbenchComment(std::string_view line) -> bool
{
    const auto words = commentWords(line);
    return words && !words->empty() && lower(words->front()) == "necwb";

}

namespace {

// The balun's legacy spelling (feed balun … at=) applies: it is the last part at the feedpoint
// end, or the first at the radio end, as decks before positioned parts always had it.
auto legacyBalun(const model::FeedChain& chain) -> bool
{
    const auto balun = model::balunIndex(chain);
    if (!balun) return false;
    const auto place = chain.match[*balun].place;
    if (place == model::MatchPlace::Along) return false;
    const auto order = model::electricalOrder(chain);
    const auto at = std::ranges::find(order, *balun);
    if (place == model::MatchPlace::Feedpoint) {
        const auto next = std::next(at);
        return next == order.end() || chain.match[*next].place != model::MatchPlace::Feedpoint;
    }
    return at == order.begin() || chain.match[*std::prev(at)].place != model::MatchPlace::Radio;
}

}

auto readFeedChain(const NecDocument& document) -> FeedChainRead
{
    FeedChainRead read;
    model::FeedChain chain;
    auto hasLoss = false;
    std::vector<model::LineLossPoint> loss;
    std::size_t lossLine{};
    std::optional<model::MatchElement> feedBalun;
    LineReader reader(chain, hasLoss, loss, feedBalun);
    // The line each part was read from, as chain.match is ordered.
    std::vector<std::size_t> partLines;
    // The balun that counts, the line it was read from, whether that is a match line, and how
    // many other parts were listed before it. It is placed when all are read: the last balun
    // line counts, in either spelling. A feed balun goes where that spelling puts it, last at
    // the feedpoint end or first at the radio end, wherever its line is; a match one where it
    // is listed.
    struct Balun {
        model::MatchElement element;
        std::size_t lineNumber{};
        bool ordered{};
        std::size_t slot{};
    };
    std::optional<Balun> balun;
    const auto addBalun = [&](model::MatchElement element, std::size_t lineNumber, bool ordered) {
        // Two feed baluns are as before: the last counts and the earlier one is overridden as
        // any feed item is. With a match balun, the one overridden is kept as written.
        if (balun && (ordered || balun->ordered)) {
            for (auto& line : read.readLines) {
                if (line.lineNumber == balun->lineNumber) line.ignored = true;
            }
            read.issues.push_back({balun->lineNumber, "A feed system has one balun: line "
                    + std::to_string(lineNumber) + "'s counts, not this one"});
        }
        balun = Balun{std::move(element), lineNumber, ordered, chain.match.size()};
    };
    for (const auto& card : document.cards()) {
        if (card.mnemonic != "CM") continue;
        if (const auto words = workbenchWords(card.sourceText, "match")) {
            read.lineNumbers.push_back(card.lineNumber);
            model::MatchElement element;
            if (const auto error = readMatch(*words, element)) {
                read.issues.push_back({card.lineNumber, *error});
                continue;
            }
            read.readLines.push_back({card.lineNumber, matchText(element)});
            if (element.kind == model::MatchKind::Balun) {
                addBalun(std::move(element), card.lineNumber, true);
            } else {
                chain.match.push_back(std::move(element));
                partLines.push_back(card.lineNumber);
            }
            continue;
        }
        const auto words = workbenchWords(card.sourceText, "feed");
        if (!words) continue;
        read.lineNumbers.push_back(card.lineNumber);
        const auto hadLoss = hasLoss;
        feedBalun.reset();
        if (const auto error = reader.read(*words)) {
            read.issues.push_back({card.lineNumber, *error});
            continue;
        }
        if (hasLoss && !hadLoss) lossLine = card.lineNumber;
        // What this line said, as the writer would say it: each item replaces the last of its kind.
        const auto item = lower((*words)[0]);
        read.readLines.push_back({card.lineNumber, item == "balun" ? balunText(*feedBalun)
                : item == "line"                                   ? feedLineText(*chain.line)
                : item == "loss"                                   ? lossText(loss)
                                                                   : sourceText(*chain.source)});
        if (feedBalun) addBalun(*feedBalun, card.lineNumber, false);
    }
    if (read.lineNumbers.empty()) return read;
    if (balun) {
        const auto slot = balun->ordered ? balun->slot
            : balun->element.place == model::MatchPlace::Radio ? 0 : chain.match.size();
        chain.match.insert(chain.match.begin() + static_cast<std::ptrdiff_t>(slot), balun->element);
        partLines.insert(partLines.begin() + static_cast<std::ptrdiff_t>(slot), balun->lineNumber);
        read.orderedBalun = balun->ordered;
    }
    if (hasLoss) {
        if (chain.line && chain.line->type == model::CustomLineType) {
            chain.line->loss = loss[0];
            if (loss.size() > 1) chain.line->secondLoss = loss[1];
        } else {
            for (auto& line : read.readLines) {
                if (lineItem(line.canonical) == "loss") line.ignored = true;
            }
            read.issues.push_back({lossLine, "Feed loss applies only to a custom line; a preset "
                                             "line uses its datasheet loss"});
        }
    } else if (chain.line && chain.line->type == model::CustomLineType) {
        read.issues.push_back({read.lineNumbers.front(),
            "A custom feed line needs its loss: add CM NECWB feed loss 1.1dB/100ft@10MHz"});
    }
    for (const auto& warning : model::partWarnings(chain))
        read.issues.push_back({partLines[warning.index], warning.message});
    read.chain = std::move(chain);
    return read;
}

auto feedChainLines(const model::FeedChain& chain, bool orderedBalun) -> std::vector<std::string>
{
    std::vector<std::string> lines;
    if (chain.empty()) return lines;
    const auto balun = model::balunIndex(chain);
    const auto legacy = !orderedBalun && legacyBalun(chain);
    if (balun && legacy) lines.push_back(balunText(chain.match[*balun]));
    if (chain.line) {
        const auto& line = *chain.line;
        lines.push_back(feedLineText(line));
        if (line.type == model::CustomLineType) {
            std::vector points{line.loss};
            if (line.secondLoss) points.push_back(*line.secondLoss);
            lines.push_back(lossText(points));
        }
    }
    if (chain.source) lines.push_back(sourceText(*chain.source));
    for (std::size_t index = 0; index < chain.match.size(); ++index) {
        const auto& element = chain.match[index];
        // Only the balun that counts is written.
        if (element.kind == model::MatchKind::Balun && (legacy || index != *balun)) continue;
        lines.push_back(matchText(element));
    }
    return lines;
}

namespace {

// What to do at one line of the source: replace or remove it, and the lines to insert after
// it (line 0: before the first).
struct LineEdit {
    std::optional<std::string> replacement;
    bool remove{};
    std::vector<std::string> after;
};

// The edits that turn the read lines into the chain's lines with as few changes as it can,
// whatever order the lines were written in. Each feed item (balun, line, loss, source) counts
// once, as its last line says: a new value replaces that line, an item gone removes all its
// lines, and earlier lines it overrides stay as written. Matching parts are in order: the
// longest run of them that already say the same stays, and between two kept ones each new part
// replaces the next old one; an old part left over is removed. A line with nothing to replace
// goes after the line written before it, a part ahead of all kept parts just before the first.
auto alignedEdits(std::span<const FeedChainLine> old, std::span<const std::string> lines)
    -> std::map<std::size_t, LineEdit>
{
    constexpr auto none = std::numeric_limits<std::size_t>::max();
    // The old line each new one takes the place of, and the old lines kept as they are.
    std::vector<std::size_t> source(lines.size(), none);
    std::vector<bool> kept(old.size());
    std::vector<std::size_t> oldParts;
    std::vector<std::size_t> newParts;
    for (std::size_t row = 0; row < old.size(); ++row) {
        if (lineItem(old[row].canonical) == "match" && !old[row].ignored) oldParts.push_back(row);
    }
    for (std::size_t column = 0; column < lines.size(); ++column) {
        const auto item = lineItem(lines[column]);
        if (item == "match") {
            newParts.push_back(column);
            continue;
        }
        for (std::size_t row = 0; row < old.size(); ++row) {
            if (lineItem(old[row].canonical) != item) continue;
            kept[row] = true;
            source[column] = row;
        }
    }
    // An ignored line no new line takes over stays as it is.
    for (std::size_t row = 0; row < old.size(); ++row) {
        if (old[row].ignored && std::find(source.begin(), source.end(), row) == source.end())
            kept[row] = true;
    }

    // The matching parts: longest common run, from the end.
    const auto rows = oldParts.size();
    const auto columns = newParts.size();
    const auto same = [&](std::size_t row, std::size_t column) {
        return old[oldParts[row]].canonical == lines[newParts[column]];
    };
    std::vector<std::vector<std::size_t>> common(rows + 1, std::vector<std::size_t>(columns + 1));
    for (auto row = rows; row-- > 0;) {
        for (auto column = columns; column-- > 0;) {
            common[row][column] = same(row, column) ? common[row + 1][column + 1] + 1
                                                    : std::max(common[row + 1][column], common[row][column + 1]);
        }
    }
    std::vector<std::pair<std::size_t, std::size_t>> runs;
    for (std::size_t row = 0, column = 0; row < rows && column < columns;) {
        if (same(row, column)) runs.emplace_back(row++, column++);
        else if (common[row + 1][column] >= common[row][column + 1]) ++row;
        else ++column;
    }
    runs.emplace_back(rows, columns);
    std::size_t row = 0;
    std::size_t column = 0;
    for (const auto& [runRow, runColumn] : runs) {
        // Between two kept parts, the new ones replace the old ones in order.
        for (; column < runColumn && row < runRow; ++column, ++row)
            source[newParts[column]] = oldParts[row];
        column = runColumn;
        row = runRow;
        if (runRow < rows) source[newParts[runColumn]] = oldParts[runRow];
        ++row;
        ++column;
    }

    std::map<std::size_t, LineEdit> edits;
    for (std::size_t index = 0; index < lines.size(); ++index) {
        if (source[index] == none) continue;
        kept[source[index]] = true;
        if (old[source[index]].canonical != lines[index])
            edits[old[source[index]].lineNumber].replacement = lines[index];
    }
    for (std::size_t index = 0; index < old.size(); ++index) {
        if (!kept[index]) edits[old[index].lineNumber].remove = true;
    }
    // New lines with nothing to replace, after the line written before them. A part ahead of
    // every part written goes just before the first of those, keeping the parts in order.
    const auto firstPart = std::find_if(newParts.begin(), newParts.end(),
        [&](std::size_t column) { return source[column] != none; });
    auto anchor = old.front().lineNumber - 1;
    for (std::size_t index = 0; index < lines.size(); ++index) {
        if (source[index] != none) {
            anchor = old[source[index]].lineNumber;
            continue;
        }
        const auto ahead = firstPart != newParts.end() && index < *firstPart
            && lineItem(lines[index]) == "match";
        edits[ahead ? old[source[*firstPart]].lineNumber - 1 : anchor].after.push_back(lines[index]);
    }
    return edits;
}

}

namespace {

// A balun line, in either spelling, by its canonical text.
auto isBalunLine(std::string_view canonical) -> bool
{
    const auto words = tokens(canonical);
    return (words.size() > 3 && words[2] == "feed" && words[3] == "balun")
        || (words.size() > 4 && words[2] == "match" && words[4] == "balun");
}

// The same balun, or none in either.
auto sameBalun(const std::optional<model::FeedChain>& first,
    const std::optional<model::FeedChain>& second) -> bool
{
    const auto* a = first ? model::findBalun(*first) : nullptr;
    const auto* b = second ? model::findBalun(*second) : nullptr;
    return a == nullptr || b == nullptr ? a == b : *a == *b;
}

auto writeChain(std::string_view source, const std::optional<model::FeedChain>& chain)
    -> std::string;

}

auto withFeedChain(std::string_view source, const std::optional<model::FeedChain>& chain)
    -> std::string
{
    auto result = writeChain(source, chain);
    // Balun lines another one overrides are kept as written while they stay overridden. Should
    // one of them count once written (the balun removed, or written above it), every balun
    // line but the one that counts goes, and the chain is written again.
    if (sameBalun(readFeedChain(NecParser{}.parse(result)).chain, chain)) return result;
    const auto read = readFeedChain(NecParser{}.parse(source));
    std::vector<std::size_t> balunLines;
    for (const auto& line : read.readLines) {
        if (isBalunLine(line.canonical)) balunLines.push_back(line.lineNumber);
    }
    if (balunLines.size() < 2) return result;
    std::string stripped(source);
    // From the bottom up, all but the last, which is the one that counts.
    for (auto line = balunLines.rbegin() + 1; line != balunLines.rend(); ++line)
        stripped = removeSourceLine(stripped, *line).value_or(stripped);
    return writeChain(stripped, chain);
}

namespace {

auto writeChain(std::string_view source, const std::optional<model::FeedChain>& chain)
    -> std::string
{
    const auto document = NecParser{}.parse(source);
    const auto read = readFeedChain(document);
    // A balun written as a match line stays one while it can.
    const auto lines = chain ? feedChainLines(*chain, read.orderedBalun) : std::vector<std::string>{};
    // A deck with CR LF line endings gets them on the lines written too; the source helpers
    // split at LF, so the CR belongs to each line's text.
    const auto ending = source.find("\r\n") != std::string_view::npos ? "\r" : "";
    std::string result(source);

    if (!read.readLines.empty()) {
        // From the bottom up, so each edit leaves the line numbers above it as they were.
        const auto edits = alignedEdits(read.readLines, lines);
        for (auto edit = edits.rbegin(); edit != edits.rend(); ++edit) {
            const auto& [lineNumber, change] = *edit;
            for (std::size_t index = 0; index < change.after.size(); ++index)
                result = insertSourceLine(result, lineNumber + index, change.after[index] + ending)
                             .value_or(result);
            if (lineNumber == 0) continue;
            if (change.remove) result = removeSourceLine(result, lineNumber).value_or(result);
            else if (change.replacement)
                result = replaceSourceLine(result, lineNumber, *change.replacement + ending)
                             .value_or(result);
        }
        // A CE now first in the deck, right where the lines began, ended a block of only them.
        if (lines.empty() && read.readLines.front().lineNumber == 1) {
            const auto after = NecParser{}.parse(result);
            const auto cards = after.cards();
            if (!cards.empty() && cards.front().mnemonic == "CE" && cards.front().fields.empty())
                result = removeSourceLine(result, 1).value_or(result);
        }
        return result;
    }
    if (lines.empty()) return result;

    // Nothing readable to change: the new lines go where the first unreadable one is, else at
    // the end of the opening block.
    std::optional<std::size_t> insertAt;
    auto needsEnd = false;
    if (!read.lineNumbers.empty()) {
        insertAt = read.lineNumbers.front() - 1;
    } else {
        // The opening block: comments and blank lines up to its CE, or up to the first card.
        std::optional<std::size_t> lastComment;
        for (const auto& card : document.cards()) {
            if (card.kind == NecCardKind::Blank) continue;
            if (card.mnemonic == "CE") {
                insertAt = card.lineNumber - 1;
                break;
            }
            if (card.mnemonic != "CM") break;
            lastComment = card.lineNumber;
        }
        if (!insertAt) {
            insertAt = lastComment.value_or(0);
            needsEnd = !lastComment;
        }
    }
    auto index = *insertAt;
    auto inserted = lines;
    if (needsEnd) inserted.emplace_back("CE");
    for (const auto& line : inserted)
        result = insertSourceLine(result, index++, line + ending).value_or(result);
    return result;
}

}

auto feedChainHash(const std::vector<std::string>& lines) -> std::string
{
    std::uint64_t hash = 14695981039346656037ULL;
    const auto add = [&hash](unsigned char byte) {
        hash ^= byte;
        hash *= 1099511628211ULL;
    };
    for (const auto& line : lines) {
        for (const auto character : line) add(static_cast<unsigned char>(character));
        add('\n');
    }
    static constexpr char digits[] = "0123456789abcdef";
    std::string text(16, '0');
    for (auto index = 15; index >= 0; --index) {
        text[static_cast<std::size_t>(index)] = digits[hash & 0xF];
        hash >>= 4;
    }
    return text;
}

auto feedChainFingerprint(const std::optional<model::FeedChain>& chain) -> FeedChainFingerprint
{
    FeedChainFingerprint result;
    if (chain && !chain->empty()) {
        // The parts listed in electrical order, without ids, so list order and ids never count.
        auto canonical = *chain;
        canonical.match.clear();
        for (const auto index : model::electricalOrder(*chain)) {
            auto part = chain->match[index];
            part.id = 0;
            canonical.match.push_back(std::move(part));
        }
        result.lines = feedChainLines(canonical, true);
    }
    result.hash = feedChainHash(result.lines);
    return result;
}

}
