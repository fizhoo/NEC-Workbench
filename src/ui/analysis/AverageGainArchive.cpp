#include "ui/analysis/AverageGainArchive.h"

#include "ui/FileIo.h"

#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>

namespace necwb::ui {
namespace {

auto archivePath(const QString& directory) -> QString
{
    return QDir(directory).filePath(QStringLiteral("agt.json"));
}

auto expectedGain(analysis::AverageGainEnvironment environment) -> double
{
    return environment == analysis::AverageGainEnvironment::PerfectGround ? 2.0 : 1.0;
}

}

auto writeAverageGainArchive(const QString& directory, double frequencyMHz,
    analysis::AverageGainEnvironment environment,
    const std::optional<analysis::AverageGainAssessment>& assessment,
    const std::optional<double>& solidAnglePi) -> bool
{
    // Version 2 stores the classification as a stable id; version 1 stored its display name.
    QJsonObject metadata{{QStringLiteral("version"), 2},
        {QStringLiteral("frequencyMHz"), frequencyMHz},
        {QStringLiteral("environment"),
            environment == analysis::AverageGainEnvironment::PerfectGround
                ? QStringLiteral("perfect-ground") : QStringLiteral("free-space")},
        {QStringLiteral("expectedGain"), expectedGain(environment)}};
    if (assessment) {
        const auto id = analysis::averageGainClassificationId(assessment->classification);
        metadata.insert(QStringLiteral("averagePowerGain"), assessment->averagePowerGain);
        metadata.insert(QStringLiteral("normalizedGain"), assessment->normalizedGain);
        metadata.insert(QStringLiteral("gainAdjustmentDb"), assessment->gainAdjustmentDb);
        metadata.insert(QStringLiteral("classification"),
            QString::fromLatin1(id.data(), static_cast<qsizetype>(id.size())));
    }
    if (solidAnglePi) metadata.insert(QStringLiteral("solidAnglePi"), *solidAnglePi);
    return writeFile(archivePath(directory), QJsonDocument(metadata).toJson(QJsonDocument::Indented));
}

auto readAverageGainArchive(const QString& directory) -> AverageGainArchive
{
    AverageGainArchive archive;
    QFile file(archivePath(directory));
    if (!file.open(QIODevice::ReadOnly)) return archive;
    const auto metadata = QJsonDocument::fromJson(file.readAll()).object();
    archive.frequencyMHz = metadata.value(QStringLiteral("frequencyMHz")).toDouble();
    if (metadata.value(QStringLiteral("environment")).toString() == QStringLiteral("perfect-ground"))
        archive.environment = analysis::AverageGainEnvironment::PerfectGround;
    const auto number = [&metadata](const char* key) -> std::optional<double> {
        const auto value = metadata.value(QLatin1String(key));
        return value.isDouble() ? std::optional{value.toDouble()} : std::nullopt;
    };
    const auto classification = analysis::averageGainClassificationFromId(
        metadata.value(QStringLiteral("classification")).toString().toStdString());
    const auto averagePowerGain = number("averagePowerGain");
    const auto expected = number("expectedGain");
    const auto normalizedGain = number("normalizedGain");
    const auto gainAdjustmentDb = number("gainAdjustmentDb");
    if (classification && averagePowerGain && expected && normalizedGain && gainAdjustmentDb)
        archive.assessment = analysis::AverageGainAssessment{*averagePowerGain, *expected,
            *normalizedGain, *gainAdjustmentDb, *classification};
    archive.solidAnglePi = number("solidAnglePi");
    return archive;
}

}
