#include "analysis/Touchstone.h"

#include "analysis/SmithChart.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <charconv>
#include <cmath>
#include <iterator>
#include <limits>
#include <numbers>

namespace necwb::analysis {
namespace {

enum class Format { MagnitudeAngle, DecibelAngle, RealImaginary };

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

auto number(std::string_view token) -> std::optional<double>
{
    if (token.starts_with('+')) token.remove_prefix(1);
    auto value = 0.0;
    const auto [end, error] = std::from_chars(token.data(), token.data() + token.size(), value);
    if (error != std::errc{} || end != token.data() + token.size() || !std::isfinite(value))
        return std::nullopt;
    return value;
}

auto refuse(std::size_t line, const std::string& message) -> TouchstoneParse
{
    return {std::nullopt, "Line " + std::to_string(line) + ": " + message};
}

auto finite(std::complex<double> value) -> bool
{
    return std::isfinite(value.real()) && std::isfinite(value.imag());
}

// The next line and the rest of the text; a line ends at LF, CR LF or a lone CR, as the
// format allows all three.
auto nextLine(std::string_view& text) -> std::string_view
{
    const auto end = text.find_first_of("\r\n");
    const auto line = text.substr(0, end);
    if (end == std::string_view::npos) {
        text = {};
    } else {
        const auto skip = text[end] == '\r' && end + 1 < text.size() && text[end + 1] == '\n'
            ? 2 : 1;
        text.remove_prefix(end + skip);
    }
    return line;
}

}

auto parseTouchstoneS1p(std::string_view text) -> TouchstoneParse
{
    TouchstoneFile file;
    auto megahertzPerUnit = 1000.0;
    auto format = Format::MagnitudeAngle;
    auto optionsRead = false;
    std::size_t lineNumber = 0;
    while (!text.empty()) {
        auto line = nextLine(text);
        ++lineNumber;
        if (const auto comment = line.find('!'); comment != std::string_view::npos)
            line = line.substr(0, comment);
        const auto parts = tokens(line);
        if (parts.empty()) continue;
        if (parts.front().starts_with('[')) {
            return refuse(lineNumber, "this is a Touchstone 2 file (" + std::string(parts.front())
                + "); save it from the analyzer as Touchstone 1 (.s1p)");
        }
        if (parts.front().starts_with('#')) {
            // Only the first option line counts, as the format says.
            if (optionsRead) continue;
            if (!file.points.empty())
                return refuse(lineNumber, "the option line (#) must come before the data");
            optionsRead = true;
            std::vector<std::string_view> options(parts.begin(), parts.end());
            if (options.front().size() > 1) options.front().remove_prefix(1);
            else options.erase(options.begin());
            for (std::size_t index = 0; index < options.size(); ++index) {
                const auto option = lower(options[index]);
                if (option == "hz") { megahertzPerUnit = 1.0e-6; file.frequencyUnit = "Hz"; }
                else if (option == "khz") { megahertzPerUnit = 1.0e-3; file.frequencyUnit = "kHz"; }
                else if (option == "mhz") { megahertzPerUnit = 1.0; file.frequencyUnit = "MHz"; }
                else if (option == "ghz") { megahertzPerUnit = 1.0e3; file.frequencyUnit = "GHz"; }
                else if (option == "ma") { format = Format::MagnitudeAngle; file.format = "MA"; }
                else if (option == "db") { format = Format::DecibelAngle; file.format = "DB"; }
                else if (option == "ri") { format = Format::RealImaginary; file.format = "RI"; }
                else if (option == "s") continue;
                else if (option == "y" || option == "z" || option == "h" || option == "g") {
                    return refuse(lineNumber, "this file holds " + std::string(1,
                        static_cast<char>(std::toupper(static_cast<unsigned char>(option[0]))))
                        + "-parameters; only S-parameter (S11) files can be shown");
                } else if (option == "r") {
                    const auto ohms = index + 1 < options.size() ? number(options[index + 1])
                                                                 : std::nullopt;
                    if (!ohms || *ohms <= 0.0)
                        return refuse(lineNumber, "R needs a positive reference impedance");
                    file.referenceImpedanceOhms = *ohms;
                    ++index;
                } else {
                    return refuse(lineNumber, "unknown option \"" + std::string(options[index])
                        + "\"");
                }
            }
            continue;
        }
        if (parts.size() != 3) {
            return refuse(lineNumber, "expected a frequency and two values, found "
                + std::to_string(parts.size()) + " (a .s1p file has one port)");
        }
        std::array<double, 3> values{};
        for (std::size_t index = 0; index < parts.size(); ++index) {
            const auto value = number(parts[index]);
            if (!value)
                return refuse(lineNumber, "\"" + std::string(parts[index]) + "\" is not a number");
            values[index] = *value;
        }
        // Each value is finite as read, but a unit or dB conversion can still overflow.
        const auto frequency = values[0] * megahertzPerUnit;
        if (!std::isfinite(frequency)) return refuse(lineNumber, "the frequency is out of range");
        if (frequency < 0.0) return refuse(lineNumber, "the frequency is negative");
        if (!file.points.empty() && frequency <= file.points.back().frequencyMHz)
            return refuse(lineNumber, "frequencies must increase from line to line");
        auto reflection = std::complex<double>{values[1], values[2]};
        if (format != Format::RealImaginary) {
            const auto magnitude = format == Format::DecibelAngle
                ? std::pow(10.0, values[1] / 20.0) : values[1];
            if (magnitude < 0.0) return refuse(lineNumber, "the magnitude is negative");
            if (!std::isfinite(magnitude))
                return refuse(lineNumber, "the magnitude is out of range");
            const auto radians = values[2] * std::numbers::pi / 180.0;
            if (!std::isfinite(radians)) return refuse(lineNumber, "the angle is out of range");
            reflection = std::polar(magnitude, radians);
        }
        if (!finite(reflection)) return refuse(lineNumber, "the reflection is out of range");
        file.points.push_back({frequency, reflection});
    }
    if (file.points.empty()) return {std::nullopt, "The file has no data points."};
    return {std::move(file), {}};
}

auto measuredImpedances(const TouchstoneFile& file, int* dropped, std::vector<double>* droppedMHz)
    -> std::vector<MeasuredImpedance>
{
    if (droppedMHz) droppedMHz->clear();
    std::vector<MeasuredImpedance> result;
    auto skipped = 0;
    auto gap = false;
    for (const auto& point : file.points) {
        const auto impedance = impedanceFromReflection(point.reflection,
            file.referenceImpedanceOhms);
        if (!impedance || !finite(*impedance)) {
            ++skipped;
            if (droppedMHz) droppedMHz->push_back(point.frequencyMHz);
            gap = true;
            continue;
        }
        // A gap before the first kept sample is no break: there is nothing to join it to.
        result.push_back({point.frequencyMHz, *impedance, gap && !result.empty()});
        gap = false;
    }
    if (dropped) *dropped = skipped;
    return result;
}

auto measuredSampleNear(std::size_t count, const std::function<double(std::size_t)>& frequencyMHz,
    double atMHz, const std::vector<double>& holesMHz) -> MeasuredSampleNear
{
    MeasuredSampleNear result;
    if (count == 0 || !std::isfinite(atMHz)) return result;
    // The first sample at or above the frequency, by bisection: the samples ascend.
    std::size_t low = 0;
    std::size_t high = count;
    while (low < high) {
        const auto middle = low + (high - low) / 2;
        if (frequencyMHz(middle) < atMHz) low = middle + 1;
        else high = middle;
    }
    auto nearest = low;
    if (low == count
        || (low > 0 && atMHz - frequencyMHz(low - 1) <= frequencyMHz(low) - atMHz))
        nearest = low - 1;
    const auto sample = frequencyMHz(nearest);
    result.index = nearest;
    result.deltaMHz = atMHz - sample;
    // A tolerance for At: and a sample that are the same frequency written two ways.
    const auto tolerance = 1.0e-9 * std::max(1.0, std::abs(atMHz));
    const auto distance = std::abs(result.deltaMHz);
    if (distance <= tolerance) {
        result.covered = true;
        return result;
    }
    if (atMHz < frequencyMHz(0) || atMHz > frequencyMHz(count - 1)) return result;
    auto spacing = std::numeric_limits<double>::infinity();
    if (nearest > 0) spacing = std::min(spacing, sample - frequencyMHz(nearest - 1));
    if (nearest + 1 < count) spacing = std::min(spacing, frequencyMHz(nearest + 1) - sample);
    // The holes either side of the sample are its neighbours too: the file's own spacing.
    const auto above = std::ranges::upper_bound(holesMHz, sample);
    if (above != holesMHz.end()) spacing = std::min(spacing, *above - sample);
    const auto below = std::ranges::lower_bound(holesMHz, sample);
    if (below != holesMHz.begin()) spacing = std::min(spacing, sample - *std::prev(below));
    result.covered = std::isfinite(spacing) && distance <= spacing / 2.0 + tolerance;
    return result;
}

}
