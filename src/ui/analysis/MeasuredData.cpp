#include "ui/analysis/MeasuredData.h"

#include "ui/DisplayFormat.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QObject>
#include <QSettings>
#include <QVariantMap>

#include <cmath>

namespace necwb::ui {
namespace {

const auto MeasuredFilesKey = QStringLiteral("results/measuredFiles");
// The models whose measured file was measured at the radio.
const auto MeasuredAtRadioKey = QStringLiteral("results/measuredAtRadio");
// The feed system recorded with each model's measured file: {file, hash, lines}.
const auto MeasuredFeedSystemKey = QStringLiteral("results/measuredFeedSystem");

void setInMap(const QString& key, const QString& modelPath, const QVariant& value)
{
    QSettings settings;
    auto map = settings.value(key).toMap();
    if (value.isValid()) map.insert(modelPath, value);
    else if (map.remove(modelPath) == 0) return;
    if (map.isEmpty()) settings.remove(key);
    else settings.setValue(key, map);
}
// A one-port sweep is a few thousand lines at most; anything this big is not one.
constexpr qint64 MaximumFileBytes = 16 * 1024 * 1024;

}

auto MeasuredData::load(const QString& path, QString& error) -> Pointer
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        error = file.errorString();
        return nullptr;
    }
    if (file.size() > MaximumFileBytes) {
        error = QObject::tr("The file is too large for a one-port Touchstone file.");
        return nullptr;
    }
    const auto parse = analysis::parseTouchstoneS1p(file.readAll().toStdString());
    if (!parse.file) {
        error = QString::fromStdString(parse.error);
        return nullptr;
    }
    auto data = std::make_shared<MeasuredData>();
    data->path = path;
    data->name = QFileInfo(path).fileName();
    data->referenceImpedanceOhms = parse.file->referenceImpedanceOhms;
    data->frequencyUnit = QString::fromStdString(parse.file->frequencyUnit);
    data->format = QString::fromStdString(parse.file->format);
    data->points = analysis::measuredImpedances(*parse.file, &data->droppedCount,
        &data->droppedFrequenciesMHz);
    if (data->points.empty()) {
        error = QObject::tr("No point in the file has a finite impedance.");
        return nullptr;
    }
    return data;
}

auto measuredShownAs(const MeasuredState& measured, const analysis::FeedPlanes& planes)
    -> MeasuredShownAs
{
    MeasuredShownAs result;
    if (!measured.data || !planes.hasChain()) return result;
    result.moved = planes.measuredAt != planes.shown;
    result.estimate = planes.measuredAt == analysis::ReferencePlane::Radio
        && planes.shown == analysis::ReferencePlane::Feedpoint;
    result.feedChanged = result.estimate
        && nec::feedChainFingerprint(planes.chain).hash != measured.feedAtLoad.hash;
    return result;
}

auto measuredEstimateText() -> QString
{
    return QObject::tr("estimate: backed out through the current feed system");
}

auto measuredFeedChangedText() -> QString
{
    return QObject::tr("feed system changed since this file was loaded: the estimate includes "
                       "parts that weren't there");
}

auto measuredFeedChangedToolTip() -> QString
{
    return QObject::tr("The file was measured at the radio, through the feed system as it was "
                       "then. Workbench backs it out through the feed system as it is now, which "
                       "has changed. Compare at Show at: Radio, where the file is exactly as "
                       "measured.");
}

auto formatFrequencyDelta(double deltaMHz) -> QString
{
    const auto sign = deltaMHz < 0.0 ? QStringLiteral("−") : QStringLiteral("+");
    // In whole hertz first, so 0.000999999… MHz (14.0 − 13.999) reads 1 kHz, not 1000 Hz.
    const auto hertz = std::round(std::abs(deltaMHz) * 1.0e6);
    if (hertz >= 1.0e6) return sign + QObject::tr("%1 MHz").arg(QString::number(hertz / 1.0e6, 'f', 3));
    if (hertz >= 1.0e3) return sign + QObject::tr("%1 kHz").arg(QString::number(hertz / 1.0e3, 'g', 4));
    return sign + QObject::tr("%1 Hz").arg(QString::number(hertz, 'f', 0));
}

auto measuredInfoLines(const MeasuredState& measured, const analysis::FeedPlanes& planes)
    -> QStringList
{
    QStringList lines;
    const auto& data = measured.data;
    if (!data) return {QObject::tr("No measured file is loaded.")};
    const QFileInfo info(data->path);
    lines.push_back(QObject::tr("File: %1").arg(data->name));
    lines.push_back(QObject::tr("Folder: %1").arg(QDir::toNativeSeparators(info.absolutePath())));
    lines.push_back(QObject::tr("Frequencies: %1 – %2 MHz")
        .arg(formatDecimal(data->points.front().frequencyMHz),
            formatDecimal(data->points.back().frequencyMHz)));
    lines.push_back(data->droppedCount > 0
            ? QObject::tr("Samples: %1, %2 dropped (no finite impedance; the traces break there)")
                .arg(data->points.size() + static_cast<std::size_t>(data->droppedCount))
                .arg(data->droppedCount)
            : QObject::tr("Samples: %1, none dropped").arg(data->points.size()));
    lines.push_back(QObject::tr("Format: Touchstone 1 one-port (S11), %1, %2 · file Z0 %3")
        .arg(data->frequencyUnit, data->format,
            formatReferenceImpedance(data->referenceImpedanceOhms)));
    const auto atRadio = planes.measuredAt == analysis::ReferencePlane::Radio;
    lines.push_back(atRadio ? QObject::tr("Measured at: the radio (through the feed line)")
                            : QObject::tr("Measured at: the antenna (feedpoint)"));
    const auto shownAs = measuredShownAs(measured, planes);
    QString shown;
    if (!planes.hasChain()) {
        shown = QObject::tr("as measured (no feed system)");
    } else if (!shownAs.moved) {
        shown = atRadio ? QObject::tr("as measured, at the radio")
                        : QObject::tr("as measured, at the antenna");
    } else if (shownAs.estimate) {
        shown = QObject::tr("moved to the antenna: %1").arg(measuredEstimateText());
    } else {
        shown = QObject::tr("moved forward through the feed system to the radio");
    }
    if (!measured.shown) shown += QObject::tr(" (hidden)");
    lines.push_back(QObject::tr("Shown: %1").arg(shown));
    if (shownAs.feedChanged) lines.push_back(measuredFeedChangedText());
    return lines;
}

auto measuredTraceColor() -> QColor
{
    return {200, 30, 140};
}

namespace measuredFiles {

auto remembered(const QString& modelPath) -> QString
{
    if (modelPath.isEmpty()) return {};
    return QSettings{}.value(MeasuredFilesKey).toMap().value(modelPath).toString();
}

void remember(const QString& modelPath, const QString& filePath)
{
    if (modelPath.isEmpty()) return;
    setInMap(MeasuredFilesKey, modelPath, filePath);
}

void forget(const QString& modelPath)
{
    if (modelPath.isEmpty()) return;
    setInMap(MeasuredFilesKey, modelPath, {});
    setInMap(MeasuredAtRadioKey, modelPath, {});
    setInMap(MeasuredFeedSystemKey, modelPath, {});
}

auto feedSystem(const QString& modelPath, const QString& filePath)
    -> std::optional<nec::FeedChainFingerprint>
{
    if (modelPath.isEmpty()) return std::nullopt;
    const auto record = QSettings{}.value(MeasuredFeedSystemKey).toMap().value(modelPath).toMap();
    if (record.isEmpty() || record.value(QStringLiteral("file")).toString() != filePath)
        return std::nullopt;
    nec::FeedChainFingerprint fingerprint;
    fingerprint.hash = record.value(QStringLiteral("hash")).toString().toStdString();
    for (const auto& line : record.value(QStringLiteral("lines")).toStringList())
        fingerprint.lines.push_back(line.toStdString());
    if (fingerprint.hash.empty()) return std::nullopt;
    return fingerprint;
}

void rememberFeedSystem(const QString& modelPath, const QString& filePath,
    const nec::FeedChainFingerprint& fingerprint)
{
    if (modelPath.isEmpty()) return;
    QStringList lines;
    for (const auto& line : fingerprint.lines) lines.push_back(QString::fromStdString(line));
    setInMap(MeasuredFeedSystemKey, modelPath, QVariantMap{
        {QStringLiteral("file"), filePath},
        {QStringLiteral("hash"), QString::fromStdString(fingerprint.hash)},
        {QStringLiteral("lines"), lines},
    });
}

auto measuredAtRadio(const QString& modelPath) -> bool
{
    return !modelPath.isEmpty()
        && QSettings{}.value(MeasuredAtRadioKey).toMap().value(modelPath).toBool();
}

void rememberMeasuredAtRadio(const QString& modelPath, bool atRadio)
{
    if (modelPath.isEmpty()) return;
    setInMap(MeasuredAtRadioKey, modelPath, atRadio ? QVariant(true) : QVariant{});
}

}

}
