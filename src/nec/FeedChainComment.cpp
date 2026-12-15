#include "nec/FeedChainComment.h"

#include "nec/NecParser.h"
#include "nec/NecSourceEditor.h"
#include "nec/ParseNumber.h"

#include <algorithm>
#include <cctype>
#include <sstream>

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

class LineReader {
public:
    LineReader(model::FeedChain& chain, bool& hasLoss, std::vector<model::LineLossPoint>& loss)
        : chain_(chain), hasLoss_(hasLoss), loss_(loss)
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
        model::FeedBalun balun;
        const auto value = words.empty() ? std::nullopt : ratio(words[0]);
        if (!value || *value <= 0.0)
            return std::string("Feed balun needs a ratio such as 4:1 (antenna side : radio side)");
        balun.ratio = *value;
        for (const auto word : words.subspan(1)) {
            const auto pair = keyValue(word);
            if (pair && pair->key == "at" && lower(pair->value) == "feedpoint") {
                balun.place = model::BalunPlace::Feedpoint;
            } else if (pair && pair->key == "at" && lower(pair->value) == "radio") {
                balun.place = model::BalunPlace::Radio;
            } else if (pair && pair->key == "loss") {
                const auto loss = number(withoutSuffix(pair->value, "dB"));
                if (!loss || *loss < 0.0) return "Feed balun loss must be 0 dB or more";
                balun.lossDb = *loss;
            } else {
                return "Feed balun: unknown \"" + std::string(word)
                    + "\"; expected at=feedpoint, at=radio or loss=<dB>";
            }
        }
        chain_.balun = balun;
        return std::nullopt;
    }

    auto line(std::span<const std::string_view> words) -> std::optional<std::string>
    {
        if (words.empty()) return std::string("Feed line needs a type: a preset name or custom");
        model::FeedLine line;
        const auto custom = lower(words[0]) == model::CustomLineType;
        if (custom) {
            line.type = model::CustomLineType;
        } else if (const auto* preset = model::findFeedLinePreset(words[0])) {
            line.type = std::string(preset->name);
        } else {
            return "Unknown feed line type \"" + std::string(words[0]) + "\"";
        }
        auto hasLength = false;
        for (const auto word : words.subspan(1)) {
            const auto pair = keyValue(word);
            if (pair && pair->key == "length") {
                const auto feet = lower(pair->value).ends_with("ft");
                const auto meters = !feet && lower(pair->value).ends_with('m');
                const auto value = number(pair->value.substr(0, pair->value.size()
                    - (feet ? 2 : meters ? 1 : 0)));
                if (!value || *value < 0.0 || (!feet && !meters))
                    return std::string("Feed line length must be 0 or more, in ft or m");
                line.lengthInFeet = feet;
                line.lengthMeters = feet ? *value * 0.3048 : *value;
                hasLength = true;
            } else if (custom && pair && pair->key == "z0") {
                const auto value = number(withoutSuffix(pair->value, "ohm"));
                if (!value || *value <= 0.0) return std::string("Feed line z0 must be above 0 Ω");
                line.characteristicImpedanceOhms = *value;
            } else if (custom && pair && pair->key == "vf") {
                const auto value = number(pair->value);
                if (!value || *value <= 0.0 || *value > 1.0)
                    return std::string("Feed line vf must be above 0 and at most 1");
                line.velocityFactor = *value;
            } else {
                return "Feed line: unknown \"" + std::string(word) + "\"; expected length="
                    + (custom ? ", z0= or vf=" : "");
            }
        }
        if (!hasLength) return std::string("Feed line needs length=<ft or m>");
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
};

// The feed words after "NECWB feed", or nothing for another line.
auto feedWords(std::string_view line) -> std::optional<std::vector<std::string_view>>
{
    auto words = commentWords(line);
    if (!words || words->size() < 2 || lower((*words)[0]) != "necwb" || lower((*words)[1]) != "feed")
        return std::nullopt;
    words->erase(words->begin(), words->begin() + 2);
    return words;
}

}

auto isWorkbenchComment(std::string_view line) -> bool
{
    const auto words = commentWords(line);
    return words && !words->empty() && lower(words->front()) == "necwb";
}

auto readFeedChain(const NecDocument& document) -> FeedChainRead
{
    FeedChainRead read;
    model::FeedChain chain;
    auto hasLoss = false;
    std::vector<model::LineLossPoint> loss;
    std::size_t lossLine{};
    LineReader reader(chain, hasLoss, loss);
    for (const auto& card : document.cards()) {
        if (card.mnemonic != "CM") continue;
        const auto words = feedWords(card.sourceText);
        if (!words) continue;
        read.lineNumbers.push_back(card.lineNumber);
        const auto hadLoss = hasLoss;
        if (const auto error = reader.read(*words)) read.issues.push_back({card.lineNumber, *error});
        if (hasLoss && !hadLoss) lossLine = card.lineNumber;
    }
    if (read.lineNumbers.empty()) return read;
    if (hasLoss) {
        if (chain.line && chain.line->type == model::CustomLineType) {
            chain.line->loss = loss[0];
            if (loss.size() > 1) chain.line->secondLoss = loss[1];
        } else {
            read.issues.push_back({lossLine, "Feed loss applies only to a custom line; a preset "
                                             "line uses its datasheet loss"});
        }
    } else if (chain.line && chain.line->type == model::CustomLineType) {
        read.issues.push_back({read.lineNumbers.front(),
            "A custom feed line needs its loss: add CM NECWB feed loss 1.1dB/100ft@10MHz"});
    }
    read.chain = std::move(chain);
    return read;
}

auto feedChainLines(const model::FeedChain& chain) -> std::vector<std::string>
{
    std::vector<std::string> lines;
    if (chain.empty()) return lines;
    if (chain.balun) {
        auto text = "CM NECWB feed balun " + format(chain.balun->ratio) + ":1 at="
            + (chain.balun->place == model::BalunPlace::Radio ? "radio" : "feedpoint");
        if (chain.balun->lossDb > 0.0) text += " loss=" + format(chain.balun->lossDb) + "dB";
        lines.push_back(std::move(text));
    }
    if (chain.line) {
        const auto& line = *chain.line;
        const auto custom = line.type == model::CustomLineType;
        auto text = "CM NECWB feed line " + line.type;
        if (custom) {
            text += " z0=" + format(line.characteristicImpedanceOhms)
                + " vf=" + format(line.velocityFactor);
        }
        text += " length=" + (line.lengthInFeet ? format(line.lengthMeters / 0.3048) + "ft"
                                                : format(line.lengthMeters) + "m");
        lines.push_back(std::move(text));
        if (custom) {
            const auto point = [](const model::LineLossPoint& loss) {
                return format(loss.dbPer100Feet) + "dB/100ft@" + format(loss.frequencyMHz) + "MHz";
            };
            auto lossText = "CM NECWB feed loss " + point(line.loss);
            if (line.secondLoss) lossText += " " + point(*line.secondLoss);
            lines.push_back(std::move(lossText));
        }
    }
    if (chain.source) {
        lines.push_back("CM NECWB feed source " + std::to_string(chain.source->first) + " "
            + std::to_string(chain.source->second));
    }
    return lines;
}

auto withFeedChain(std::string_view source, const std::optional<model::FeedChain>& chain)
    -> std::string
{
    const auto document = NecParser{}.parse(source);
    const auto existing = readFeedChain(document).lineNumbers;
    // Where new lines go, as a 0-based index into the source before any removal.
    std::optional<std::size_t> insertAt;
    auto needsEnd = false;
    if (!existing.empty()) {
        insertAt = existing.front() - 1;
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
    std::string result(source);
    for (auto line = existing.rbegin(); line != existing.rend(); ++line)
        result = removeSourceLine(result, *line).value_or(result);
    // Removing lines before the insertion point moves it up.
    const auto removedBefore = static_cast<std::size_t>(std::ranges::count_if(existing,
        [&insertAt](std::size_t line) { return line - 1 < *insertAt; }));
    auto index = *insertAt - removedBefore;
    auto lines = chain ? feedChainLines(*chain) : std::vector<std::string>{};
    if (lines.empty()) {
        // A CE right where the lines were, now first in the deck, ended a block of only them.
        if (!existing.empty() && index == 0) {
            const auto after = NecParser{}.parse(result);
            const auto cards = after.cards();
            if (!cards.empty() && cards.front().mnemonic == "CE" && cards.front().fields.empty())
                result = removeSourceLine(result, 1).value_or(result);
        }
        return result;
    }
    if (needsEnd) lines.emplace_back("CE");
    for (const auto& line : lines) result = insertSourceLine(result, index++, line).value_or(result);
    return result;
}

}
