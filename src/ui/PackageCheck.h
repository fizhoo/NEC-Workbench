#pragma once

#include <QTemporaryDir>

class QWidget;

namespace necwb::ui {

// A fresh settings store in a temporary folder for the lifetime of this object, as on a
// first start: the checks never read or write the user's settings.
class ThrowawaySettings {
public:
    ThrowawaySettings();

private:
    QTemporaryDir folder_;
};

// `nec-workbench --package-check`, for CI on the built packages: with throwaway settings and
// no window, finds each bundled engine (nec2c, onec) beside the executable, reads its version
// from its build information and runs a solve; solves a shipped example with nec2c, draws an
// SVG icon through Qt SVG's icon engine, and stops a long solve both with Stop and with a
// timeout. It opens no window but needs the platform plugin. Prints a PASS or FAIL line per
// step and returns 0 only when all pass.
[[nodiscard]] auto runPackageCheck() -> int;

// `nec-workbench --startup-check`, for CI on the built packages: the normal start with
// throwaway settings, which prints a PASS line with the platform plugin and the Qt version in
// use and a line naming the bundled engines, and quits with 0 once the main window is shown
// on screen, or prints FAIL and quits with 1 after 30 s.
// A missing platform plugin stops the start before this, with a non-zero exit.
void watchStartup(QWidget& window);

}
