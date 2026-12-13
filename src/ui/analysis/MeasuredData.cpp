#include "ui/analysis/MeasuredData.h"

#include <QFile>
#include <QFileInfo>
#include <QObject>
#include <QSettings>
#include <QVariantMap>

namespace necwb::ui {
namespace {

const auto MeasuredFilesKey = QStringLiteral("results/measuredFiles");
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
    QSettings settings;
    auto files = settings.value(MeasuredFilesKey).toMap();
    files.insert(modelPath, filePath);
    settings.setValue(MeasuredFilesKey, files);
}

void forget(const QString& modelPath)
{
    if (modelPath.isEmpty()) return;
    QSettings settings;
    auto files = settings.value(MeasuredFilesKey).toMap();
    if (files.remove(modelPath) == 0) return;
    if (files.isEmpty()) settings.remove(MeasuredFilesKey);
    else settings.setValue(MeasuredFilesKey, files);
}

}

}
