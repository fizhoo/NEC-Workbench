// Plot smoke tests, group startup (necwb_plot_tests --group startup): engine setup and lookup,
// settings migrations, launch and the start panel.
#include "PlotSmokeSupport.h"

namespace {

auto solverBackendSelection(QApplication& /*application*/) -> int
{
    necwb::ui::AnalysisSetupEditor solverSetup;
    const auto solverSetupCompact = hasCompactMargins(solverSetup, 12);
    auto* solverBackend = solverSetup.findChild<QComboBox*>(
        QStringLiteral("analysisBackendControl"));
    auto* solverExecutable = solverSetup.findChild<QLineEdit*>(
        QStringLiteral("analysisExecutableControl"));
    const auto backendChoicesValid = solverBackend != nullptr
        && solverExecutable != nullptr && solverBackend->count() == 3
        && solverBackend->itemData(0).toString() == QStringLiteral("nec2")
        && solverBackend->itemData(1).toString() == QStringLiteral("opennec")
        && solverBackend->itemData(2).toString() == QStringLiteral("nec2dxs");
    const QHash<QString, QString> solverPaths{
        {QStringLiteral("nec2"), QCoreApplication::applicationFilePath()},
        {QStringLiteral("opennec"), QStringLiteral("/tmp/onec")},
        {QStringLiteral("nec2dxs"), QStringLiteral("/tmp/Nec2dXS11k.exe")},
    };
    solverSetup.setSettings(QStringLiteral("nec2"), solverPaths, 120);
    if (solverBackend != nullptr) solverBackend->setCurrentIndex(2);
    const auto backendChangeRestoresExecutable = solverExecutable != nullptr
        && solverExecutable->text() == QStringLiteral("/tmp/Nec2dXS11k.exe");
    if (solverBackend != nullptr) solverBackend->setCurrentIndex(0);
    const auto backendReturnRestoresExecutable = solverExecutable != nullptr
        && solverExecutable->text() == QCoreApplication::applicationFilePath();
    // Switching engines reports no path: only one typed or browsed to is the user's to save.
    QStringList pathsChosen;
    QObject::connect(&solverSetup, &necwb::ui::AnalysisSetupEditor::executablePathChanged,
        [&pathsChosen](const QString& backend, const QString& path) { pathsChosen << backend + QLatin1Char('=') + path; });
    solverSetup.selectBackend(QStringLiteral("opennec"));
    solverSetup.selectBackend(QStringLiteral("nec2"));
    const auto switchingSavesNothing = pathsChosen.isEmpty();
    if (solverExecutable != nullptr) {
        solverExecutable->setText(QStringLiteral("/opt/my/nec2c"));
        emit solverExecutable->editingFinished();
    }
    const auto typedPathChosen = pathsChosen == QStringList{QStringLiteral("nec2=/opt/my/nec2c")};
    if (!backendChoicesValid || !backendChangeRestoresExecutable
        || !backendReturnRestoresExecutable || !switchingSavesNothing || !typedPathChosen)
        return NECWB_SMOKE_FAILURE("solver backend selection");
    const auto passed = solverSetupCompact;
    if (!passed) return NECWB_SMOKE_FAILURE("final integrated smoke state");
    return 0;
}

auto solverLookup(QApplication& application) -> int
{
    // Finding an engine: the path the user chose, even one that has gone; else the copy in
    // solvers/ beside Workbench, or beside it; else the PATH. Only a chosen path outside
    // Workbench's folder is saved, and a bundled build's version comes from its metadata.
    NECWB_SMOKE_STEP();
    {
        using necwb::ui::LocatedSolver;
        QTemporaryDir application, elsewhere;
        const auto makeExecutable = [](const QString& path, const QByteArray& script) {
            QDir().mkpath(QFileInfo(path).path());
            QFile file(path);
            file.open(QIODevice::WriteOnly);
            file.write(script);
            file.close();
            file.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        };
        const auto savedPath = qgetenv("PATH");
        qputenv("PATH", QFile::encodeName(elsewhere.path()));
        const auto app = application.path();
        const auto located = [&app](const QString& chosen) {
            return necwb::ui::locateSolver(QStringLiteral("nec2"), chosen, app);
        };
        const auto nothing = located({}).origin == LocatedSolver::Origin::NotFound;
        makeExecutable(elsewhere.filePath(QStringLiteral("nec2c") + ExecutableSuffix),
            "#!/bin/sh\n[ \"$1\" = -v ] && echo 'nec2c 9.9 (on path)'\n");
        const auto onPath = located({}).origin == LocatedSolver::Origin::Path;
        makeExecutable(app + QStringLiteral("/nec2c") + ExecutableSuffix, "#!/bin/sh\n");
        const auto beside = located({}).origin == LocatedSolver::Origin::Bundled
            && located({}).path == QDir::toNativeSeparators(app + QStringLiteral("/nec2c") + ExecutableSuffix);
        // The build information packaging/engines/build.sh writes beside a bundled build.
        const auto writeBuildInformation = [](const QString& folder, const QByteArray& name,
                                               const QByteArray& version, const QByteArray& commit,
                                               const QByteArray& executable, const QByteArray& release = {}) {
            QFile file(folder + QStringLiteral("/") + QString::fromLatin1(name) + QStringLiteral("-build.txt"));
            file.open(QIODevice::WriteOnly);
            file.write("name=" + name + "\nversion=" + version + (release.isEmpty() ? QByteArray() : "\nrelease=" + release)
                + "\ncommit=" + commit + "\nsha256="
                + QCryptographicHash::hash(executable, QCryptographicHash::Sha256).toHex() + "\n");
        };
        const QByteArray bundledNec2c = "#!/bin/sh\n";
        makeExecutable(app + QStringLiteral("/solvers/nec2c") + ExecutableSuffix, bundledNec2c);
        writeBuildInformation(app + QStringLiteral("/solvers"), "nec2c", "1.3.3",
            "55be1e0e3fe5ee9dad4ce6050711450d19c562fd", bundledNec2c);
        const auto bundled = located({});
        const auto solversFirst = bundled.origin == LocatedSolver::Origin::Bundled
            && bundled.path == QDir::toNativeSeparators(app + QStringLiteral("/solvers/nec2c") + ExecutableSuffix)
            && necwb::ui::solverLabel(QStringLiteral("nec2"), bundled) == QStringLiteral("nec2c 1.3.3 (bundled)")
            && necwb::ui::solverDescription(QStringLiteral("nec2"), bundled)
                .startsWith(QStringLiteral("nec2c 1.3.3 (55be1e0) · bundled · "));
        // Build information describes only the executable beside it, as its own engine: not an
        // onec in the same folder, and not that nec2c asked about as another engine.
        makeExecutable(app + QStringLiteral("/solvers/onec") + ExecutableSuffix, "#!/bin/sh\n");
        auto& sidecarVersions = necwb::ui::SolverVersions::instance();
        const auto appOnec = app + QStringLiteral("/solvers/onec") + ExecutableSuffix;
        const auto sidecarForNec2cOnly = sidecarVersions.version(QStringLiteral("nec2"), bundled.path)
                == QStringLiteral("nec2c 1.3.3 (55be1e0)")
            && sidecarVersions.isBundledBuild(QStringLiteral("nec2"), bundled.path)
            && !sidecarVersions.isBundledBuild(QStringLiteral("opennec"), appOnec)
            && sidecarVersions.version(QStringLiteral("nec2"), appOnec) == QStringLiteral("version unknown")
            && sidecarVersions.version(QStringLiteral("opennec"), bundled.path) == QStringLiteral("version unknown");
        // The bundled onec, by its own build information (a final release, with no release field,
        // like the nec2c above, so its label keeps the version alone), beside the bundled nec2c in a second
        // package; then a different onec put in its place, whose stale build information is not
        // its own; and the user's own build elsewhere (a BLAS build), labelled by its answer to
        // --version, never as bundled. (On Windows the stand-ins are not executables, so they are
        // never started and the user's build is labelled by its name alone.)
        const auto package = elsewhere.filePath(QStringLiteral("package"));
        const QByteArray bundledOnec = "#!/bin/sh\n[ \"$1\" = --version ] && echo 'onec 2.5.0'\n";
        const auto packageOnec = package + QStringLiteral("/solvers/onec") + ExecutableSuffix;
        makeExecutable(packageOnec, bundledOnec);
        writeBuildInformation(package + QStringLiteral("/solvers"), "onec", "2.5.0",
            "9bacb4c536fa3b8a9c07c16b85998d3902d321a9", bundledOnec);
        makeExecutable(package + QStringLiteral("/solvers/nec2c") + ExecutableSuffix, bundledNec2c);
        writeBuildInformation(package + QStringLiteral("/solvers"), "nec2c", "1.3.3",
            "55be1e0e3fe5ee9dad4ce6050711450d19c562fd", bundledNec2c);
        const auto packageEngine = [&package](const QString& backendId, const QString& chosen = {}) {
            return necwb::ui::locateSolver(backendId, chosen, package);
        };
        const auto bundledOnecFound = packageEngine(QStringLiteral("opennec"));
        const auto onecBundled = bundledOnecFound.origin == LocatedSolver::Origin::Bundled
            && sidecarVersions.version(QStringLiteral("opennec"), packageOnec) == QStringLiteral("onec 2.5.0 (9bacb4c)")
            && necwb::ui::solverLabel(QStringLiteral("opennec"), bundledOnecFound)
                == QStringLiteral("OpenNEC 2.5.0 (bundled)")
            && necwb::ui::solverDescription(QStringLiteral("opennec"), bundledOnecFound)
                .startsWith(QStringLiteral("onec 2.5.0 (9bacb4c) · bundled · "))
            && necwb::ui::bundledBuilds(package)
                == QStringList({QStringLiteral("nec2c 1.3.3 (55be1e0)"), QStringLiteral("onec 2.5.0 (9bacb4c)")})
            && necwb::ui::bundledSolverIds() == QStringList({QStringLiteral("nec2"), QStringLiteral("opennec")});
        // A bundled upstream beta keeps its release word, as each beta answers the same version.
        const auto betaPackage = elsewhere.filePath(QStringLiteral("beta-package"));
        const auto betaOnec = betaPackage + QStringLiteral("/solvers/onec") + ExecutableSuffix;
        makeExecutable(betaOnec, bundledOnec);
        writeBuildInformation(betaPackage + QStringLiteral("/solvers"), "onec", "2.5.0",
            "9bacb4c536fa3b8a9c07c16b85998d3902d321a9", bundledOnec, "b4");
        const auto betaFound = necwb::ui::locateSolver(QStringLiteral("opennec"), {}, betaPackage);
        const auto betaReleaseShown = sidecarVersions.version(QStringLiteral("opennec"), betaOnec)
                == QStringLiteral("onec 2.5.0 b4 (9bacb4c)")
            && necwb::ui::solverLabel(QStringLiteral("opennec"), betaFound)
                == QStringLiteral("OpenNEC 2.5.0 b4 (bundled)");
        const auto waitForVersion = [&sidecarVersions](const QString& backendId, const QString& path) {
            QElapsedTimer waited;
            waited.start();
            while (sidecarVersions.version(backendId, path).isEmpty() && waited.elapsed() < 3000) QTest::qWait(20);
        };
        const auto userLabel = ExecutableSuffix.isEmpty() ? QStringLiteral("OpenNEC 2.6.0-blas") : QStringLiteral("OpenNEC");
        const QByteArray userOnec = "#!/bin/sh\n[ \"$1\" = --version ] && echo 'onec 2.6.0-blas'\n";
        makeExecutable(packageOnec, userOnec);
        const auto replaced = packageEngine(QStringLiteral("opennec"));
        waitForVersion(QStringLiteral("opennec"), packageOnec);
        const auto replacedNotBundled = !sidecarVersions.isBundledBuild(QStringLiteral("opennec"), packageOnec)
            && necwb::ui::solverLabel(QStringLiteral("opennec"), replaced) == userLabel
            && necwb::ui::solverDescription(QStringLiteral("opennec"), replaced).contains(QStringLiteral(" · beside Workbench · "))
            && necwb::ui::bundledBuilds(package) == QStringList{QStringLiteral("nec2c 1.3.3 (55be1e0)")};
        const auto blas = elsewhere.filePath(QStringLiteral("blas/onec")) + ExecutableSuffix;
        makeExecutable(blas, userOnec);
        writeBuildInformation(elsewhere.filePath(QStringLiteral("blas")), "onec", "2.5.0",
            "9bacb4c536fa3b8a9c07c16b85998d3902d321a9", bundledOnec, "b4");
        const auto userBuild = packageEngine(QStringLiteral("opennec"), blas);
        waitForVersion(QStringLiteral("opennec"), blas);
        const auto userBuildLabelled = userBuild.origin == LocatedSolver::Origin::Chosen
            && necwb::ui::solverLabel(QStringLiteral("opennec"), userBuild) == userLabel
            && necwb::ui::solverDescription(QStringLiteral("opennec"), userBuild).contains(QStringLiteral(" · chosen · "));
        const auto chosen = located(elsewhere.filePath(QStringLiteral("nec2c") + ExecutableSuffix));
        const auto gone = located(QStringLiteral("/gone/nec2c"));
        const auto chosenFirst = chosen.origin == LocatedSolver::Origin::Chosen && !chosen.missing()
            && necwb::ui::solverLabel(QStringLiteral("nec2"), chosen) == QStringLiteral("NEC-2 / nec2c")
            && gone.origin == LocatedSolver::Origin::Chosen && gone.missing()
            && necwb::ui::solverDescription(QStringLiteral("nec2"), gone).contains(QStringLiteral("no longer exists"))
            && necwb::ui::solverName(QStringLiteral("nec2")) == QStringLiteral("nec2c")
            && necwb::ui::solverName(QStringLiteral("opennec")) == QStringLiteral("OpenNEC");
        // Examples: examples/ beside Workbench, else ../share/nec-workbench/examples.
        const auto bin = app + QStringLiteral("/bin");
        QDir().mkpath(bin);
        QDir().mkpath(app + QStringLiteral("/share/nec-workbench/examples"));
        const auto sharedExamples = necwb::ui::exampleFolder(bin)
            == QDir::cleanPath(app + QStringLiteral("/share/nec-workbench/examples"));
        // A plain prefix install (bin/ and share/) counts as shipped; a folder beside the
        // prefix, and the prefix of an executable not in bin/, do not.
        const auto prefixInstall = necwb::ui::isInsideInstallation(necwb::ui::exampleFolder(bin), bin)
            && !necwb::ui::isInsideApplication(necwb::ui::exampleFolder(bin), bin)
            && !necwb::ui::isInsideInstallation(app + QStringLiteral("-other/examples"), bin)
            && !necwb::ui::isInsideInstallation(app + QStringLiteral("/share/nec-workbench/examples"),
                app + QStringLiteral("/lib"));
        // One containment rule for all three: paths cleaned and made absolute, symlinks resolved
        // when both exist, and case ignored only on Windows. The folder itself is not inside it.
        const auto tree = app + QStringLiteral("/tree");
        QDir().mkpath(tree + QStringLiteral("/app/solvers"));
        makeExecutable(tree + QStringLiteral("/app/solvers/onec"), "#!/bin/sh\n");
        using necwb::ui::pathInsideFolder;
        auto containment = pathInsideFolder(tree + QStringLiteral("/app/solvers/onec"), tree + QStringLiteral("/app"))
                == QStringLiteral("solvers/onec")
            && pathInsideFolder(tree + QStringLiteral("/app/x/../solvers/onec"), tree + QStringLiteral("/app/"))
                == QStringLiteral("solvers/onec")
            && pathInsideFolder(tree + QStringLiteral("/app/../app-other/onec"), tree + QStringLiteral("/app")).isEmpty()
            && pathInsideFolder(tree + QStringLiteral("/app"), tree + QStringLiteral("/app")).isEmpty()
            && pathInsideFolder({}, tree).isEmpty() && pathInsideFolder(tree, {}).isEmpty();
#ifdef Q_OS_WIN
        containment = containment
            && pathInsideFolder(tree + QStringLiteral("/APP/solvers/onec"), tree + QStringLiteral("/app"))
                == QStringLiteral("solvers/onec");
#else
        // A sibling that differs only in case is another folder.
        QDir().mkpath(tree + QStringLiteral("/App/solvers"));
        makeExecutable(tree + QStringLiteral("/App/solvers/onec"), "#!/bin/sh\n");
        containment = containment
            && pathInsideFolder(tree + QStringLiteral("/App/solvers/onec"), tree + QStringLiteral("/app")).isEmpty()
            && pathInsideFolder(tree + QStringLiteral("/App/gone"), tree + QStringLiteral("/app")).isEmpty()
            && !necwb::ui::isInsideApplication(tree + QStringLiteral("/App/solvers/onec"), tree + QStringLiteral("/app"))
            && !necwb::ui::isInsideInstallation(tree + QStringLiteral("/App/solvers/onec"),
                tree + QStringLiteral("/app/bin"));
        // The folder reached through a symlink still holds its files, and a symlink inside the
        // folder that points out of it is not inside.
        QFile::link(tree + QStringLiteral("/app"), tree + QStringLiteral("/link"));
        QFile::link(elsewhere.filePath(QStringLiteral("nec2c")), tree + QStringLiteral("/app/solvers/out"));
        containment = containment
            && pathInsideFolder(tree + QStringLiteral("/app/solvers/onec"), tree + QStringLiteral("/link"))
                == QStringLiteral("solvers/onec")
            && pathInsideFolder(tree + QStringLiteral("/link/solvers/onec"), tree + QStringLiteral("/app"))
                == QStringLiteral("solvers/onec")
            && pathInsideFolder(tree + QStringLiteral("/app/solvers/out"), tree + QStringLiteral("/app")).isEmpty()
            && necwb::ui::isInsideApplication(tree + QStringLiteral("/app/solvers/onec"), tree + QStringLiteral("/link"));
#endif
        // The user guide: ../share/nec-workbench/doc for an install, doc/ beside Workbench first,
        // and this version's online guide when there is none.
        const auto writeGuide = [](const QString& folder) {
            QDir().mkpath(folder);
            QFile guide(folder + QStringLiteral("/user-guide.md"));
            guide.open(QIODevice::WriteOnly);
        };
        writeGuide(app + QStringLiteral("/share/nec-workbench/doc"));
        const auto installedGuide = necwb::ui::documentFolder(bin)
            == QDir::cleanPath(app + QStringLiteral("/share/nec-workbench/doc"));
        writeGuide(bin + QStringLiteral("/doc"));
        const auto userGuide = installedGuide
            && necwb::ui::documentFolder(bin) == QDir::cleanPath(bin + QStringLiteral("/doc"))
            && necwb::ui::shippedDocuments() == QStringList{QStringLiteral("user-guide.md"),
                QStringLiteral("nec-card-support.md"), QStringLiteral("nec-validation-reference.md")}
            && necwb::ui::onlineUserGuide().toString() == QStringLiteral(
                "https://github.com/fizhoo/NEC-Workbench/blob/v" NECWB_DISPLAY_VERSION "/docs/user-guide.md");
        QDir().mkpath(bin + QStringLiteral("/examples"));
        const auto examplesBeside = necwb::ui::exampleFolder(bin) == QDir::cleanPath(bin + QStringLiteral("/examples"));
        // A user's nec2c is asked its version in the background; another program never is.
        // (On Windows the stand-in is not an executable, so it is never started and its version
        // is unknown.)
        auto& versions = necwb::ui::SolverVersions::instance();
        const auto userNec2c = elsewhere.filePath(QStringLiteral("nec2c") + ExecutableSuffix);
        const auto asking = versions.version(QStringLiteral("nec2"), userNec2c).isEmpty();
        QElapsedTimer probing;
        probing.start();
        while (versions.version(QStringLiteral("nec2"), userNec2c).isEmpty() && probing.elapsed() < 3000)
            QTest::qWait(20);
        const auto probed = ExecutableSuffix.isEmpty()
            ? asking && versions.version(QStringLiteral("nec2"), userNec2c) == QStringLiteral("nec2c 9.9 (on path)")
            : versions.version(QStringLiteral("nec2"), userNec2c) == QStringLiteral("version unknown");
        makeExecutable(elsewhere.filePath(QStringLiteral("other") + ExecutableSuffix), "#!/bin/sh\nexit 1\n");
        const auto notAsked = versions.version(QStringLiteral("nec2"),
            elsewhere.filePath(QStringLiteral("other") + ExecutableSuffix))
            == QStringLiteral("version unknown");
        // Saving: the bundled nec2c and onec and paths in a mounted AppImage are refused; the user's
        // own engine inside Workbench's folder is saved relative to it, so it follows the
        // folder when the folder moves.
        QSettings settings;
        const auto savedChoice = settings.value(QStringLiteral("analysis/executables/nec2"));
        const auto savedDxs = settings.value(QStringLiteral("analysis/executables/nec2dxs"));
        const auto refusesBundled = !necwb::ui::solverSettings::choosePath(QStringLiteral("nec2"),
                app + QStringLiteral("/solvers/nec2c") + ExecutableSuffix, app)
            && !necwb::ui::solverSettings::choosePath(QStringLiteral("opennec"), appOnec, app);
        QTemporaryDir mount;
        qputenv("APPDIR", QFile::encodeName(mount.path()));
        const auto refusesAppImage = !necwb::ui::solverSettings::choosePath(QStringLiteral("nec2"),
                mount.path() + QStringLiteral("/usr/bin/nec2c"), app)
            && !necwb::ui::solverSettings::choosePath(QStringLiteral("nec2"),
                QDir::tempPath() + QStringLiteral("/.mount_NEC-Wo1a2b3c/usr/bin/nec2c"), app)
            && !necwb::ui::solverSettings::choosePath(QStringLiteral("opennec"),
                mount.path() + QStringLiteral("/usr/bin/onec"), app)
            && !necwb::ui::solverSettings::choosePath(QStringLiteral("opennec"),
                QDir::tempPath() + QStringLiteral("/.mount_NEC-Wo1a2b3c/usr/bin/solvers/onec"), app);
        qunsetenv("APPDIR");
        makeExecutable(app + QStringLiteral("/solvers/Nec2dXS1k5.exe"), "#!/bin/sh\n");
        const auto moved = elsewhere.filePath(QStringLiteral("moved folder"));
        const auto savesInside = necwb::ui::solverSettings::choosePath(QStringLiteral("nec2dxs"),
                app + QStringLiteral("/solvers/Nec2dXS1k5.exe"), app)
            && settings.value(QStringLiteral("analysis/executables/nec2dxs")).toString()
                == QStringLiteral("solvers/Nec2dXS1k5.exe")
            && necwb::ui::solverSettings::chosenPaths(moved).value(QStringLiteral("nec2dxs"))
                == QDir::toNativeSeparators(moved + QStringLiteral("/solvers/Nec2dXS1k5.exe"));
        if (savedDxs.isValid()) settings.setValue(QStringLiteral("analysis/executables/nec2dxs"), savedDxs);
        else settings.remove(QStringLiteral("analysis/executables/nec2dxs"));
        const auto savesChosen = necwb::ui::solverSettings::choosePath(QStringLiteral("nec2"), userNec2c)
            && necwb::ui::solverSettings::chosenPaths().value(QStringLiteral("nec2")) == userNec2c
            && necwb::ui::solverSettings::choosePath(QStringLiteral("nec2"), {})
            && !settings.contains(QStringLiteral("analysis/executables/nec2"));
        if (savedChoice.isValid()) settings.setValue(QStringLiteral("analysis/executables/nec2"), savedChoice);
        // A run records the engine build that made it.
        QTemporaryDir runs;
        necwb::ui::AnalysisRunStore store(runs.path());
        const auto record = store.create(QStringLiteral("nec2"), {}, QStringLiteral("analysis"), {}, bundled.path);
        const auto reloaded = store.load();
        const auto runRecordsEngine = record.engineVersion == QStringLiteral("nec2c 1.3.3 (55be1e0)")
            && reloaded.size() == 1 && reloaded.front().engineVersion == record.engineVersion
            && reloaded.front().enginePath == bundled.path
            && reloaded.front().backend == QStringLiteral("nec2")
            && necwb::ui::runContext(record).endsWith(QStringLiteral("Backend: nec2c · nec2c 1.3.3 (55be1e0)"));
        qputenv("PATH", savedPath);
        if (!nothing || !onPath || !beside || !solversFirst || !chosenFirst || !probed || !notAsked
            || !refusesBundled || !refusesAppImage || !savesInside || !savesChosen || !runRecordsEngine
            || !sharedExamples || !prefixInstall || !containment || !examplesBeside || !sidecarForNec2cOnly
            || !userGuide || !onecBundled || !betaReleaseShown || !replacedNotBundled || !userBuildLabelled) {
            qWarning() << "solver lookup" << nothing << onPath << beside << solversFirst << chosenFirst
                       << probed << notAsked << refusesBundled << refusesAppImage << savesInside << savesChosen
                       << runRecordsEngine << sharedExamples << prefixInstall << containment << examplesBeside << sidecarForNec2cOnly << userGuide << versions.version(QStringLiteral("nec2"), userNec2c)
                       << onecBundled << betaReleaseShown << replacedNotBundled << userBuildLabelled
                       << necwb::ui::solverLabel(QStringLiteral("opennec"), bundledOnecFound)
                       << necwb::ui::solverLabel(QStringLiteral("opennec"), replaced)
                       << necwb::ui::solverLabel(QStringLiteral("opennec"), userBuild);
            return NECWB_SMOKE_FAILURE("solver lookup and saved paths");
        }
    }
    return 0;
}

auto retiredSettings(QApplication& /*application*/) -> int
{
    // Settings that earlier layouts saved go once, gated by ui/layoutVersion; the single solver
    // path of early versions moves to the selected backend first.
    NECWB_SMOKE_STEP();
    {
        QSettings settings;
        const auto savedBackend = settings.value(QStringLiteral("analysis/backendId"));
        const auto savedPath = settings.value(QStringLiteral("analysis/executables/opennec"));
        settings.remove(QStringLiteral("ui/layoutVersion"));
        settings.remove(QStringLiteral("analysis/executables/opennec"));
        settings.setValue(QStringLiteral("analysis/backendId"), QStringLiteral("opennec"));
        settings.setValue(QStringLiteral("analysis/executablePath"), QStringLiteral("/opt/onec"));
        const QStringList retired{QStringLiteral("workspaceWindows/optimization/geometry"),
            QStringLiteral("resultWindows/impedance/visible"), QStringLiteral("mainWindow/geometry"),
            QStringLiteral("mainWindow/normalGeometry"), QStringLiteral("mainWindow/state"),
            QStringLiteral("modelCheckWindow/geometry"), QStringLiteral("runMonitorWindow/geometry")};
        for (const auto& key : retired) settings.setValue(key, 1);
        settings.setValue(QStringLiteral("mainWindow/v2/leftColumnWidth"), 420);
        necwb::ui::retireOldSettings();
        const auto retiredGone = std::ranges::none_of(retired,
            [&settings](const QString& key) { return settings.contains(key); });
        const auto cleaned = retiredGone && !settings.contains(QStringLiteral("analysis/executablePath"))
            && settings.value(QStringLiteral("analysis/executables/opennec")).toString()
                == QStringLiteral("/opt/onec")
            && settings.value(QStringLiteral("mainWindow/v2/leftColumnWidth")).toInt() == 420
            && settings.value(QStringLiteral("ui/layoutVersion")).toInt() == 2;
        settings.setValue(QStringLiteral("mainWindow/state"), 1);
        necwb::ui::retireOldSettings();
        const auto ranOnce = settings.contains(QStringLiteral("mainWindow/state"));
        settings.remove(QStringLiteral("mainWindow"));
        settings.setValue(QStringLiteral("analysis/backendId"), savedBackend);
        if (savedBackend.isNull()) settings.remove(QStringLiteral("analysis/backendId"));
        settings.setValue(QStringLiteral("analysis/executables/opennec"), savedPath);
        if (savedPath.isNull()) settings.remove(QStringLiteral("analysis/executables/opennec"));
        if (!cleaned || !ranOnce) return NECWB_SMOKE_FAILURE("retired settings removed once");
    }
    // Version 2 drops a solver path saved only because the PATH had it, so the bundled nec2c
    // is found first, and keeps the engine, every other path and a path that has gone.
    NECWB_SMOKE_STEP();
    {
        QSettings settings;
        const QStringList keys{QStringLiteral("analysis/backendId"),
            QStringLiteral("analysis/executables/nec2"), QStringLiteral("analysis/executables/opennec"),
            QStringLiteral("analysis/executables/nec2dxs")};
        std::vector<QVariant> saved;
        for (const auto& key : keys) saved.push_back(settings.value(key));
        const auto savedPath = qgetenv("PATH");
        QTemporaryDir bin;
        QFile fake(bin.filePath(QStringLiteral("nec2c") + ExecutableSuffix));
        fake.open(QIODevice::WriteOnly);
        fake.write("#!/bin/sh\n");
        fake.close();
        fake.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        qputenv("PATH", QFile::encodeName(bin.path()));
        const auto migrate = [&settings](const QString& nec2) {
            settings.setValue(QStringLiteral("ui/layoutVersion"), 1);
            settings.setValue(QStringLiteral("analysis/executables/nec2"), nec2);
            necwb::ui::retireOldSettings();
        };
        settings.setValue(QStringLiteral("analysis/backendId"), QStringLiteral("nec2"));
        settings.setValue(QStringLiteral("analysis/executables/opennec"), QStringLiteral("/opt/onec"));
        settings.setValue(QStringLiteral("analysis/executables/nec2dxs"), QStringLiteral("C:/4nec2/Nec2dXS1k5.exe"));
        // The same file by another spelling counts as the one on the PATH.
        migrate(bin.path() + QStringLiteral("/./nec2c") + ExecutableSuffix);
        const auto foundDropped = !settings.contains(QStringLiteral("analysis/executables/nec2"))
            && settings.value(QStringLiteral("analysis/executables/opennec")).toString() == QStringLiteral("/opt/onec")
            && settings.value(QStringLiteral("analysis/executables/nec2dxs")).toString()
                == QStringLiteral("C:/4nec2/Nec2dXS1k5.exe")
            && settings.value(QStringLiteral("analysis/backendId")).toString() == QStringLiteral("nec2")
            && settings.value(QStringLiteral("ui/layoutVersion")).toInt() == 2;
        // Startup again leaves a path saved since; a path that has gone stays chosen.
        settings.setValue(QStringLiteral("analysis/executables/nec2"), fake.fileName());
        necwb::ui::retireOldSettings();
        const auto ranOnce = settings.value(QStringLiteral("analysis/executables/nec2")).toString() == fake.fileName();
        migrate(QStringLiteral("/gone/nec2c"));
        const auto missingKept = settings.value(QStringLiteral("analysis/executables/nec2")).toString()
            == QStringLiteral("/gone/nec2c");
        qputenv("PATH", savedPath);
        for (std::size_t index = 0; index < keys.size(); ++index) {
            if (saved[index].isValid()) settings.setValue(keys[index], saved[index]);
            else settings.remove(keys[index]);
        }
        if (!foundDropped || !ranOnce || !missingKept) {
            qWarning() << "solver path migration" << foundDropped << ranOnce << missingKept;
            return NECWB_SMOKE_FAILURE("found solver paths retired once");
        }
    }
    return 0;
}

auto launchAndReopen(QApplication& application) -> int
{
    // Launch: with no model the workspace shows the start panel in its center; reopening the
    // last model obeys the setting, Shift, a missing file and an attempt that never finished.
    NECWB_SMOKE_STEP();
    {
        QSettings launchSettings;
        const QStringList launchKeys{QStringLiteral("files/recentModels"),
            QStringLiteral("files/recentOpened"), QStringLiteral("files/reopenLastModel"),
            QStringLiteral("files/reopening"), QStringLiteral("files/closedOnExample")};
        std::vector<QVariant> savedLaunch;
        for (const auto& key : launchKeys) savedLaunch.push_back(launchSettings.value(key));
        QTemporaryDir launchDirectory;
        const auto lastPath = launchDirectory.filePath(QStringLiteral("last.nec"));
        QFile lastFile(lastPath);
        if (lastFile.open(QIODevice::WriteOnly)) lastFile.write("GW 1 11 -5 0 6 5 0 6 0.001\nGE 0\nEN\n");
        lastFile.close();
        const auto missingPath = launchDirectory.filePath(QStringLiteral("gone.nec"));
        const auto launch = [&](const QStringList& recent, bool reopen, const QString& pending,
                                bool shift) {
            launchSettings.setValue(QStringLiteral("files/recentModels"), recent);
            necwb::ui::recentModels::setReopenAtStartup(reopen);
            necwb::ui::recentModels::setPendingReopen(pending);
            necwb::ui::exampleModels::setClosedOnExample(false);
            auto window = std::make_unique<necwb::ui::MainWindow>();
            window->resize(1400, 900);
            window->show();
            application.processEvents();
            window->reopenLastModel(shift);
            application.processEvents();
            return window;
        };
        const auto startShown = [](necwb::ui::MainWindow& window) {
            auto* start = window.findChild<QWidget*>(QStringLiteral("startPanel"));
            auto* split = window.findChild<QWidget*>(QStringLiteral("workbenchSplit"));
            return start != nullptr && start->isVisible() && split != nullptr && split->isVisible();
        };
        const auto stale = launch({lastPath}, true, lastPath, false);
        const auto staleSkipped = startShown(*stale)
            && stale->statusBar()->currentMessage() == QStringLiteral(
                "Skipped reopening %1: it did not finish opening last time")
                .arg(QDir::toNativeSeparators(lastPath))
            && necwb::ui::recentModels::pendingReopen().isEmpty();
        const auto missing = launch({missingPath}, true, {}, false);
        const auto missingReported = startShown(*missing)
            && missing->statusBar()->currentMessage()
                == QStringLiteral("Last model not found: %1").arg(QDir::toNativeSeparators(missingPath));
        const auto settingOff = launch({lastPath}, false, {}, false);
        const auto shiftHeld = launch({lastPath}, true, {}, true);
        const auto skipped = startShown(*settingOff) && startShown(*shiftHeld);
        const auto reopened = launch({lastPath}, true, {}, false);
        auto* reopenedGeometry = reopened->findChild<QWidget*>(QStringLiteral("geometryWorkspace"));
        const auto lastReopened = !startShown(*reopened) && reopenedGeometry != nullptr
            && reopenedGeometry->isVisible() && reopened->windowTitle().startsWith(QStringLiteral("last.nec"))
            && necwb::ui::recentModels::pendingReopen().isEmpty();
        // The reopened model's views fit once the window has its final size, and keep fitting
        // through resizes until the user zooms one.
        reopened->resize(1600, 1000);
        application.processEvents();
        necwb::ui::GeometryView* plane = nullptr;
        for (auto* candidate : reopened->findChildren<necwb::ui::GeometryView*>())
            if (plane == nullptr && candidate->isVisible()) plane = candidate;
        const auto fittedNow = [&] {
            const auto shown = plane->grab().toImage();
            plane->fitToView();
            return shown == plane->grab().toImage();
        };
        const auto fittedAfterResize = plane != nullptr && fittedNow();
        auto zoomStaysAfterResize = false;
        if (plane != nullptr) {
            QWheelEvent zoom(QPointF(plane->rect().center()), plane->mapToGlobal(QPointF(plane->rect().center())),
                {}, {0, 240}, Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
            QApplication::sendEvent(plane, &zoom);
            reopened->resize(1500, 950);
            application.processEvents();
            zoomStaysAfterResize = !fittedNow();
        }
        const auto popupShortcut = std::ranges::count_if(reopened->findChildren<QAction*>(),
            [](const QAction* action) {
                return action->shortcuts().contains(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_O));
            }) == 1 && reopened->findChild<QAction*>(QStringLiteral("openRecentPopupAction")) != nullptr;
        for (std::size_t index = 0; index < launchKeys.size(); ++index) {
            if (savedLaunch[index].isValid()) launchSettings.setValue(launchKeys[index], savedLaunch[index]);
            else launchSettings.remove(launchKeys[index]);
        }
        if (!staleSkipped || !missingReported || !skipped || !lastReopened || !popupShortcut
            || !fittedAfterResize || !zoomStaysAfterResize) {
            qWarning() << "launch" << staleSkipped << missingReported << skipped << lastReopened
                       << popupShortcut << fittedAfterResize << zoomStaysAfterResize << stale->statusBar()->currentMessage()
                       << missing->statusBar()->currentMessage() << reopened->windowTitle();
            return NECWB_SMOKE_FAILURE("launch start panel and reopen");
        }
    }
    return 0;
}

auto startPanel(QApplication& application) -> int
{
    // The start panel: its buttons trigger New, Open and Open Example, its recent list shows
    // file, folder and when each was opened, opens a row when activated, and is no taller
    // than its rows.
    auto startPanelValid = false;
    NECWB_SMOKE_STEP();
    {
        QTemporaryDir recentDirectory;
        const auto firstPath = recentDirectory.filePath(QStringLiteral("first.nec"));
        const auto secondPath = recentDirectory.filePath(QStringLiteral("second.nec"));
        for (const auto& path : {firstPath, secondPath}) {
            QFile file(path);
            if (file.open(QIODevice::WriteOnly)) file.write("GE 0\nEN\n");
        }
        QSettings recentSettings;
        const auto savedList = recentSettings.value(QStringLiteral("files/recentModels"));
        const auto savedOpened = recentSettings.value(QStringLiteral("files/recentOpened"));
        necwb::ui::recentModels::clear();
        necwb::ui::recentModels::remember(secondPath);
        const auto files = necwb::ui::recentModels::remember(firstPath);
        QAction startNew;
        QAction startOpen;
        auto newTriggered = false;
        auto openTriggered = false;
        auto exampleRequested = false;
        QObject::connect(&startNew, &QAction::triggered, [&newTriggered] { newTriggered = true; });
        QObject::connect(&startOpen, &QAction::triggered, [&openTriggered] { openTriggered = true; });
        QAction startExample;
        QObject::connect(&startExample, &QAction::triggered, [&exampleRequested] { exampleRequested = true; });
        QString opened;
        necwb::ui::StartPanel start(&startNew, &startOpen, &startExample,
            [&opened](const QString& path) { opened = path; });
        start.resize(900, 650);
        start.setRecentFiles(files);
        start.show();
        application.processEvents();
        auto* list = start.findChild<QTreeWidget*>(QStringLiteral("startRecentModels"));
        for (const auto* name : {"startNewModel", "startOpenModel", "startOpenExample"})
            if (auto* button = start.findChild<QPushButton*>(QString::fromLatin1(name))) button->click();
        if (list != nullptr && list->topLevelItemCount() == 2)
            emit list->itemActivated(list->topLevelItem(1), 0);
        startPanelValid = list != nullptr && list->topLevelItemCount() == 2
            && list->topLevelItem(0)->text(0) == QStringLiteral("first.nec")
            && list->topLevelItem(0)->text(1)
                == QDir::toNativeSeparators(QFileInfo(firstPath).absolutePath())
            && !list->topLevelItem(0)->text(2).isEmpty()
            && opened == QFileInfo(secondPath).absoluteFilePath()
            && newTriggered && openTriggered && exampleRequested
            && list->height() < 4 * list->sizeHintForRow(0) + list->header()->height() + 8
            && list->geometry().bottom() < start.height() / 2;
        if (!startPanelValid)
            qWarning() << "start panel" << (list ? list->topLevelItemCount() : -1) << opened
                       << newTriggered << openTriggered << exampleRequested
                       << (list ? list->height() : -1);
        for (const auto& [key, value] : {std::pair{QStringLiteral("files/recentModels"), savedList},
                 std::pair{QStringLiteral("files/recentOpened"), savedOpened}}) {
            if (value.isValid()) recentSettings.setValue(key, value);
            else recentSettings.remove(key);
        }
    }
    const auto passed = startPanelValid;
    if (!passed) return NECWB_SMOKE_FAILURE("final integrated smoke state");
    return 0;
}

}

auto startupSteps() -> std::vector<SmokeStep>
{
    return {
        {"solver backend selection", &solverBackendSelection},
        {"solver lookup and saved paths", &solverLookup},
        {"retired settings and solver paths", &retiredSettings},
        {"launch start panel and reopen", &launchAndReopen},
        {"start panel", &startPanel},
    };
}
