#include "analysis/Touchstone.h"

#include "analysis/SmithChart.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <charconv>
#include <cmath>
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

auto toReflection(Format format, double first, double second) -> std::complex<double>
{
    if (format == Format::RealImaginary) return {first, second};
    const auto magnitude = format == Format::DecibelAngle ? std::pow(10.0, first / 20.0) : first;
    return std::polar(magnitude, second * std::numbers::pi / 180.0);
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
        const auto end = text.find('\n');
        auto line = text.substr(0, end);
        text = end == std::string_view::npos ? std::string_view{} : text.substr(end + 1);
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
                if (option == "hz") megahertzPerUnit = 1.0e-6;
                else if (option == "khz") megahertzPerUnit = 1.0e-3;
                else if (option == "mhz") megahertzPerUnit = 1.0;
                else if (option == "ghz") megahertzPerUnit = 1.0e3;
                else if (option == "ma") format = Format::MagnitudeAngle;
                else if (option == "db") format = Format::DecibelAngle;
                else if (option == "ri") format = Format::RealImaginary;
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
        const auto frequency = values[0] * megahertzPerUnit;
        if (frequency < 0.0) return refuse(lineNumber, "the frequency is negative");
        if (!file.points.empty() && frequency <= file.points.back().frequencyMHz)
            return refuse(lineNumber, "frequencies must increase from line to line");
        file.points.push_back({frequency, toReflection(format, values[1], values[2])});
    }
    if (file.points.empty()) return {std::nullopt, "The file has no data points."};
    return {std::move(file), {}};
}

auto measuredImpedances(const TouchstoneFile& file) -> std::vector<MeasuredImpedance>
{
    std::vector<MeasuredImpedance> result;
    for (const auto& point : file.points) {
        if (const auto impedance = impedanceFromReflection(point.reflection,
                file.referenceImpedanceOhms))
            result.push_back({point.frequencyMHz, *impedance});
    }
    return result;
}

}
