// The measured group (alpha.7): one measured file shared by the Smith chart, the SWR and the
// impedance plots, loaded from any of them or the File menu, shown or hidden everywhere at once;
// Measured ▾ → Info…; the "estimate" label and the changed-feed-system warning; the readout's
// Δf and "no measurement"; dropped samples breaking every trace; no non-finite value reaching a
// plot; "measured at" kept the same in this session and the next; ↑/↓ on the Feed page across
// places; the sweep plots' selected-frequency caption clear of the axes and the legend; and the
// run comparison renamed "Compare with run…".
#include "PlotSmokeSupport.h"

#include "nec/FeedChainComment.h"
#include "ui/analysis/FeedPartStyle.h"
#include "ui/analysis/MeasuredData.h"
#include "ui/analysis/MeasuredMenu.h"
#include "ui/setup/FeedChainEditor.h"

#include <QHelpEvent>

namespace {

using necwb::analysis::ReferencePlane;

// The checks of one step, reported by name; the step fails if any did.
class Checks {
public:
    explicit Checks(const char* step) : step_(step) {}
    void operator()(const char* name, bool passed)
    {
        if (passed) return;
        std::fprintf(stderr, "%s: %s failed\n", step_, name);
        failed_ = true;
    }
    [[nodiscard]] auto result(const char* file, int line) const -> int
    {
        return failed_ ? smokeFailure(step_, file, line) : 0;
    }

private:
    const char* step_;
    bool failed_{};
};

void paint(QWidget& widget)
{
    QImage image(widget.size(), QImage::Format_ARGB32_Premultiplied);
    QPainter painter(&image);
    widget.render(&painter);
}

auto writeFile(const QTemporaryDir& folder, const QString& name, const char* text) -> QString
{
    const auto path = folder.filePath(name);
    QFile file(path);
    if (file.open(QIODevice::WriteOnly | QIODevice::Text)) file.write(text);
    return path;
}

// Answers the next file dialog with this path, as a user typing it and pressing Open would.
// Qt's own dialog, as a platform's native one (a desktop portal) cannot be answered from here.
void answerFileDialog(const QString& path)
{
    QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs, true);
    auto* timer = new QTimer;
    auto tries = std::make_shared<int>(0);
    QObject::connect(timer, &QTimer::timeout, [timer, path, tries] {
        auto* modal = QApplication::activeModalWidget();
        auto* dialog = qobject_cast<QFileDialog*>(modal);
        if (dialog != nullptr) {
            if (auto* name = dialog->findChild<QLineEdit*>(QStringLiteral("fileNameEdit")))
                name->setText(path);
            QMetaObject::invokeMethod(dialog, "accept");
        } else if (auto* box = qobject_cast<QMessageBox*>(modal)) {
            qWarning() << "file dialog said:" << box->text();
            box->reject();
        }
        if (dialog != nullptr || ++*tries > 250) {
            timer->stop();
            timer->deleteLater();
        }
    });
    timer->start(20);
}

// A controller with its full view and column in a host, the sample result (14.0–14.2 MHz) at
// 14.1 MHz.
struct Host {
    explicit Host(QApplication& application, int width = 1100)
        : application(application)
    {
        auto* layout = new QHBoxLayout(&host);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->addWidget(results.fullView(), 1);
        layout->addWidget(results.column());
        host.resize(width, 760);
        host.show();
        results.setResults(necwb::ui::ResultData::make(sampleResult()), QStringLiteral("measured"), {});
        results.setFrequency(14.1);
        application.processEvents();
    }
    void show(necwb::ui::ResultView view)
    {
        results.showView(view);
        application.processEvents();
    }
    // In the full view: the results column's thumbnail is a sweep view too, with the same
    // names (and a Measured ▾ that is never shown).
    template <typename T = QWidget>
    auto find(const char* name) -> T*
    {
        return results.fullView()->findChild<T*>(QString::fromLatin1(name));
    }
    auto action(const char* name) -> QAction* { return find<QAction>(name); }
    // A property of a widget, painted first so it is up to date.
    auto property(const char* widget, const char* name) -> QVariant
    {
        auto* found = find(widget);
        if (found == nullptr) return {};
        paint(*found);
        return found->property(name);
    }
    auto smith(const char* name) -> QVariant
    {
        show(necwb::ui::ResultView::SmithChart);
        return property("smithChart", name);
    }
    auto swr(const char* name) -> QVariant
    {
        show(necwb::ui::ResultView::Swr);
        return property("swrSweepPlot", name);
    }
    auto impedance(const char* name) -> QVariant
    {
        show(necwb::ui::ResultView::Swr);
        return property("impedanceSweepPlot", name);
    }
    void setChain(const std::string& lines)
    {
        chain = necwb::nec::readFeedChain(necwb::nec::NecParser{}.parse(lines + "CE\nEN\n")).chain;
        results.setFeedChain(chain);
        application.processEvents();
    }
    void showAt(ReferencePlane plane)
    {
        show(necwb::ui::ResultView::SmithChart);
        auto* combo = find<QComboBox>("smithPlane");
        const auto index = combo->findData(static_cast<int>(plane));
        combo->setCurrentIndex(index);
        Q_EMIT combo->activated(index);
        application.processEvents();
    }

    QApplication& application;
    QWidget host;
    necwb::ui::ResultsController results{&host};
    std::optional<necwb::model::FeedChain> chain;
};

const char* const DipoleFile = "! analyzer\n# MHz S RI R 50\n13.9 0.2 0\n14.0 0.1 0\n14.05 0 0.05\n"
                               "14.1 0.05 0\n14.15 0.05 0.05\n14.2 0.1 0.1\n14.3 0.2 0.1\n";
const char* const OtherFile = "# kHz S MA R 75\n14000 0.1 10\n14100 0.2 20\n14200 0.3 30\n";
const std::string Chain = "CM NECWB feed line RG-213 length=33ft\n"
                          "CM NECWB match radio transformer 2:1\n";

// One file for every plot: loaded from the Smith chart, then from the sweep plots, shown and
// hidden everywhere from either menu and the legend, removed from either.
auto sharedMeasurement(QApplication& application) -> int
{
    Checks check("measured shared");
    QTemporaryDir folder;
    QSettings{}.remove(QStringLiteral("results"));
    const auto dipole = writeFile(folder, QStringLiteral("dipole.s1p"), DipoleFile);
    const auto other = writeFile(folder, QStringLiteral("other.s1p"), OtherFile);
    Host host(application);
    host.results.openModel(folder.filePath(QStringLiteral("model.nec")));
    host.results.setResults(necwb::ui::ResultData::make(sampleResult()), QStringLiteral("measured"), {});
    application.processEvents();

    // Both views have the same Measured ▾.
    for (const auto* prefix : {"smith", "sweep"}) {
        for (const auto* rest : {"LoadMeasured", "ShowMeasured", "MeasuredAtFeedpoint",
                 "MeasuredAtRadio", "MeasuredInfo", "RemoveMeasured"}) {
            const auto name = QByteArray(prefix) + rest;
            check(name.constData(), host.action(name.constData()) != nullptr);
        }
    }
    check("sweep Measured button", host.find<QToolButton>("sweepMeasured") != nullptr);
    if (host.action("smithLoadMeasured") == nullptr || host.action("sweepLoadMeasured") == nullptr)
        return check.result(__FILE__, __LINE__);

    // Load… on the Smith chart: the chart, the SWR plot (thumbnail and full) and the impedance
    // plot all show it.
    host.show(necwb::ui::ResultView::SmithChart);
    answerFileDialog(dipole);
    host.action("smithLoadMeasured")->trigger();
    application.processEvents();
    check("loaded from the Smith chart", host.results.measured() && host.results.measured()->path == dipole);
    check("on the Smith chart", host.smith("measuredPointCount").toInt() == 7);
    check("on the SWR plot", host.swr("measuredPointCount").toInt() == 5);
    check("R and X on the impedance plot", host.impedance("measuredSeriesCount").toInt() == 2);
    check("in the SWR legend", host.swr("measuredLegendText").toString() == QStringLiteral("dipole.s1p"));
    check("R and X in the impedance legend", host.impedance("measuredLegendTexts").toStringList()
            == QStringList{QStringLiteral("dipole.s1p R"), QStringLiteral("dipole.s1p X")});
    auto* thumbnail = host.results.column()->findChild<QWidget*>(QStringLiteral("swrSweepPlot"));
    if (thumbnail) paint(*thumbnail);
    check("on the thumbnail", thumbnail && thumbnail->property("measuredPointCount").toInt() == 5);
    check("Show checked on both menus", host.action("smithShowMeasured")->isChecked()
            && host.action("sweepShowMeasured")->isChecked());

    // Show unchecked on the sweep plots hides it everywhere, both menus agreeing.
    host.show(necwb::ui::ResultView::Swr);
    host.action("sweepShowMeasured")->trigger();
    application.processEvents();
    check("hidden on the SWR plot", host.swr("measuredPointCount").toInt() == 0);
    check("hidden on the impedance plot", host.impedance("measuredSeriesCount").toInt() == 0);
    check("hidden on the Smith chart", host.smith("measuredPointCount").toInt() == 0);
    check("legend says hidden", host.swr("measuredLegendText").toString()
            == QStringLiteral("dipole.s1p (hidden)"));
    check("Show unchecked on both menus", !host.action("smithShowMeasured")->isChecked()
            && !host.action("sweepShowMeasured")->isChecked());
    if (thumbnail) paint(*thumbnail);
    check("hidden on the thumbnail", thumbnail && thumbnail->property("measuredPointCount").toInt() == 0);

    // A click on the legend entry shows it again, everywhere.
    host.show(necwb::ui::ResultView::Swr);
    auto* swrPlot = host.find("swrSweepPlot");
    paint(*swrPlot);
    const auto entry = swrPlot->property("measuredLegendRect").toRectF();
    check("legend entry has room", !entry.isEmpty());
    QTest::mouseClick(swrPlot, Qt::LeftButton, {}, entry.center().toPoint());
    application.processEvents();
    check("legend click shows it", host.swr("measuredPointCount").toInt() == 5
            && host.smith("measuredPointCount").toInt() == 7
            && host.action("smithShowMeasured")->isChecked());
    // And on the impedance plot's entry, hides it.
    auto* impedancePlot = host.find("impedanceSweepPlot");
    host.show(necwb::ui::ResultView::Swr);
    paint(*impedancePlot);
    QTest::mouseClick(impedancePlot, Qt::LeftButton, {},
        impedancePlot->property("measuredLegendRect").toRectF().center().toPoint());
    application.processEvents();
    check("impedance legend click hides it", !host.results.measuredState().shown
            && host.smith("measuredPointCount").toInt() == 0);

    // Load… on the sweep plots replaces it, shown again, on every plot.
    answerFileDialog(other);
    host.show(necwb::ui::ResultView::Swr);
    host.action("sweepLoadMeasured")->trigger();
    application.processEvents();
    check("loaded from the sweep plots", host.results.measured()
            && host.results.measured()->path == other && host.results.measuredState().shown);
    check("replaced on the Smith chart", host.smith("measuredPointCount").toInt() == 3
            && host.smith("legendLabels").toStringList().contains(QStringLiteral("other.s1p")));
    check("replaced in the sweep legend",
        host.swr("measuredLegendText").toString() == QStringLiteral("other.s1p"));

    // Remove on the Smith chart: gone from every plot and both menus.
    host.show(necwb::ui::ResultView::SmithChart);
    host.action("smithRemoveMeasured")->trigger();
    application.processEvents();
    check("removed everywhere", !host.results.measured() && host.swr("measuredPointCount").toInt() == 0
            && host.swr("measuredLegendText").toString().isEmpty()
            && !host.action("sweepRemoveMeasured")->isEnabled()
            && !host.action("smithShowMeasured")->isEnabled());
    QSettings{}.remove(QStringLiteral("results"));
    return check.result(__FILE__, __LINE__);
}

// File → Load measurement… in the main window, and the run comparison's new words.
auto fileMenuAndRename(QApplication& application) -> int
{
    Checks check("measured file menu");
    QTemporaryDir folder;
    QSettings{}.remove(QStringLiteral("results"));
    const auto dipole = writeFile(folder, QStringLiteral("menu.s1p"), DipoleFile);
    {
        necwb::ui::MainWindow window;
        window.show();
        application.processEvents();
        auto* load = window.findChild<QAction*>(QStringLiteral("loadMeasurementAction"));
        auto* fileMenu = window.findChild<QMenu*>(QStringLiteral("fileMenu"));
        check("in the File menu", load != nullptr && fileMenu != nullptr
                && fileMenu->actions().contains(load)
                && load->text().remove(QLatin1Char('&')) == QStringLiteral("Load Measurement…"));
        if (load != nullptr) {
            answerFileDialog(dipole);
            load->trigger();
            application.processEvents();
        }
        auto* smithShow = window.findChild<QAction*>(QStringLiteral("smithShowMeasured"));
        auto* sweepShow = window.findChild<QAction*>(QStringLiteral("sweepShowMeasured"));
        check("loaded for every plot", window.statusBar()->currentMessage().contains(
                QStringLiteral("menu.s1p")));
        check("menus know it", smithShow != nullptr && sweepShow != nullptr);

        // "Compare with run…", never "Overlay", in the results column and the full views.
        auto* compare = window.findChild<QPushButton*>(QStringLiteral("chooseHistoricalOverlay"));
        auto* shown = window.findChild<QCheckBox*>(QStringLiteral("showHistoricalOverlay"));
        check("Compare with run…", compare != nullptr && compare->text() == QStringLiteral("Compare with run…"));
        check("Compare", shown != nullptr && shown->text() == QStringLiteral("Compare"));
        auto* sweepCompare = window.findChild<QCheckBox*>(QStringLiteral("sweepShowReference"));
        check("Show Compared Run", sweepCompare != nullptr
                && sweepCompare->text() == QStringLiteral("Show Compared Run"));
        auto* pin = window.findChild<QToolButton*>(QStringLiteral("pinRunReferenceButton"));
        check("Compare with Run", pin == nullptr || pin->text() == QStringLiteral("Compare with Run"));
        QStringList stale;
        for (auto* widget : window.findChildren<QAbstractButton*>()) {
            if (widget->text().contains(QStringLiteral("Overlay"))
                && widget->text() != QStringLiteral("Current Overlay"))
                stale.push_back(widget->text());
        }
        for (auto* action : window.findChildren<QAction*>()) {
            if (action->text().contains(QStringLiteral("Overlay"))) stale.push_back(action->text());
        }
        check("no Overlay left", stale.isEmpty());
        if (!stale.isEmpty()) qWarning() << "still Overlay:" << stale;
        window.close();
    }
    necwb::ui::HistoricalOverlayControl control(QStringLiteral("test/compare"));
    control.setSelection(QStringLiteral("run 3"), QStringLiteral("Compatible"));
    auto* button = control.findChild<QPushButton*>(QStringLiteral("chooseHistoricalOverlay"));
    check("Compared with: run", button != nullptr && button->toolTip() == QStringLiteral("Compared with: run 3"));
    control.clearSelection();
    auto* compatibility = control.findChild<QLabel*>(QStringLiteral("historicalOverlayCompatibility"));
    check("no run chosen", compatibility != nullptr
            && compatibility->text() == QStringLiteral("No run chosen to compare"));
    QSettings{}.remove(QStringLiteral("test"));
    QSettings{}.remove(QStringLiteral("results"));
    return check.result(__FILE__, __LINE__);
}

// Measured ▾ → Info…: small, not modal, and following the measurement and the planes.
auto measurementInfo(QApplication& application) -> int
{
    Checks check("measured info");
    QTemporaryDir folder;
    QSettings{}.remove(QStringLiteral("results"));
    // 14.2 MHz is an ideal open: dropped.
    const auto path = writeFile(folder, QStringLiteral("info.s1p"),
        "# MHz S RI R 75\n13.9 0.1 0\n14.0 0.1 0\n14.1 0 0\n14.2 1 0\n14.3 0.1 0\n14.4 0.1 0\n");
    Host host(application);
    host.results.loadMeasured(path);
    host.show(necwb::ui::ResultView::SmithChart);
    auto* menu = dynamic_cast<necwb::ui::MeasuredMenu*>(host.find<QToolButton>("smithMeasured"));
    if (menu == nullptr || host.action("smithMeasuredInfo") == nullptr)
        return NECWB_SMOKE_FAILURE("measured info controls");
    host.action("smithMeasuredInfo")->trigger();
    application.processEvents();
    auto* popup = menu->infoPopup();
    check("opens", popup != nullptr && popup->isVisible());
    if (popup == nullptr) return check.result(__FILE__, __LINE__);
    check("not modal, a window of its own", !popup->isModal() && popup->isWindow()
            && (popup->windowFlags() & Qt::Tool) == Qt::Tool);
    check("small", popup->width() < 700 && popup->height() < 400);
    const auto has = [popup](const QString& text) {
        return popup->lines().join(QLatin1Char('\n')).contains(text);
    };
    check("file", has(QStringLiteral("File: info.s1p")));
    check("folder", has(QStringLiteral("Folder: ") + QDir::toNativeSeparators(QFileInfo(path).absolutePath())));
    check("range", has(QStringLiteral("Frequencies: 13.900 – 14.400 MHz")));
    check("samples and dropped", has(QStringLiteral("Samples: 6, 1 dropped")));
    check("format and Z0", has(QStringLiteral("MHz, RI · file Z0 75 Ω")));
    check("where measured", has(QStringLiteral("Measured at: the antenna (feedpoint)")));
    check("as measured", has(QStringLiteral("Shown: as measured (no feed system)")));

    // With a feed system, measured at the radio and shown at the antenna: moved, an estimate;
    // the open pop-up follows.
    host.setChain(Chain);
    host.show(necwb::ui::ResultView::SmithChart);
    host.action("smithMeasuredAtRadio")->trigger();
    host.showAt(ReferencePlane::Feedpoint);
    check("measured at the radio", has(QStringLiteral("Measured at: the radio (through the feed line)")));
    check("moved to the antenna, an estimate", has(QStringLiteral(
        "Shown: moved to the antenna: estimate: backed out through the current feed system")));
    host.showAt(ReferencePlane::Radio);
    check("as measured at the radio", has(QStringLiteral("Shown: as measured, at the radio")));
    host.action("smithMeasuredAtFeedpoint")->trigger();
    application.processEvents();
    check("moved forward to the radio",
        has(QStringLiteral("Shown: moved forward through the feed system to the radio")));
    host.action("smithShowMeasured")->trigger();
    application.processEvents();
    check("says hidden", has(QStringLiteral("(hidden)")));
    // The sweep plots' Info… is the same text; the Smith chart's closes as its view goes.
    const auto smithLines = popup->lines();
    host.show(necwb::ui::ResultView::Swr);
    check("closes with its view", !popup->isVisible());
    host.action("sweepMeasuredInfo")->trigger();
    application.processEvents();
    auto* sweepMenu = dynamic_cast<necwb::ui::MeasuredMenu*>(host.find<QToolButton>("sweepMeasured"));
    auto* sweepPopup = sweepMenu != nullptr ? sweepMenu->infoPopup() : nullptr;
    check("same on the sweep plots", sweepPopup != nullptr && sweepPopup->isVisible()
            && sweepPopup->lines() == smithLines);
    host.results.removeMeasured();
    application.processEvents();
    check("closes on Remove", sweepPopup != nullptr && !sweepPopup->isVisible());
    QSettings{}.remove(QStringLiteral("results"));
    return check.result(__FILE__, __LINE__);
}

// A file measured at the radio shown at the antenna is labelled an estimate; once the feed
// system differs from the one recorded with the file, the readout warns and points to Show at:
// Radio. The recorded feed system is saved, lines and hash, with the file.
auto estimateAndWarning(QApplication& application) -> int
{
    Checks check("measured estimate");
    QTemporaryDir folder;
    QSettings{}.remove(QStringLiteral("results"));
    const auto path = writeFile(folder, QStringLiteral("radio.s1p"), DipoleFile);
    const auto modelPath = folder.filePath(QStringLiteral("estimate.nec"));
    Host host(application);
    host.results.openModel(modelPath);
    host.results.setResults(necwb::ui::ResultData::make(sampleResult()), QStringLiteral("measured"), {});
    host.setChain(Chain);
    host.results.loadMeasured(path);
    host.show(necwb::ui::ResultView::SmithChart);
    host.action("smithMeasuredAtRadio")->trigger();
    application.processEvents();
    const auto estimate = QStringLiteral("estimate: backed out through the current feed system");

    // At the radio it is exactly as measured: no label.
    host.showAt(ReferencePlane::Radio);
    check("no label at the radio", !host.smith("readout").toString().contains(estimate)
            && !host.smith("legendLines").toStringList().join(QLatin1Char('|')).contains(estimate));
    host.showAt(ReferencePlane::Feedpoint);
    const auto readout = host.smith("readout").toString();
    check("readout labelled", readout.contains(estimate));
    check("legend labelled", host.smith("legendLines").toStringList().contains(
        QStringLiteral("radio.s1p · ") + estimate));
    check("no warning yet", !readout.contains(QStringLiteral("feed system changed")));
    check("SWR legend labelled", host.swr("measuredLegendText").toString().contains(estimate));
    check("impedance R and X labelled", host.impedance("measuredLegendTexts").toStringList()
            == QStringList{QStringLiteral("radio.s1p R · ") + estimate,
                QStringLiteral("radio.s1p X · ") + estimate});
    auto* summary = [&host] {
        for (auto* label : host.results.fullView()->findChildren<QLabel*>()) {
            if (label->text().contains(QStringLiteral("result point(s)"))) return label;
        }
        return static_cast<QLabel*>(nullptr);
    }();
    check("summary tooltip labelled", summary != nullptr && summary->toolTip().contains(estimate));

    // The recorded feed system is saved with the file: its canonical lines and their hash.
    const auto saved = necwb::ui::measuredFiles::feedSystem(modelPath, path);
    const auto now = necwb::nec::feedChainFingerprint(host.chain);
    check("feed system saved", saved && *saved == now && !saved->lines.empty()
            && saved->lines.front().starts_with("CM NECWB "));

    // A matching part added since: the readout warns, with the tooltip; nothing else changes.
    host.setChain(Chain + "CM NECWB match feedpoint shunt-c 47pF\n");
    const auto changed = host.smith("readout").toString();
    check("warning in the readout", changed.contains(QStringLiteral(
        "feed system changed since this file was loaded: the estimate includes parts that weren't there")));
    auto* chart = host.find("smithChart");
    const auto box = chart->property("readoutDrawnRect").toRectF();
    QHelpEvent help(QEvent::ToolTip, box.center().toPoint(), chart->mapToGlobal(box.center().toPoint()));
    QApplication::sendEvent(chart, &help);
    check("tooltip points to Show at: Radio",
        chart->property("lastToolTip").toString().contains(QStringLiteral("Show at: Radio")));
    check("SWR legend tooltip warns", host.swr("measuredLegendText").toString().contains(estimate));
    check("summary tooltip warns", summary != nullptr
            && summary->toolTip().contains(QStringLiteral("Show at: Radio")));
    check("saved feed system unchanged by the edit",
        necwb::ui::measuredFiles::feedSystem(modelPath, path) == saved);
    // Reopened, the warning stands: it was saved.
    {
        QWidget other;
        necwb::ui::ResultsController again(&other);
        again.setFeedChain(host.chain);
        again.openModel(modelPath);
        check("recorded feed system reloaded",
            again.measuredState().feedAtLoad == *saved
            && necwb::ui::measuredShownAs(again.measuredState(), again.feedPlanes()).feedChanged
                == (again.feedPlanes().shown == ReferencePlane::Feedpoint));
    }
    // At the radio, no label and no warning.
    host.showAt(ReferencePlane::Radio);
    check("no warning at the radio",
        !host.smith("readout").toString().contains(QStringLiteral("feed system changed")));
    // Changing where it was measured records the feed system as it is now.
    host.show(necwb::ui::ResultView::SmithChart);
    host.action("smithMeasuredAtFeedpoint")->trigger();
    host.action("smithMeasuredAtRadio")->trigger();
    host.showAt(ReferencePlane::Feedpoint);
    check("recorded again", !host.smith("readout").toString().contains(QStringLiteral("feed system changed"))
            && host.smith("readout").toString().contains(estimate)
            && necwb::ui::measuredFiles::feedSystem(modelPath, path)
                == necwb::nec::feedChainFingerprint(host.chain));
    QSettings{}.remove(QStringLiteral("results"));
    return check.result(__FILE__, __LINE__);
}

// The readout says how far the measured sample is from At:, and "no measurement" where no
// sample stands for At:; "outside range" goes by each entry's own frequency.
auto readoutFrequencies(QApplication& application) -> int
{
    Checks check("measured readout");
    QTemporaryDir folder;
    QSettings{}.remove(QStringLiteral("results"));
    // 14.2 MHz is dropped (Γ = 1): a hole in the file.
    const auto holes = writeFile(folder, QStringLiteral("holes.s1p"),
        "# MHz S RI R 50\n13.999 0.1 0\n14.05 0.1 0\n14.105 0 0\n14.15 0.05 0\n14.2 1 0\n"
        "14.25 0.1 0\n14.3 0.1 0\n");
    const auto late = writeFile(folder, QStringLiteral("late.s1p"),
        "# MHz S RI R 50\n14.15 0.1 0\n14.2 0 0\n14.25 0.1 0\n");
    Host host(application);
    host.results.loadMeasured(holes);
    host.show(necwb::ui::ResultView::SmithChart);
    const auto readout = [&host] { return host.smith("readout").toString(); };
    host.results.setFrequency(14.1);
    check("Δ beside the sample", readout().contains(QStringLiteral("holes.s1p · measured 14.105 MHz · Δ −5 kHz"))
            && std::abs(host.smith("measuredMarkerFrequencyMHz").toDouble() - 14.105) < 1e-9);
    host.results.setFrequency(14.2);
    const auto hole = readout();
    check("no measurement in the hole", hole.contains(QStringLiteral("holes.s1p · no measurement at 14.200 MHz"))
            && std::isnan(host.smith("measuredMarkerFrequencyMHz").toDouble()));
    // Only the model's values: one SWR line.
    check("no values in the hole", hole.count(QStringLiteral("SWR ")) == 1);

    // Outside the file.
    host.results.loadMeasured(late);
    host.results.setFrequency(14.0);
    check("no measurement outside the file",
        readout().contains(QStringLiteral("late.s1p · no measurement at 14.000 MHz"))
            && std::isnan(host.smith("measuredMarkerFrequencyMHz").toDouble()));

    // Per trace: with 20 m shown, At: 14.0 is in range, the measured sample at 13.999 is not.
    host.results.loadMeasured(holes);
    host.results.setFrequency(14.0);
    auto* range = host.find<QComboBox>("smithRange");
    auto band = -1;
    for (auto index = 0; range != nullptr && index < range->count(); ++index) {
        if (range->itemText(index).contains(QStringLiteral("20 m"))) band = index;
    }
    check("20 m offered", band >= 0);
    if (band >= 0) {
        range->setCurrentIndex(band);
        Q_EMIT range->activated(band);
        application.processEvents();
    }
    const auto lines = readout().split(QLatin1Char('\n'));
    const auto line = [&lines](const QString& start) {
        for (const auto& candidate : lines) {
            if (candidate.startsWith(start)) return candidate;
        }
        return QString{};
    };
    check("model in range", line(QStringLiteral("14.000 MHz")) == QStringLiteral("14.000 MHz"));
    check("sample outside range", line(QStringLiteral("holes.s1p")) == QStringLiteral(
        "holes.s1p · measured 13.999 MHz · Δ +1 kHz · outside range"));
    QSettings{}.remove(QStringLiteral("results"));
    return check.result(__FILE__, __LINE__);
}

// Dropped samples break the trace on every plot and are counted; a sample whose impedance
// overflows is dropped, so no plot is given an infinity.
auto droppedSamples(QApplication& application) -> int
{
    Checks check("measured dropped");
    QTemporaryDir folder;
    QSettings{}.remove(QStringLiteral("results"));
    // 14.1: an ideal open; 14.15: Γ a hair from 1, whose impedance overflows.
    const auto path = writeFile(folder, QStringLiteral("gaps.s1p"),
        "# MHz S MA R 50\n13.95 0.1 0\n14.0 0.1 10\n14.05 0.2 20\n14.1 1 0\n14.15 1 1e-306\n"
        "14.2 0.1 0\n14.25 0.1 5\n");
    Host host(application);
    const auto error = host.results.loadMeasured(path);
    check("loaded", error.isEmpty());
    const auto data = host.results.measured();
    check("two dropped, one gap", data && data->droppedCount == 2 && data->points.size() == 5
            && std::ranges::count_if(data->points, &necwb::analysis::MeasuredImpedance::gapBefore) == 1);
    check("all finite", data && std::ranges::all_of(data->points, [](const auto& point) {
        return std::isfinite(point.impedance.real()) && std::isfinite(point.impedance.imag());
    }));
    check("Smith chart breaks", host.smith("measuredPointCount").toInt() == 5
            && host.smith("measuredBreakCount").toInt() == 1);
    check("SWR plot breaks", host.swr("measuredPointCount").toInt() == 3
            && host.swr("measuredBreakCount").toInt() == 1);
    check("impedance plot breaks", host.impedance("measuredBreakCount").toInt() == 1);
    const auto readout = host.smith("readout").toString();
    check("no inf or nan in the readout", !readout.contains(QStringLiteral("inf"))
            && !readout.contains(QStringLiteral("nan")));
    host.show(necwb::ui::ResultView::SmithChart);
    host.action("smithMeasuredInfo")->trigger();
    application.processEvents();
    auto* menu = dynamic_cast<necwb::ui::MeasuredMenu*>(host.find<QToolButton>("smithMeasured"));
    check("counted in Info…", menu && menu->infoPopup()
            && menu->infoPopup()->lines().join(QLatin1Char('\n')).contains(QStringLiteral("Samples: 7, 2 dropped")));
    QSettings{}.remove(QStringLiteral("results"));
    return check.result(__FILE__, __LINE__);
}

// Codex P2: samples left alone between dropped ones (14.0 and 14.2 around an ideal open at
// 14.1) are pieces of one point each, with no line: each still gets its marker, on the chart
// and in the exported image.
auto lonePieces(QApplication& application) -> int
{
    Checks check("measured lone pieces");
    QTemporaryDir folder;
    QSettings{}.remove(QStringLiteral("results"));
    const auto path = writeFile(folder, QStringLiteral("lone.s1p"),
        "# MHz S RI R 50\n14.0 0.3 0.2\n14.1 1 0\n14.2 -0.3 -0.2\n");
    Host host(application);
    check("loaded", host.results.loadMeasured(path).isEmpty());
    check("one dropped", host.results.measured() && host.results.measured()->droppedCount == 1
            && host.results.measured()->points.size() == 2);
    check("both isolated samples drawn", host.smith("loneMeasuredMarkerCount").toInt() == 2);
    auto* chart = host.find("smithChart");
    const auto positions = chart->property("loneMeasuredMarkerPositions").toList();
    check("two positions", positions.size() == 2);
    // The chart's own colour for the measured file, by theme.
    const auto measured = necwb::ui::chartTraceColor(necwb::ui::ChartTrace::Measured,
        necwb::ui::isDarkBackground(chart->palette()));
    const auto isMeasured = [&measured](QColor color) {
        return std::abs(color.red() - measured.red()) < 30
            && std::abs(color.green() - measured.green()) < 30
            && std::abs(color.blue() - measured.blue()) < 30;
    };
    QImage onScreen(chart->size(), QImage::Format_ARGB32_Premultiplied);
    {
        QPainter painter(&onScreen);
        chart->render(&painter);
    }
    for (const auto& position : positions) {
        const auto color = onScreen.pixelColor(position.toPointF().toPoint());
        check("marker on the chart", isMeasured(color));
    }
    auto* view = static_cast<necwb::ui::SmithChartView*>(chart->parentWidget());
    const auto exported = view->exportedImage().toImage();
    const auto ratio = exported.devicePixelRatio();
    check("exported with both", chart->property("loneMeasuredMarkerCount").toInt() == 2);
    for (const auto& position : positions) {
        check("marker in the export",
            isMeasured(exported.pixelColor((position.toPointF() * ratio).toPoint())));
    }

    // The dropped sample is a hole: At: on it, or nearer it than a valid sample, has no
    // measurement; At: on either valid sample is measured, with no Δ.
    const auto readout = [&host] { return host.smith("readout").toString(); };
    host.results.setFrequency(14.1);
    check("no measurement at the open", readout().contains(
        QStringLiteral("lone.s1p · no measurement at 14.100 MHz"))
            && std::isnan(host.smith("measuredMarkerFrequencyMHz").toDouble()));
    host.results.setFrequency(14.07);
    check("no measurement nearer the open", readout().contains(
        QStringLiteral("lone.s1p · no measurement at 14.070 MHz")));
    for (const auto at : {14.0, 14.2}) {
        host.results.setFrequency(at);
        const auto text = readout();
        check("measured on a valid sample", text.contains(QStringLiteral("lone.s1p · measured %1 MHz")
                    .arg(at, 0, 'f', 3))
                && !text.contains(QStringLiteral("lone.s1p · measured %1 MHz · Δ").arg(at, 0, 'f', 3))
                && std::abs(host.smith("measuredMarkerFrequencyMHz").toDouble() - at) < 1e-9);
    }
    QSettings{}.remove(QStringLiteral("results"));
    return check.result(__FILE__, __LINE__);
}

// The impedance plot's measured R and X: an entry each, drawn as their traces are (R dash-dot,
// X dotted), either one a click that shows or hides the file, in a light and a dark palette.
auto impedanceLegend(QApplication& application) -> int
{
    Checks check("measured R and X legend");
    QTemporaryDir folder;
    QSettings{}.remove(QStringLiteral("results"));
    const auto path = writeFile(folder, QStringLiteral("irl.s1p"), DipoleFile);
    const auto original = application.palette();
    for (const auto dark : {false, true}) {
        auto palette = original;
        palette.setColor(QPalette::Window, dark ? QColor(30, 30, 30) : QColor(245, 245, 245));
        palette.setColor(QPalette::Base, dark ? QColor(20, 20, 20) : Qt::white);
        palette.setColor(QPalette::Text, dark ? QColor(230, 230, 230) : Qt::black);
        palette.setColor(QPalette::WindowText, dark ? QColor(230, 230, 230) : Qt::black);
        application.setPalette(palette);
        Host host(application);
        check("loaded", host.results.loadMeasured(path).isEmpty());
        check("two entries", host.impedance("measuredLegendTexts").toStringList()
                == QStringList{QStringLiteral("irl.s1p R"), QStringLiteral("irl.s1p X")});
        const auto styles = host.impedance("measuredLegendStyles").toList();
        check("R dash-dot, X dotted", styles.size() == 2
                && styles[0].toInt() == static_cast<int>(Qt::DashDotLine)
                && styles[1].toInt() == static_cast<int>(Qt::DotLine));
        check("SWR keeps one entry",
            host.swr("measuredLegendTexts").toStringList() == QStringList{QStringLiteral("irl.s1p")});
        auto* plot = host.find("impedanceSweepPlot");
        auto rects = plot->property("measuredLegendRects").toList();
        check("two clickable entries", rects.size() == 2 && !rects[0].toRectF().isEmpty()
                && !rects[1].toRectF().isEmpty()
                && !rects[0].toRectF().intersects(rects[1].toRectF()));
        if (rects.size() != 2) continue;
        // The entries' line samples differ where the pens do: the dotted one has more gaps.
        QImage image(plot->size(), QImage::Format_ARGB32_Premultiplied);
        {
            QPainter painter(&image);
            plot->render(&painter);
        }
        const auto measured = necwb::ui::measuredTraceColor();
        const auto inked = [&](QRectF rect) {
            QString pattern;
            const auto y = static_cast<int>(rect.center().y());
            for (auto x = static_cast<int>(rect.left()) + 2; x < static_cast<int>(rect.left()) + 20; ++x) {
                const auto color = image.pixelColor(x, y);
                pattern += std::abs(color.red() - measured.red()) < 40
                        && std::abs(color.green() - measured.green()) < 40
                        && std::abs(color.blue() - measured.blue()) < 40
                    ? QLatin1Char('#') : QLatin1Char('.');
            }
            return pattern;
        };
        const auto rPattern = inked(rects[0].toRectF());
        const auto xPattern = inked(rects[1].toRectF());
        check("both samples drawn", rPattern.contains(QLatin1Char('#'))
                && xPattern.contains(QLatin1Char('#')));
        check("samples look different", rPattern != xPattern);
        // Text readable against the background.
        check("legend text uses the palette",
            plot->palette().color(QPalette::Text) == palette.color(QPalette::Text));
        QTest::mouseClick(plot, Qt::LeftButton, {}, rects[1].toRectF().center().toPoint());
        application.processEvents();
        check("X entry hides", !host.results.measuredState().shown
                && host.impedance("measuredLegendTexts").toStringList()
                    == QStringList{QStringLiteral("irl.s1p R (hidden)"),
                        QStringLiteral("irl.s1p X (hidden)")});
        rects = plot->property("measuredLegendRects").toList();
        if (rects.size() == 2) {
            QTest::mouseClick(plot, Qt::LeftButton, {}, rects[0].toRectF().center().toPoint());
            application.processEvents();
        }
        check("R entry shows", host.results.measuredState().shown
                && host.smith("measuredPointCount").toInt() == 7);
        host.results.removeMeasured();
        application.processEvents();
    }
    application.setPalette(original);
    QSettings{}.remove(QStringLiteral("results"));
    return check.result(__FILE__, __LINE__);
}

// "Measured at" the same now and after reopening, whatever the order of load, replace and
// remove: the regression where removing a file and loading another kept "at the radio" for this
// session while the next one opened "at the antenna".
auto measuredAtPersistence(QApplication& application) -> int
{
    Checks check("measured at persistence");
    QTemporaryDir folder;
    QSettings{}.remove(QStringLiteral("results"));
    const auto first = writeFile(folder, QStringLiteral("first.s1p"), DipoleFile);
    const auto second = writeFile(folder, QStringLiteral("second.s1p"), OtherFile);
    const auto modelPath = folder.filePath(QStringLiteral("persist.nec"));
    const auto reopened = [&] {
        QWidget other;
        necwb::ui::ResultsController again(&other);
        again.openModel(modelPath);
        return std::pair{again.measured() ? again.measured()->path : QString{},
            again.feedPlanes().measuredAt};
    };
    Host host(application);
    host.results.openModel(modelPath);
    host.results.setResults(necwb::ui::ResultData::make(sampleResult()), QStringLiteral("measured"), {});
    host.setChain(Chain);
    host.show(necwb::ui::ResultView::SmithChart);

    // Load, measured at the radio, remove, load another: at the antenna now and next time.
    host.results.loadMeasured(first);
    host.action("smithMeasuredAtRadio")->trigger();
    application.processEvents();
    check("radio saved", necwb::ui::measuredFiles::measuredAtRadio(modelPath));
    host.action("smithRemoveMeasured")->trigger();
    application.processEvents();
    check("antenna after remove", host.results.feedPlanes().measuredAt == ReferencePlane::Feedpoint
            && host.action("smithMeasuredAtFeedpoint")->isChecked());
    host.results.loadMeasured(second);
    application.processEvents();
    const auto [afterRemove, atAfterRemove] = reopened();
    check("the same after reopening", afterRemove == second && atAfterRemove == ReferencePlane::Feedpoint
            && host.results.feedPlanes().measuredAt == ReferencePlane::Feedpoint);

    // Measured at the radio, then another file in its place: at the radio now and next time.
    host.action("smithMeasuredAtRadio")->trigger();
    application.processEvents();
    host.results.loadMeasured(first);
    application.processEvents();
    const auto [replaced, atReplaced] = reopened();
    check("replace keeps it, saved", replaced == first && atReplaced == ReferencePlane::Radio
            && host.results.feedPlanes().measuredAt == ReferencePlane::Radio
            && necwb::ui::measuredFiles::feedSystem(modelPath, first).has_value());
    // Removed: nothing next time, at the antenna.
    host.results.removeMeasured();
    const auto [gone, atGone] = reopened();
    check("remove forgets it", gone.isEmpty() && atGone == ReferencePlane::Feedpoint
            && !necwb::ui::measuredFiles::feedSystem(modelPath, first));
    QSettings{}.remove(QStringLiteral("results"));
    return check.result(__FILE__, __LINE__);
}

// ↑/↓ on the Feed page: past the end of a place to the next one, one commit (one Undo step) a
// press, disabled only at the very ends, with the new tooltips.
auto stepsAcrossPlaces(QApplication& application) -> int
{
    Checks check("feed steps");
    QTextDocument deck;
    necwb::ui::FeedChainEditor editor(&deck);
    editor.setLengthUnit(necwb::model::LengthUnit::Foot);
    std::string deckText = "CM steps\nCM NECWB match feedpoint series-l 1uH\n"
                           "CM NECWB match radio transformer 2:1\nCE\nEN\n";
    necwb::model::ModelSetup setup;
    const auto reread = [&] {
        setup.feedChain = necwb::nec::readFeedChain(necwb::nec::NecParser{}.parse(deckText)).chain;
    };
    reread();
    std::vector<std::string> history{deckText};
    auto commits = 0;
    editor.setCommitCallback([&](std::optional<necwb::model::FeedChain> written) {
        ++commits;
        deckText = necwb::nec::withFeedChain(deckText, written);
        history.push_back(deckText);
        reread();
        editor.setData(setup);
    });
    editor.setData(setup);
    editor.resize(420, 640);
    editor.show();
    application.processEvents();
    auto* list = editor.findChild<QListWidget*>(QStringLiteral("matchList"));
    auto* up = editor.findChild<QToolButton*>(QStringLiteral("matchUp"));
    auto* down = editor.findChild<QToolButton*>(QStringLiteral("matchDown"));
    if (list == nullptr || up == nullptr || down == nullptr) return NECWB_SMOKE_FAILURE("feed step controls");
    check("tooltips", up->toolTip() == QStringLiteral(
            "Move toward the antenna (set At to place it anywhere along the line)")
        && down->toolTip() == QStringLiteral("Move toward the radio (set At to place it anywhere along the line)"));
    const auto select = [list, &application](const QString& label) {
        for (auto row = 0; row < list->count(); ++row) {
            if (list->item(row)->text().startsWith(label + QLatin1Char(' '))) {
                list->setCurrentRow(row);
                application.processEvents();
                return true;
            }
        }
        return false;
    };
    const auto has = [&deckText](const char* text) { return deckText.find(text) != std::string::npos; };

    // No line: the transformer alone at the radio goes to the feedpoint, last there.
    check("select T2", select(QStringLiteral("T2")));
    check("↑ enabled alone at the radio", up->isEnabled() && !down->isEnabled());
    up->click();
    application.processEvents();
    check("to the feedpoint, last, one commit", commits == 1
            && has("CM NECWB match feedpoint series-l 1uH\nCM NECWB match feedpoint transformer 2:1\n"));
    check("still selected, ↓ back", list->currentItem() && list->currentItem()->text().startsWith(QStringLiteral("T2 "))
            && up->isEnabled() && down->isEnabled());
    up->click();
    application.processEvents();
    check("swapped at the feedpoint", commits == 2
            && has("CM NECWB match feedpoint transformer 2:1\nCM NECWB match feedpoint series-l 1uH\n"));
    check("↑ disabled first of all", !up->isEnabled() && down->isEnabled());
    // Undo, step by step: each press is one commit, so the deck goes back one press at a time.
    check("one Undo step a press", history.size() == 3 && history[0] != history[1] && history[1] != history[2]);
    down->click();
    down->click();
    application.processEvents();
    check("↓ back to the radio, first there", commits == 4 && has("CM NECWB match radio transformer 2:1\n")
            && !down->isEnabled() && up->isEnabled());

    // With a line and a part along it: from the radio to that distance, last there.
    deckText = "CM steps\nCM NECWB feed line RG-213 length=66ft\nCM NECWB match 25ft shunt-c 100pF\n"
               "CM NECWB match radio shunt-l 1uH\nCE\nEN\n";
    reread();
    editor.setData(setup);
    application.processEvents();
    check("select L2", select(QStringLiteral("L2")));
    up->click();
    application.processEvents();
    check("onto the line at 25 ft, last", commits == 5 && has("CM NECWB match 25ft shunt-l 1uH\n")
            && has("CM NECWB match 25ft shunt-c 100pF\nCM NECWB match 25ft shunt-l 1uH\n"));
    auto* distance = editor.findChild<QDoubleSpinBox*>(QStringLiteral("matchDistance"));
    check("At follows", distance != nullptr && std::abs(distance->value() - 25.0) < 1e-6);
    return check.result(__FILE__, __LINE__);
}

// The selected-frequency caption on the sweep plots: inside the plot area, clear of the tick
// labels and axis titles outside it and of the legend above it, small or large, the cursor at
// either end or in the middle.
auto selectedCaption(QApplication& application) -> int
{
    Checks check("selected caption");
    for (const auto& size : {QSize(380, 520), QSize(700, 600), QSize(1500, 1000)}) {
        necwb::ui::SweepPlotsView view;
        view.resize(size);
        view.setResults(necwb::ui::ResultData::make(sampleResult()), QStringLiteral("caption"));
        view.show();
        application.processEvents();
        for (const auto frequency : {14.0, 14.1, 14.2}) {
            view.setSelectedFrequency(frequency);
            for (const auto* name : {"swrSweepPlot", "impedanceSweepPlot"}) {
                auto* plot = view.findChild<QWidget*>(QString::fromLatin1(name));
                if (plot == nullptr) return NECWB_SMOKE_FAILURE("sweep plots");
                paint(*plot);
                const auto box = plot->property("selectedCaptionRect").toRectF();
                const auto left = plot->property("plotLeftMargin").toDouble();
                const auto right = plot->width() - plot->property("plotRightMargin").toDouble();
                const auto legend = plot->property("legendRect").toRectF();
                const auto clear = box.isEmpty()
                    || (box.left() >= left && box.right() <= right && !box.intersects(legend)
                        && box.top() > legend.bottom());
                if (!clear) {
                    qWarning() << "caption" << size << frequency << name << box << left << right << legend;
                }
                check("clear of the axes and the legend", clear);
                // Wide enough for it, it is drawn.
                if (plot->width() > 400) check("drawn", !box.isEmpty());
            }
        }
    }
    return check.result(__FILE__, __LINE__);
}

}

auto measuredSteps() -> std::vector<SmokeStep>
{
    return {
        {"one measurement shared by every plot", &sharedMeasurement},
        {"File menu and Compare with run", &fileMenuAndRename},
        {"Info…", &measurementInfo},
        {"estimate label and changed feed system", &estimateAndWarning},
        {"readout Δf and no measurement", &readoutFrequencies},
        {"dropped samples break traces", &droppedSamples},
        {"lone samples between dropped ones drawn", &lonePieces},
        {"measured R and X legend entries", &impedanceLegend},
        {"measured at kept across reopening", &measuredAtPersistence},
        {"Feed page ↑/↓ across places", &stepsAcrossPlaces},
        {"selected-frequency caption placement", &selectedCaption},
    };
}
