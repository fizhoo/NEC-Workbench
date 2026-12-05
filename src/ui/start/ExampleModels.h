#pragma once

#include <QString>

class QWidget;

// The examples shipped with Workbench open as untitled copies: the packaged file may be
// read-only (the AppImage) or in a folder that moves between launches, so it is never written
// and never goes into the recent models. Saving a copy suggests a folder of the user's own.
namespace necwb::ui::exampleModels {

// Inside the shipped examples folder (ExampleLocator.h, exampleFolder).
[[nodiscard]] auto isExample(const QString& path) -> bool;
// Asks for one of the shipped examples, starting in their folder; empty when cancelled.
[[nodiscard]] auto choose(QWidget* parent) -> QString;
// The window's name for a copy of the example at path, such as "dipole (example)".
[[nodiscard]] auto title(const QString& path) -> QString;
// The status bar's description of a copy of the example at path.
[[nodiscard]] auto description(const QString& path) -> QString;
// Why Save refuses to write into the examples folder.
[[nodiscard]] auto readOnlyReason() -> QString;
// Where Save suggests putting a copy: "NEC Workbench" in the documents folder (the given one,
// else the user's), created if needed; the documents folder itself when that fails.
[[nodiscard]] auto saveFolder(const QString& documents = {}) -> QString;
// The suggested path for saving a copy of the example at path: its file name in saveFolder().
[[nodiscard]] auto suggestedSavePath(const QString& path, const QString& documents = {}) -> QString;

// Whether the window closed on an unsaved example copy; the next launch then reopens nothing.
[[nodiscard]] auto closedOnExample() -> bool;
void setClosedOnExample(bool example);

}
