#include "ui/analysis/MeasuredData.h"

#include <QFile>
#include <QFileInfo>
#include <QObject>
#include <QSettings>
#include <QVariantMap>

namespace necwb::ui {
namespace {

const auto MeasuredFilesKey = QStringLiteral("results/measuredFiles");
// The models whose measured file was measured at the radio.
const auto MeasuredAtRadioKey = QStringLiteral("results/measuredAtRadio");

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
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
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
    data->points = analysis::measuredImpedances(*parse.file);
    if (data->points.empty()) {
        error = QObject::tr("No point in the file has a finite impedance.");
        return nullptr;
    }
    return data;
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
