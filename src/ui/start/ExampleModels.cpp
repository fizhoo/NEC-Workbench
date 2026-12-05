#include "ui/start/ExampleModels.h"

#include "ui/ExampleLocator.h"
#include "ui/SolverLocator.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QSettings>
#include <QStandardPaths>

namespace necwb::ui::exampleModels {
namespace {

const auto ClosedOnExampleKey = QStringLiteral("files/closedOnExample");

}

auto isExample(const QString& path) -> bool
{
    const auto folder = exampleFolder();
    return !path.isEmpty() && !folder.isEmpty()
        && !pathInsideFolder(QFileInfo(path).absoluteFilePath(), folder).isEmpty();
}

auto choose(QWidget* parent) -> QString
{
    return QFileDialog::getOpenFileName(parent,
        QCoreApplication::translate("ExampleModels", "Open Example NEC Model"), exampleFolder(),
        QCoreApplication::translate("ExampleModels", "NEC files (*.nec);;All files (*)"));
}

auto title(const QString& path) -> QString
{
    return QCoreApplication::translate("ExampleModels", "%1 (example)")
        .arg(QFileInfo(path).completeBaseName());
}

auto description(const QString& path) -> QString
{
    return QCoreApplication::translate("ExampleModels",
        "A copy of the example %1.\nSave puts it in a folder of your own.")
        .arg(QDir::toNativeSeparators(path));
}

auto readOnlyReason() -> QString
{
    return QCoreApplication::translate("ExampleModels",
        "The examples that come with Workbench are never changed. Save the model in a folder of your own.");
}

auto saveFolder(const QString& documents) -> QString
{
    auto base = documents.isEmpty()
        ? QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation) : documents;
    if (base.isEmpty()) base = QDir::homePath();
    const QDir folder(QDir(base).filePath(QStringLiteral("NEC Workbench")));
    return QDir().mkpath(folder.path()) ? folder.absolutePath() : QDir(base).absolutePath();
}

auto suggestedSavePath(const QString& path, const QString& documents) -> QString
{
    return QDir(saveFolder(documents)).filePath(QFileInfo(path).fileName());
}

auto closedOnExample() -> bool
{
    return QSettings{}.value(ClosedOnExampleKey, false).toBool();
}

void setClosedOnExample(bool example)
{
    QSettings settings;
    if (example) settings.setValue(ClosedOnExampleKey, true);
    else settings.remove(ClosedOnExampleKey);
}

}
