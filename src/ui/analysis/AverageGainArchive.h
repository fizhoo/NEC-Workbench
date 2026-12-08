#pragma once

#include "analysis/AverageGainTest.h"

#include <QString>

#include <optional>

namespace necwb::ui {

// A run's agt.json: the test's frequency and environment, written when it starts, and the
// assessment, written when it completes. Run Review shows a stored assessment as it was, so a
// historical run never changes when the classification rules do.
struct AverageGainArchive {
    double frequencyMHz{};
    analysis::AverageGainEnvironment environment{analysis::AverageGainEnvironment::FreeSpace};
    // Missing for a test that did not complete and for archives older than the stored values.
    std::optional<analysis::AverageGainAssessment> assessment;
    std::optional<double> solidAnglePi;
};

[[nodiscard]] auto writeAverageGainArchive(const QString& directory, double frequencyMHz,
    analysis::AverageGainEnvironment environment,
    const std::optional<analysis::AverageGainAssessment>& assessment = std::nullopt,
    const std::optional<double>& solidAnglePi = std::nullopt) -> bool;
// With no agt.json, 0 MHz in free space with no assessment.
[[nodiscard]] auto readAverageGainArchive(const QString& directory) -> AverageGainArchive;

}
