#include "analysis/NecOutputParser.h"

#include "analysis/FrequencyComparison.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <map>
#include <optional>
#include <sstream>
#include <string>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace necwb::analysis {
namespace {

auto parseFrequency(const std::string& line, double& frequencyMHz) -> bool
{
    const auto marker = line.find("FREQUENCY");
    if (marker == std::string::npos) {
        return false;
    }
    const auto delimiter = line.find_first_of(":=", marker + 9);
    if (delimiter == std::string::npos) {
        return false;
    }
    auto valueText = line.substr(delimiter + 1);
    std::ranges::replace(valueText, 'D', 'E');
    std::ranges::replace(valueText, 'd', 'e');
    std::istringstream values(valueText);
    return static_cast<bool>(values >> frequencyMHz);
}

auto parseLabeledValue(const std::string& line, std::string_view marker, double& value) -> bool
{
    const auto position = line.find(marker);
    if (position == std::string::npos) return false;
    auto valueText = line.substr(position + marker.size());
    std::ranges::replace(valueText, 'D', 'E');
    std::ranges::replace(valueText, 'd', 'e');
    const auto numberStart = valueText.find_first_of("+-.0123456789");
    if (numberStart == std::string::npos) return false;
    std::istringstream values(valueText.substr(numberStart));
    return static_cast<bool>(values >> value);
}

auto parseFeedpoint(const std::string& source, double frequencyMHz, FeedpointResult& result) -> bool
{
    auto line = source;
    std::ranges::replace(line, 'D', 'E');
    std::ranges::replace(line, 'd', 'e');
    double voltageReal{};
    double voltageImaginary{};
    double currentReal{};
    double currentImaginary{};
    double impedanceReal{};
    double impedanceImaginary{};
    double admittanceReal{};
    double admittanceImaginary{};
    std::istringstream values(line);
    if (!(values >> result.wireTag >> result.segment
            >> voltageReal >> voltageImaginary
            >> currentReal >> currentImaginary
            >> impedanceReal >> impedanceImaginary
            >> admittanceReal >> admittanceImaginary
            >> result.inputPowerWatts)) {
        return false;
    }
    result.frequencyMHz = frequencyMHz;
    result.voltage = {voltageReal, voltageImaginary};
    result.current = {currentReal, currentImaginary};
    result.impedance = {impedanceReal, impedanceImaginary};
    return true;
}

auto normalizedNumericLine(const std::string& source) -> std::string
{
    auto line = source;
    std::ranges::replace(line, 'D', 'E');
    std::ranges::replace(line, 'd', 'e');
    return line;
}

auto parseCurrent(const std::string& source, double frequencyMHz,
    SegmentCurrentResult& result) -> bool
{
    double currentReal{};
    double currentImaginary{};
    std::istringstream values(normalizedNumericLine(source));
    if (!(values >> result.segment >> result.wireTag
            >> result.xWavelengths >> result.yWavelengths >> result.zWavelengths
            >> result.lengthWavelengths >> currentReal >> currentImaginary
            >> result.magnitude >> result.phaseDegrees)) {
        return false;
    }
    result.frequencyMHz = frequencyMHz;
    result.current = {currentReal, currentImaginary};
    return true;
}

auto parseRadiation(const std::string& source, double frequencyMHz,
    RadiationSample& result) -> bool
{
    std::istringstream values(normalizedNumericLine(source));
    if (!(values >> result.thetaDegrees >> result.phiDegrees
            >> result.verticalGainDb >> result.horizontalGainDb >> result.totalGainDb)) {
        return false;
    }
    std::string sense;
    if (values >> result.axialRatio >> result.tiltDegrees >> sense) {
        std::ranges::transform(sense, sense.begin(), [](unsigned char character) {
            return static_cast<char>(std::toupper(character));
        });
        if (sense.starts_with("RIGHT")) result.polarizationSense = PolarizationSense::RightHand;
        else if (sense.starts_with("LEFT")) result.polarizationSense = PolarizationSense::LeftHand;
        else if (sense.starts_with("LINEAR")) result.polarizationSense = PolarizationSense::Linear;
    }
    result.frequencyMHz = frequencyMHz;
    return true;
}

// The mnemonic of a card the solver echoes as it reads it: nec2c "DATA CARD No:   4 LD",
// OpenNEC "***** DATA CARD NO.  1   LD".
auto echoedCard(const std::string& line) -> std::optional<std::string>
{
    const auto marker = line.find("DATA CARD N");
    if (marker == std::string::npos) return std::nullopt;
    auto position = line.find_first_of("0123456789", marker);
    if (position == std::string::npos) return std::nullopt;
    position = line.find_first_not_of("0123456789", position);
    position = line.find_first_not_of(" \t", position);
    if (position == std::string::npos || position + 2 > line.size()) return std::nullopt;
    auto mnemonic = line.substr(position, 2);
    std::ranges::transform(mnemonic, mnemonic.begin(), [](unsigned char character) {
        return static_cast<char>(std::toupper(character));
    });
    return mnemonic;
}

// Cards after which a solve gives a new solution: loads, excitation, ground, lines,
// networks, kernel and interaction settings, and a new structure. FR, XQ, RP, PT, PQ, NE
// and NH only ask for (or print) a solution.
auto changesModel(std::string_view mnemonic) -> bool
{
    static constexpr std::array cards{"LD", "EX", "GN", "GD", "TL", "NT", "EK", "KH", "NX"};
    return std::ranges::find(cards, mnemonic) != cards.end();
}

// A SEGMENTATION DATA row: the absolute segment first, the tag last. Only those two are
// read: OpenNEC runs a negative angle into the number before it.
auto parseSegmentationRow(const std::string& source, int& segment, int& tag) -> bool
{
    std::istringstream values(source);
    std::vector<std::string> tokens;
    for (std::string token; values >> token;) tokens.push_back(token);
    constexpr auto fewestFields = 6U;
    if (tokens.size() < fewestFields) return false;
    const auto whole = [](const std::string& text, int& value) {
        if (text.empty() || text.find_first_not_of("0123456789") != std::string::npos)
            return false;
        value = std::stoi(text);
        return true;
    };
    return whole(tokens.front(), segment) && whole(tokens.back(), tag);
}

auto sameSolution(const FeedpointResult& first, const FeedpointResult& second) -> bool
{
    return first.voltage == second.voltage && first.current == second.current
        && first.impedance == second.impedance && first.inputPowerWatts == second.inputPowerWatts;
}

auto sameSolution(const SegmentCurrentResult& first, const SegmentCurrentResult& second) -> bool
{
    return first.current == second.current && first.magnitude == second.magnitude
        && first.phaseDegrees == second.phaseDegrees;
}

// One row's place: a solve, a frequency, and a source (tag, segment) or a current's
// absolute segment (0, segment). Feedpoints and currents keep separate maps, since a source on
// wire tag 0 has the same key as the current at its absolute segment.
using RowKey = std::tuple<int, int, int, int>;

struct RowKeyHash {
    auto operator()(const RowKey& key) const noexcept -> std::size_t
    {
        auto value = std::size_t{};
        const auto mix = [&value](int part) {
            value ^= std::hash<int>{}(part) + 0x9e3779b9U + (value << 6U) + (value >> 2U);
        };
        std::apply([&mix](auto... parts) { (mix(parts), ...); }, key);
        return value;
    }
};

// The input parameters and currents one solve printed at one frequency.
struct SolveBlock {
    int frequencyIndex{-1};
    std::vector<FeedpointResult> feedpoints;
    std::vector<SegmentCurrentResult> currents;
    // Whether its input parameters and currents headings were read, rows or not.
    bool hasFeedpoints{};
    bool hasCurrents{};

    [[nodiscard]] auto empty() const -> bool { return feedpoints.empty() && currents.empty(); }
};

// Sorts solve blocks into solves. A block at a frequency the current solve already has is
// the same solution printed again when every row both printed agrees (a later FR at that
// frequency, or a PT that prints other segments), and a new solve otherwise. A block at a
// new frequency starts a new solve only after a model-changing card.
class SolveGrouping {
public:
    explicit SolveGrouping(AnalysisResult& result) : result_(result) {}

    void noteCard(const std::string& mnemonic)
    {
        if (changesModel(mnemonic) && std::ranges::find(changes_, mnemonic) == changes_.end())
            changes_.push_back(mnemonic);
    }

    // Files the block's rows under their solve and empties it.
    void add(SolveBlock& block)
    {
        if (block.empty()) {
            block = {};
            return;
        }
        const auto frequency = block.frequencyIndex;
        auto solve = static_cast<int>(result_.solveChanges.size()) - 1;
        const auto startsSolve = solve < 0
            || (hasFrequency(solve, frequency) ? !matches(block, solve)
                                              : !changes_.empty() && !frequencies_[solve].empty());
        if (startsSolve) {
            result_.solveChanges.push_back(solve < 0 ? std::vector<std::string>{} : changes_);
            frequencies_.emplace_back();
            ++solve;
        }
        changes_.clear();
        frequencies_[solve].insert(frequency);
        lastSolveAt_[frequency] = solve;
        for (auto& feedpoint : block.feedpoints) {
            feedpoint.solve = solve;
            if (feedpointRows_.emplace(feedpointKey(feedpoint, solve, frequency), result_.feedpoints.size()).second) {
                ++feedpointCount_[{solve, frequency}];
                result_.feedpoints.push_back(feedpoint);
            }
        }
        for (auto& current : block.currents) {
            current.solve = solve;
            if (currentRows_.emplace(currentKey(current, solve, frequency), result_.currents.size()).second)
                result_.currents.push_back(current);
        }
        block = {};
    }

    // The solve a radiation table belongs to: the last one that solved its frequency.
    [[nodiscard]] auto solveAt(int frequencyIndex) const -> int
    {
        if (const auto found = lastSolveAt_.find(frequencyIndex); found != lastSolveAt_.end())
            return found->second;
        return std::max(0, static_cast<int>(result_.solveChanges.size()) - 1);
    }

private:
    static auto feedpointKey(const FeedpointResult& value, int solve, int frequency) -> RowKey
    {
        return {solve, frequency, value.wireTag, value.segment};
    }
    static auto currentKey(const SegmentCurrentResult& value, int solve, int frequency) -> RowKey
    {
        return {solve, frequency, 0, value.necSegment};
    }

    [[nodiscard]] auto hasFrequency(int solve, int frequency) const -> bool
    {
        return frequencies_[solve].contains(frequency);
    }

    [[nodiscard]] auto matches(const SolveBlock& block, int solve) const -> bool
    {
        const auto agrees = [](const auto& rows, const auto& index, const auto& values, auto key) {
            return std::ranges::all_of(values, [&](const auto& value) {
                const auto found = index.find(key(value));
                return found == index.end() || sameSolution(rows[found->second], value);
            });
        };
        const auto frequency = block.frequencyIndex;
        // A PT may print a subset of the currents, but every solve prints all its sources: a
        // different set of sources is a new excitation, as when an EX moves to another segment.
        if (!block.feedpoints.empty()) {
            std::unordered_set<RowKey, RowKeyHash> sources;
            for (const auto& value : block.feedpoints)
                sources.insert(feedpointKey(value, solve, frequency));
            const auto found = feedpointCount_.find({solve, frequency});
            const auto stored = found == feedpointCount_.end() ? std::size_t{} : found->second;
            const auto sameSources = std::ranges::all_of(sources,
                [this](const RowKey& key) { return feedpointRows_.contains(key); });
            if (stored != 0 && (stored != sources.size() || !sameSources)) return false;
        }
        return agrees(result_.feedpoints, feedpointRows_, block.feedpoints, [&](const auto& value) {
            return feedpointKey(value, solve, frequency);
        }) && agrees(result_.currents, currentRows_, block.currents, [&](const auto& value) {
            return currentKey(value, solve, frequency);
        });
    }

    AnalysisResult& result_;
    std::vector<std::string> changes_;
    std::vector<std::unordered_set<int>> frequencies_;
    std::unordered_map<int, int> lastSolveAt_;
    // Each row's index in result_.feedpoints or result_.currents.
    std::unordered_map<RowKey, std::size_t, RowKeyHash> feedpointRows_;
    std::unordered_map<RowKey, std::size_t, RowKeyHash> currentRows_;
    // How many sources each solve printed at each frequency.
    std::map<std::pair<int, int>, std::size_t> feedpointCount_;
};

}

auto NecOutputParser::parse(std::string_view output) const -> AnalysisResult
{
    AnalysisResult result;
    std::istringstream lines{std::string(output)};
    std::string line;
    double frequencyMHz{};
    int frequencyIndex{-1};
    std::vector<double> frequencies;
    SolveGrouping grouping(result);
    SolveBlock block;
    // NEC's tag-relative number of each absolute segment, from the SEGMENTATION DATA table.
    std::unordered_map<int, int> tagSegmentOf;
    std::unordered_map<int, int> segmentsInTableByTag;
    std::unordered_map<int, int> segmentsSeenByTag;
    std::unordered_map<int, int> nextPatternIndexByFrequency;
    int currentPatternIndex{};
    int currentPatternSolve{};
    bool readingSegmentation{};
    bool segmentationGap{};
    bool foundSegmentationRow{};
    bool readingInputParameters{};
    bool foundInputRow{};
    bool readingCurrents{};
    bool foundCurrentRow{};
    bool readingRadiation{};
    bool foundRadiationRow{};
    const auto stopReading = [&] {
        readingSegmentation = false;
        readingInputParameters = false;
        readingCurrents = false;
        readingRadiation = false;
    };
    const auto startBlock = [&] {
        grouping.add(block);
        block.frequencyIndex = frequencyIndex;
    };
    while (std::getline(lines, line)) {
        if (parseFrequency(line, frequencyMHz)) {
            stopReading();
            grouping.add(block);
            const auto existing = std::ranges::find_if(frequencies, [frequencyMHz](double value) {
                return nearlyEqual(value, frequencyMHz);
            });
            if (existing == frequencies.end()) {
                frequencyIndex = static_cast<int>(frequencies.size());
                frequencies.push_back(frequencyMHz);
            } else {
                frequencyIndex = static_cast<int>(std::distance(frequencies.begin(), existing));
            }
        }
        if (const auto card = echoedCard(line)) {
            stopReading();
            grouping.add(block);
            grouping.noteCard(*card);
            continue;
        }
        double averagePowerGain{};
        if (parseLabeledValue(line, "AVERAGE POWER GAIN", averagePowerGain))
            result.averagePowerGain = averagePowerGain;
        double solidAnglePi{};
        if (parseLabeledValue(line, "SOLID ANGLE USED IN AVERAGING", solidAnglePi))
            result.averagingSolidAnglePi = solidAnglePi;
        if (line.find("SEGMENTATION DATA") != std::string::npos) {
            stopReading();
            readingSegmentation = true;
            foundSegmentationRow = false;
            tagSegmentOf.clear();
            segmentsInTableByTag.clear();
            segmentationGap = false;
            continue;
        }
        if (line.find("ANTENNA INPUT PARAMETERS") != std::string::npos) {
            stopReading();
            if (block.hasFeedpoints || block.hasCurrents) startBlock();
            block.frequencyIndex = frequencyIndex;
            block.hasFeedpoints = true;
            readingInputParameters = true;
            foundInputRow = false;
            continue;
        }
        if (line.find("CURRENTS AND LOCATION") != std::string::npos) {
            stopReading();
            if (block.hasCurrents) startBlock();
            block.frequencyIndex = frequencyIndex;
            block.hasCurrents = true;
            readingCurrents = true;
            foundCurrentRow = false;
            segmentsSeenByTag.clear();
            continue;
        }
        if (line.find("RADIATION PATTERNS") != std::string::npos) {
            stopReading();
            grouping.add(block);
            readingRadiation = true;
            foundRadiationRow = false;
            currentPatternIndex = nextPatternIndexByFrequency[frequencyIndex]++;
            currentPatternSolve = grouping.solveAt(frequencyIndex);
            continue;
        }
        if (readingSegmentation) {
            int segment{};
            int tag{};
            if (parseSegmentationRow(line, segment, tag)) {
                // A row out of sequence means one was not read: the counts would be off.
                if (segment == static_cast<int>(tagSegmentOf.size()) + 1 && !segmentationGap)
                    tagSegmentOf[segment] = ++segmentsInTableByTag[tag];
                else segmentationGap = true;
                foundSegmentationRow = true;
                continue;
            }
            if (foundSegmentationRow && line.find_first_not_of(" \t\r") == std::string::npos)
                readingSegmentation = false;
        }
        if (readingCurrents) {
            SegmentCurrentResult current;
            if (parseCurrent(line, frequencyMHz, current)) {
                // NEC lists segments in absolute order; without the segmentation table,
                // counting per tag gives NEC's tag-relative number even when wires with one
                // tag are not adjacent, as long as every segment is printed.
                current.necSegment = current.segment;
                const auto counted = ++segmentsSeenByTag[current.wireTag];
                const auto listed = segmentationGap ? tagSegmentOf.end()
                                                    : tagSegmentOf.find(current.necSegment);
                current.segment = listed != tagSegmentOf.end() ? listed->second : counted;
                block.currents.push_back(current);
                foundCurrentRow = true;
                continue;
            }
            if (foundCurrentRow && line.find_first_not_of(" \t\r") == std::string::npos) {
                readingCurrents = false;
            }
        }
        if (readingRadiation) {
            RadiationSample sample;
            if (parseRadiation(line, frequencyMHz, sample)) {
                sample.patternIndex = currentPatternIndex;
                sample.solve = currentPatternSolve;
                result.radiation.push_back(sample);
                foundRadiationRow = true;
                continue;
            }
            if (foundRadiationRow && line.find_first_not_of(" \t\r") == std::string::npos) {
                readingRadiation = false;
            }
        }
        if (!readingInputParameters) {
            continue;
        }
        FeedpointResult feedpoint;
        if (parseFeedpoint(line, frequencyMHz, feedpoint)) {
            block.feedpoints.push_back(feedpoint);
            foundInputRow = true;
        } else if (foundInputRow && line.find_first_not_of(" \t\r") == std::string::npos) {
            readingInputParameters = false;
        }
    }
    grouping.add(block);
    return result;
}

}
