// The feed group: the polish of the feed system's presentation before alpha.7. Spin boxes that
// step (on the Windows styles too) by sensible amounts; the Smith chart's readout, legend, ANT and
// RADIO words and hint kept clear of the markers and the paths; path tooltips; hover both ways
// between the chart, its strip and the Feed page; the plain "Show at" and "Measured at" words;
// the results summary at both ends of the feed system; the part colours; the Parts toggle.
#include "PlotSmokeSupport.h"

#include "nec/FeedChainComment.h"
#include "ui/ElidedLabel.h"
#include "ui/WorkspaceDensity.h"
#include "ui/analysis/FeedPartStyle.h"
#include "ui/analysis/MeasuredData.h"
#include "ui/analysis/NetworkStrip.h"
#include "ui/analysis/SmithChartWidget.h"
#include "ui/setup/FeedChainEditor.h"

#include <QHelpEvent>
#include <QProxyStyle>
#include <QRegularExpression>
#include <QStyleFactory>
#include <QStyleOptionSpinBox>
#include <QToolTip>

namespace {

using necwb::model::FeedSelection;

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

// A spin box whose style option the test can read.
class Spin final : public QDoubleSpinBox {
public:
    using QDoubleSpinBox::QDoubleSpinBox;
    [[nodiscard]] auto option() const -> QStyleOptionSpinBox
    {
        QStyleOptionSpinBox option;
        initStyleOption(&option);
        return option;
    }
};

// Fusion with the Windows 11 style's spin box layout: Up and Down side by side at the right,
// each the full height, so the failure on Windows shows on any platform.
class SideBySideSpinStyle final : public QProxyStyle {
public:
    SideBySideSpinStyle() : QProxyStyle(QStyleFactory::create(QStringLiteral("Fusion"))) {}

    auto subControlRect(ComplexControl control, const QStyleOptionComplex* option,
        SubControl sub, const QWidget* widget) const -> QRect override
    {
        const auto* spin = qstyleoption_cast<const QStyleOptionSpinBox*>(option);
        if (control != CC_SpinBox || spin == nullptr)
            return QProxyStyle::subControlRect(control, option, sub, widget);
        const auto frame = spin->frame ? 1 : 0;
        const QSize button(16, std::max(8, spin->rect.height() - frame));
        const auto x = spin->rect.x() + spin->rect.width() - frame - 2 * button.width();
        const auto y = spin->rect.y() + frame;
        QRect rect;
        switch (sub) {
        case SC_SpinBoxUp: rect = QRect(QPoint(x, y), button); break;
        case SC_SpinBoxDown: rect = QRect(QPoint(x + button.width(), y), button); break;
        case SC_SpinBoxEditField: rect = QRect(frame, frame, x - frame, spin->rect.height() - 2 * frame); break;
        case SC_SpinBoxFrame: rect = spin->rect; break;
        default: break;
        }
        return visualRect(spin->direction, spin->rect, rect);
    }
};

// Arrow clicks, the Up and Down keys and where the arrows are, under the application style
// sheet, for every spin box style there is here: Fusion, Windows, a stand-in for Windows 11's
// layout, and windows11 and windowsvista where this Qt has them (on Windows). The edit field must
// leave both arrows free, or it takes their clicks: under the old style sheet's padding the
// Windows 11 style's Up arrow did nothing (#2).
auto spinBoxSteps(QApplication& application) -> int
{
    Checks check("feed spin boxes");
    const auto sheet = qApp->styleSheet();
    qApp->setStyleSheet(necwb::ui::workspaceStyleSheet(necwb::ui::WorkspaceDensity::Compact));
    const auto restore = qScopeGuard([&] { qApp->setStyleSheet(sheet); });
    std::vector<std::pair<QString, std::unique_ptr<QStyle>>> styles;
    styles.emplace_back(QStringLiteral("side by side"), std::make_unique<SideBySideSpinStyle>());
    const auto keys = QStyleFactory::keys();
    for (const auto* name : {"Fusion", "Windows", "windows11", "windowsvista"}) {
        const auto key = QString::fromLatin1(name);
        if (!keys.contains(key, Qt::CaseInsensitive)) {
            std::fprintf(stderr, "feed spin boxes: no %s style here, skipped\n", name);
            continue;
        }
        styles.emplace_back(key, std::unique_ptr<QStyle>(QStyleFactory::create(key)));
    }
    for (auto& [name, style] : styles) {
        Spin box;
        box.setStyle(style.get());
        box.setRange(0.0, 1000.0);
        box.setDecimals(3);
        box.setSingleStep(0.01);
        box.setValue(0.732);
        box.resize(140, 26);
        box.show();
        application.processEvents();
        const auto option = box.option();
        const auto up = box.style()->subControlRect(QStyle::CC_SpinBox, &option, QStyle::SC_SpinBoxUp, &box);
        const auto down = box.style()->subControlRect(QStyle::CC_SpinBox, &option, QStyle::SC_SpinBoxDown, &box);
        auto* field = box.findChild<QLineEdit*>();
        const auto free = field != nullptr && !up.isEmpty() && !down.isEmpty()
            && !field->geometry().intersects(up) && !field->geometry().intersects(down);
        // To whatever is under the point, as a real click goes: the edit field, where it covers
        // an arrow, takes it.
        const auto click = [&box](QPoint at) {
            auto* target = box.childAt(at);
            if (target == nullptr) target = &box;
            QTest::mouseClick(target, Qt::LeftButton, {}, target->mapFrom(&box, at));
        };
        click(up.center());
        const auto stepsUp = std::abs(box.value() - 0.742) < 1e-9;
        click(down.center());
        const auto stepsDown = std::abs(box.value() - 0.732) < 1e-9;
        box.setFocus();
        QTest::keyClick(&box, Qt::Key_Up);
        const auto keyUp = std::abs(box.value() - 0.742) < 1e-9;
        QTest::keyClick(&box, Qt::Key_Down);
        const auto keyDown = std::abs(box.value() - 0.732) < 1e-9;
        if (!free || !stepsUp || !stepsDown || !keyUp || !keyDown) {
            std::fprintf(stderr, "feed spin boxes %s: arrows free %d, up %d, down %d, key up %d, "
                                 "key down %d (value %g)\n",
                qUtf8Printable(name), free, stepsUp, stepsDown, keyUp, keyDown, box.value());
            check("arrows and keys", false);
        }
        box.setStyle(nullptr);
    }

    // The Feed page's lengths and distances step by 0.01 m (0.1 ft), values by a tenth of their
    // size; a 0.732 m stub is 0.742 m after one Up, not 1.732 m (#3).
    const std::string deckText = "CM steps\n"
                                 "CM NECWB feed line RG-213 length=0.732m\n"
                                 "CM NECWB match 0.5m short-stub RG-213 length=0.732m\n"
                                 "CM NECWB match radio shunt-c 120pF q=200\n"
                                 "CE\nEN\n";
    QTextDocument deck;
    necwb::ui::FeedChainEditor editor(&deck);
    necwb::model::ModelSetup setup;
    setup.feedChain = necwb::nec::readFeedChain(necwb::nec::NecParser{}.parse(deckText)).chain;
    editor.setData(setup);
    editor.show();
    application.processEvents();
    auto* length = editor.findChild<QDoubleSpinBox*>(QStringLiteral("feedLineLength"));
    auto* distance = editor.findChild<QDoubleSpinBox*>(QStringLiteral("matchDistance"));
    auto* stubLength = editor.findChild<QDoubleSpinBox*>(QStringLiteral("matchLength"));
    auto* value = editor.findChild<QDoubleSpinBox*>(QStringLiteral("matchValue"));
    auto* q = editor.findChild<QDoubleSpinBox*>(QStringLiteral("matchQ"));
    if (length == nullptr || distance == nullptr || stubLength == nullptr || value == nullptr || q == nullptr || !setup.feedChain)
        return NECWB_SMOKE_FAILURE("feed spin box fields");
    const auto stepped = [](QDoubleSpinBox* box, double expected) {
        const auto before = box->value();
        box->stepBy(1);
        const auto after = box->value();
        box->stepBy(-1);
        if (std::abs(after - expected) > 1e-9) {
            std::fprintf(stderr, "feed spin boxes %s: %g stepped to %g, not %g\n",
                qUtf8Printable(box->objectName()), before, after, expected);
            return false;
        }
        return std::abs(box->value() - before) < 1e-9;
    };
    check("line length by 0.01 m", stepped(length, 0.742));
    editor.select(FeedSelection::part(setup.feedChain->match[0].id));
    application.processEvents();
    check("distance by 0.01 m", stepped(distance, 0.51));
    check("stub length by 0.01 m", stepped(stubLength, 0.742));
    editor.select(FeedSelection::part(setup.feedChain->match[1].id));
    application.processEvents();
    check("capacitor by a tenth", stepped(value, 130.0));
    check("Q by a tenth", stepped(q, 210.0));
    editor.setLengthUnit(necwb::model::LengthUnit::Foot);
    editor.select(FeedSelection::part(setup.feedChain->match[0].id));
    application.processEvents();
    check("feet by 0.1 ft", length->singleStep() == 0.1 && distance->singleStep() == 0.1
            && stubLength->singleStep() == 0.1);
    return check.result(__FILE__, __LINE__);
}

// A results controller in a host of a given width, the Smith chart shown, the sample result at
// 14.1 MHz (50 Ω), and the Feed page wired to it as the main window wires them.
struct FeedHost {
    explicit FeedHost(QApplication& application, int width, const std::string& deckText,
        bool withColumn = true)
        : application(application)
    {
        auto* layout = new QHBoxLayout(&host);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->addWidget(results.fullView(), 1);
        if (withColumn) layout->addWidget(results.column());
        host.resize(width, 700);
        host.show();
        results.setResults(necwb::ui::ResultData::make(sampleResult()), QStringLiteral("feed"), {});
        results.setFrequency(14.1);
        results.showView(necwb::ui::ResultView::SmithChart);
        setup.feedChain = necwb::nec::readFeedChain(necwb::nec::NecParser{}.parse(deckText)).chain;
        editor.setLengthUnit(necwb::model::LengthUnit::Foot);
        editor.setPreviewCallback([this](std::optional<necwb::model::FeedChain> shown) {
            results.previewFeedChain(std::move(shown));
        });
        editor.setCommitCallback([this](std::optional<necwb::model::FeedChain>) { ++commits; });
        editor.setSelectionCallback([this](FeedSelection selection) { results.setFeedSelection(selection); });
        results.setFeedSelectedCallback([this](FeedSelection selection) { editor.select(selection); });
        editor.setHoverCallback([this](FeedSelection hovered) { results.setFeedHighlight(hovered); });
        results.setFeedHoveredCallback([this](FeedSelection hovered) { editor.setHighlighted(hovered); });
        editor.setData(setup);
        results.setFeedChain(setup.feedChain);
        editor.show();
        application.processEvents();
        chart = results.fullView()->findChild<QWidget*>(QStringLiteral("smithChart"));
        strip = results.fullView()->findChild<QWidget*>(QStringLiteral("smithNetworkStrip"));
        plane = results.fullView()->findChild<QComboBox*>(QStringLiteral("smithPlane"));
    }

    [[nodiscard]] auto ready() const -> bool { return chart && strip && plane && setup.feedChain; }
    auto property(const char* name) -> QVariant
    {
        paint(*chart);
        return chart->property(name);
    }
    void showAt(int index)
    {
        plane->setCurrentIndex(index);
        Q_EMIT plane->activated(index);
        application.processEvents();
    }
    [[nodiscard]] auto chips() const -> QList<QAbstractButton*>
    {
        auto found = strip->findChildren<QAbstractButton*>(QStringLiteral("smithNetworkChip"));
        found.removeIf([](QAbstractButton* chip) { return chip->isHidden(); });
        std::ranges::sort(found, {}, [](QAbstractButton* chip) { return chip->x(); });
        return found;
    }

    QApplication& application;
    QWidget host;
    necwb::ui::ResultsController results{&host};
    QTextDocument deck;
    necwb::ui::FeedChainEditor editor{&deck};
    necwb::model::ModelSetup setup;
    int commits{};
    QWidget* chart{};
    QWidget* strip{};
    QComboBox* plane{};
};

const std::string ExampleDeck = "CM example\n"
                                "CM NECWB feed line RG-213 length=66ft\n"
                                "CM NECWB match feedpoint series-l 1.2uH q=200\n"
                                "CM NECWB match feedpoint balun 4:1 loss=0.2dB\n"
                                "CM NECWB match 10ft open-stub RG-213 length=2.4ft\n"
                                "CM NECWB match 25ft shunt-c 120pF\n"
                                "CM NECWB match radio transformer 2:1\n"
                                "CE\nEN\n";

// The markers the readout and the legend must keep clear of, as the chart reports them.
auto markers(FeedHost& feed) -> std::vector<QPointF>
{
    std::vector<QPointF> found;
    for (const auto* name : {"antMarker", "radioMarker", "selectedMarkerPosition", "valueHandle"}) {
        const auto at = feed.property(name);
        if (at.isValid() && !at.isNull()) found.push_back(at.toPointF());
    }
    for (const auto& at : feed.property("endLabelPositions").toList()) found.push_back(at.toPointF());
    return found;
}

// #45: the readout has its own room, inside the chart widget, clear of the chart's area, so it
// covers no marker and no path, and no line of it is cut, at 430 px and wide, light and dark,
// with a part selected and a measured file. #8: the legend names the swept curve at the end shown
// and the feed system at At:, and the measured file; it follows Show at and the frequency, and
// sits clear of the readout and the markers.
auto readoutAndLegend(QApplication& application) -> int
{
    Checks check("feed readout and legend");
    QTemporaryDir folder;
    const auto measuredPath = folder.filePath(QStringLiteral("radio.s1p"));
    {
        QFile file(measuredPath);
        if (file.open(QIODevice::WriteOnly | QIODevice::Text))
            file.write("# MHz S RI R 50\n13.9 0.1 0\n14.0 0 0.05\n14.1 0.1 0\n14.2 0.05 0.05\n");
    }
    for (const auto width : {430, 1100}) {
        FeedHost feed(application, width, ExampleDeck, width > 600);
        if (!feed.ready()) return NECWB_SMOKE_FAILURE("feed readout host");
        feed.results.loadMeasured(measuredPath);
        feed.editor.select(FeedSelection::part(feed.setup.feedChain->match[3].id));
        feed.results.setFeedSelection(FeedSelection::part(feed.setup.feedChain->match[3].id));
        application.processEvents();
        for (const auto dark : {false, true}) {
            const auto light = feed.chart->palette();
            if (dark) {
                QPalette shade = light;
                shade.setColor(QPalette::Base, QColor(42, 42, 42));
                shade.setColor(QPalette::Text, QColor(230, 230, 230));
                feed.chart->setPalette(shade);
                application.processEvents();
            }
            for (const auto at : {0, 1}) {
                feed.showAt(at);
                const auto widget = QRectF(feed.chart->rect());
                const auto readout = feed.property("readoutDrawnRect").toRectF();
                const auto room = feed.property("readoutRect").toRectF();
                const auto plot = feed.property("plotRect").toRectF();
                const auto inside = !readout.isEmpty() && widget.contains(readout) && room.contains(readout)
                    && !readout.intersects(plot);
                // Every line drawn whole: none wider than the box.
                auto whole = true;
                for (const auto& line : feed.property("readoutLineWidths").toList())
                    whole = whole && line.toDouble() <= readout.width() + 0.5;
                const auto clear = std::ranges::none_of(markers(feed),
                    [&](const QPointF& point) { return readout.adjusted(-4, -4, 4, 4).contains(point); });
                // Every path piece inside the chart's area, none under the readout.
                auto pathsClear = true;
                for (const auto& point : feed.property("pathStarts").toList())
                    pathsClear = pathsClear && (!point.isValid() || plot.contains(point.toPointF()));
                for (const auto& point : feed.property("pathEnds").toList())
                    pathsClear = pathsClear && (!point.isValid() || plot.contains(point.toPointF()));
                // NECWB_SMOKE_SHOTS=<folder> keeps a picture of each, to look at.
                if (const auto shots = qEnvironmentVariable("NECWB_SMOKE_SHOTS"); !shots.isEmpty()) {
                    feed.results.fullView()->grab().save(QDir(shots).filePath(
                        QStringLiteral("smith-%1-%2-%3.png").arg(width).arg(dark ? "dark" : "light")
                            .arg(at == 1 ? "radio" : "antenna")));
                }
                const auto lines = feed.property("legendLines").toStringList();
                const auto legend = feed.property("legendRect").toRectF();
                const auto sweep = at == 1 ? QStringLiteral("whole sweep at radio") : QStringLiteral("whole sweep at antenna");
                const auto named = lines.contains(sweep) && lines.contains(QStringLiteral("feed system at 14.100 MHz"))
                    && lines.contains(QStringLiteral("radio.s1p"));
                const auto legendClear = !legend.isEmpty() && plot.contains(legend) && !legend.intersects(readout)
                    && std::ranges::none_of(markers(feed),
                        [&](const QPointF& point) { return legend.contains(point); });
                if (!inside || !whole || !clear || !pathsClear || !named || !legendClear) {
                    std::fprintf(stderr, "feed readout at %d px, %s, show at %d: inside %d whole %d "
                                         "clear %d paths %d legend named %d clear %d\n",
                        width, dark ? "dark" : "light", at, inside, whole, clear, pathsClear, named,
                        legendClear);
                    qWarning() << readout << room << plot << widget << legend << lines;
                    check("readout and legend", false);
                }
            }
            if (dark) feed.chart->setPalette(light);
        }
        // Another frequency: the legend follows.
        feed.results.setFrequency(14.2);
        application.processEvents();
        check("legend follows the frequency",
            feed.property("legendLines").toStringList().contains(QStringLiteral("feed system at 14.200 MHz")));
        // The readout's room stays put whatever it shows: a part selected or not, hovering.
        feed.showAt(0);
        const auto room = feed.property("plotRect").toRectF();
        feed.results.setFeedSelection({});
        application.processEvents();
        check("chart still on selection", feed.property("plotRect").toRectF() == room);
        QTest::mouseMove(feed.chart, feed.property("pointPositions").toList().value(0).toPointF().toPoint());
        application.processEvents();
        check("chart still on hover", feed.property("plotRect").toRectF() == room);
        feed.results.removeMeasured();
    }
    return check.result(__FILE__, __LINE__);
}

// #46: where the path ends where it starts (a matched L network back to 50 Ω), or nearly, ANT and
// RADIO go on opposite sides of the point and never meet, on the chart and in the exported image.
auto coincidentEnds(QApplication& application) -> int
{
    Checks check("feed coincident ends");
    // A 1:1 transformer at 50 Ω: no move at all.
    for (const auto* deckText : {"CM ends\nCM NECWB match feedpoint transformer 1:1\nCE\nEN\n",
             "CM ends\nCM NECWB match feedpoint series-l 0.001uH\nCE\nEN\n"}) {
        for (const auto width : {430, 1100}) {
            FeedHost feed(application, width, deckText, false);
            if (!feed.ready()) return NECWB_SMOKE_FAILURE("feed coincident host");
            for (const auto at : {0, 1}) {
                feed.showAt(at);
                const auto ant = feed.property("antLabelRect").toRectF();
                const auto radio = feed.property("radioLabelRect").toRectF();
                const auto antAt = feed.property("antMarker").toPointF();
                const auto radioAt = feed.property("radioMarker").toPointF();
                const auto plot = feed.property("plotRect").toRectF();
                const auto apart = !ant.isEmpty() && !radio.isEmpty() && !ant.intersects(radio)
                    && plot.contains(ant) && plot.contains(radio)
                    && QLineF(antAt, radioAt).length() < 16.0
                    // Opposite sides of the point.
                    && (ant.center().x() - antAt.x()) * (radio.center().x() - radioAt.x()) < 0.0;
                if (!apart) qWarning() << "coincident" << width << at << ant << radio << antAt << radioAt;
                check("apart on the chart", apart);
                auto* view = static_cast<necwb::ui::SmithChartView*>(feed.chart->parentWidget());
                (void)view->exportedImage();
                const auto exportedAnt = feed.chart->property("antLabelRect").toRectF();
                const auto exportedRadio = feed.chart->property("radioLabelRect").toRectF();
                check("apart in the image", !exportedAnt.isEmpty() && !exportedAnt.intersects(exportedRadio));
            }
        }
    }
    return check.result(__FILE__, __LINE__);
}

// #9: a tooltip on each piece of the path names it and its direction; a hint the first time a path
// is drawn, inside the chart clear of the readout and the markers, closed for good with ×.
auto pathTipsAndHint(QApplication& application) -> int
{
    Checks check("feed path tips and hint");
    QSettings{}.remove(QStringLiteral("results/smithPathHintShown"));
    {
        FeedHost feed(application, 900, ExampleDeck, false);
        if (!feed.ready()) return NECWB_SMOKE_FAILURE("feed tips host");
        const auto labels = feed.property("pathLabels").toStringList();
        const auto spots = feed.property("pathLabelPositions").toList();
        const auto tipAt = [&](QPointF at) {
            QHelpEvent help(QEvent::ToolTip, at.toPoint(), feed.chart->mapToGlobal(at.toPoint()));
            QApplication::sendEvent(feed.chart, &help);
            QToolTip::hideText();
            return feed.chart->property("lastToolTip").toString();
        };
        const auto stub = static_cast<int>(labels.indexOf(QStringLiteral("OS3")));
        const auto balun = static_cast<int>(labels.indexOf(QStringLiteral("B2")));
        const auto stubTip = stub >= 0 ? tipAt(spots.value(stub).toPointF()) : QString{};
        const auto balunTip = balun >= 0 ? tipAt(spots.value(balun).toPointF()) : QString{};
        check("stub tip", stubTip.startsWith(QStringLiteral("OS3 Open stub"))
                && stubTip.contains(QStringLiteral("at 10 ft")) && stubTip.contains(QStringLiteral("antenna → radio")));
        check("balun tip", balunTip.startsWith(QStringLiteral("B2 Balun 4:1"))
                && balunTip.contains(QStringLiteral("0.2 dB")));
        // A slice of the main line: its middle.
        auto sliceTip = QString{};
        const auto middles = feed.property("pathMiddles").toList();
        for (qsizetype index = 0; index < labels.size(); ++index) {
            if (!labels[index].isEmpty() || !middles.value(index).isValid()) continue;
            // Where no part's label covers it.
            sliceTip = tipAt(middles[index].toPointF());
            if (sliceTip.startsWith(QStringLiteral("Feed line"))) break;
        }
        static const QRegularExpression slice(
            QStringLiteral("^Feed line RG-213, [0-9.]+–[0-9.]+ ft from the antenna \\(antenna → radio\\)$"));
        check("slice tip", slice.match(sliceTip).hasMatch());
        if (!slice.match(sliceTip).hasMatch())
            qWarning() << "tips" << stubTip << balunTip << sliceTip;

        // The hint: shown, inside the chart, clear of the readout and the markers.
        const auto hint = feed.chart->findChild<QWidget*>(QStringLiteral("smithHint"));
        paint(*feed.chart);
        const auto box = QRectF(hint != nullptr ? hint->geometry() : QRect{});
        const auto readout = feed.property("readoutDrawnRect").toRectF();
        const auto shown = hint != nullptr && hint->isVisible()
            && QRectF(feed.chart->rect()).contains(box) && !box.intersects(readout)
            && std::ranges::none_of(markers(feed), [&](const QPointF& at) { return box.contains(at); })
            && hint->findChild<QLabel*>()->text().startsWith(QStringLiteral("The path shows how your feed system"));
        check("hint shown, clear", shown);
        // Not in the exported image.
        auto* view = static_cast<necwb::ui::SmithChartView*>(feed.chart->parentWidget());
        (void)view->exportedImage();
        check("hint kept after export", hint != nullptr && hint->isVisible());
        auto* close = hint != nullptr ? hint->findChild<QToolButton*>(QStringLiteral("smithHintClose")) : nullptr;
        if (close != nullptr) close->click();
        application.processEvents();
        check("hint closed", hint != nullptr && !hint->isVisible());
    }
    {
        // Once: another chart, another session, no hint.
        FeedHost feed(application, 900, ExampleDeck, false);
        const auto hint = feed.chart != nullptr ? feed.chart->findChild<QWidget*>(QStringLiteral("smithHint")) : nullptr;
        check("hint once", hint == nullptr || !hint->isVisible());
    }
    return check.result(__FILE__, __LINE__);
}

// #10: hovering a piece of the path lights its chip and its row; hovering a chip or a row lights
// its path, and the other two; hover selects nothing and writes nothing.
auto hoverBothWays(QApplication& application) -> int
{
    Checks check("feed hover both ways");
    FeedHost feed(application, 1100, ExampleDeck, false);
    if (!feed.ready()) return NECWB_SMOKE_FAILURE("feed hover host");
    auto* list = feed.editor.findChild<QListWidget*>(QStringLiteral("matchList"));
    if (list == nullptr) return NECWB_SMOKE_FAILURE("feed hover list");
    auto* strip = static_cast<necwb::ui::NetworkStrip*>(feed.strip);
    const auto labels = feed.property("pathLabels").toStringList();
    const auto c4 = static_cast<int>(labels.indexOf(QStringLiteral("C4")));
    const auto c4Id = feed.setup.feedChain->match[3].id;
    const auto rowLit = [&](const QString& label) {
        for (auto row = 0; row < list->count(); ++row) {
            const auto lit = list->item(row)->data(Qt::UserRole + 2).toBool();
            if (list->item(row)->text().startsWith(label + QLatin1Char(' ')) != lit) return false;
        }
        return true;
    };
    const auto noneLit = [&] {
        for (auto row = 0; row < list->count(); ++row) {
            if (list->item(row)->data(Qt::UserRole + 2).toBool()) return false;
        }
        return true;
    };
    const auto deckBefore = feed.deck.isModified();
    const auto selectionBefore = feed.editor.selection();

    // On the chart: over C4's label.
    QTest::mouseMove(feed.chart, feed.property("pathLabelPositions").toList().value(c4).toPointF().toPoint());
    application.processEvents();
    check("chart lights the chip", strip->highlighted() == FeedSelection::part(c4Id));
    check("chart lights the row", rowLit(QStringLiteral("C4")));
    QEvent leave(QEvent::Leave);
    QApplication::sendEvent(feed.chart, &leave);
    application.processEvents();
    check("chart leaves", strip->highlighted().kind == FeedSelection::Kind::None && noneLit());

    // On a chip.
    const auto chips = feed.chips();
    auto* chip = chips.value(3);
    if (chip == nullptr) return NECWB_SMOKE_FAILURE("feed hover chip");
    QEnterEvent enter(QPointF(4, 4), QPointF(4, 4), chip->mapToGlobal(QPointF(4, 4)));
    QApplication::sendEvent(chip, &enter);
    application.processEvents();
    check("chip lights the path", feed.property("pathHighlightedParts").toList() == QVariantList{c4});
    check("chip lights the row", rowLit(QStringLiteral("C4")));
    QApplication::sendEvent(chip, &leave);
    application.processEvents();
    check("chip leaves", feed.property("pathHighlightedParts").toList().isEmpty() && noneLit());

    // On a row.
    for (auto row = 0; row < list->count(); ++row) {
        if (list->item(row)->text().startsWith(QStringLiteral("C4 "))) Q_EMIT list->itemEntered(list->item(row));
    }
    application.processEvents();
    check("row lights the path", feed.property("pathHighlightedParts").toList() == QVariantList{c4});
    check("row lights the chip", chip->property("lit").toBool());
    QApplication::sendEvent(list->viewport(), &leave);
    application.processEvents();
    check("row leaves", feed.property("pathHighlightedParts").toList().isEmpty() && !chip->property("lit").toBool());

    check("selects nothing", feed.editor.selection() == selectionBefore
            && feed.property("pathSelectedParts").toList().isEmpty());
    check("writes nothing", feed.commits == 0 && feed.deck.isModified() == deckBefore);
    return check.result(__FILE__, __LINE__);
}

// #7: with a feed system the summary leads with the end Show at picks, labelled, the other end
// small beside it, the chain loss from 1 dB; R, X and Min SWR follow; the numbers agree with the
// chart's readout. Without one nothing changes.
auto summaryBothEnds(QApplication& application) -> int
{
    Checks check("feed summary");
    // 50 Ω through a 4:1 balun losing 3 dB: SWR 1 at the antenna, about 4 at the radio less the
    // pad's return; and a lossless one.
    FeedHost feed(application, 1100, "CM summary\nCM NECWB feed balun 4:1 at=feedpoint loss=3dB\nCE\nEN\n");
    if (!feed.ready()) return NECWB_SMOKE_FAILURE("feed summary host");
    const auto text = [&](const char* name) {
        const auto* label = feed.results.column()->findChild<QLabel*>(QString::fromLatin1(name));
        return label != nullptr ? label->text() : QStringLiteral("(missing)");
    };
    const auto number = [](const QString& value) {
        static const QRegularExpression first(QStringLiteral("[0-9]+(\\.[0-9]+)?"));
        const auto match = first.match(value);
        return match.hasMatch() ? match.captured().toDouble() : -1.0;
    };
    const auto readoutSwr = [&] {
        static const QRegularExpression swr(QStringLiteral("SWR ([0-9.]+)"));
        const auto match = swr.match(feed.property("readout").toString());
        return match.hasMatch() ? match.captured(1).toDouble() : -2.0;
    };
    for (const auto at : {1, 0}) {
        feed.showAt(at);
        const auto end = at == 1 ? QStringLiteral("at radio") : QStringLiteral("at antenna");
        const auto other = at == 1 ? QStringLiteral("antenna ") : QStringLiteral("radio ");
        check("labelled", text("resultsSwrName") == QStringLiteral("SWR ") + end
                && text("resultsResistanceName") == QStringLiteral("R ") + end
                && text("resultsReactanceName") == QStringLiteral("X ") + end);
        check("other end beside", text("resultsSwrOther").startsWith(other));
        check("chain loss shown", text("resultsSwrOther").contains(QStringLiteral("chain loss ")));
        check("agrees with the chart", std::abs(number(text("resultsSwr")) - readoutSwr()) < 0.006);
        check("minimum at that end", text("resultsExtrema").startsWith(QStringLiteral("Min SWR ") + end));
        if (std::abs(number(text("resultsSwr")) - readoutSwr()) >= 0.006)
            qWarning() << "summary" << text("resultsSwr") << feed.property("readout").toString();
    }
    // The chain loss in two decimals with its unit; short of room, the other end's SWR goes
    // first and the chain loss last, each whole, never cut inside its number.
    {
        static const QRegularExpression lossFormat(QStringLiteral("· chain loss [0-9]+\\.[0-9]{2} dB$"));
        auto* other = dynamic_cast<necwb::ui::ElidedLabel*>(feed.results.column()->findChild<QLabel*>(QStringLiteral("resultsSwrOther")));
        check("chain loss format", other != nullptr && lossFormat.match(other->text()).hasMatch());
        if (other != nullptr) {
            const auto parts = other->text().split(QStringLiteral(" · "));
            const auto widthBefore = other->width();
            auto whole = true;
            auto sawLossAlone = false;
            for (auto width = 1; width <= 400; width += 7) {
                other->resize(width, other->height());
                const auto shown = other->shownText();
                whole = whole && !shown.contains(QChar(0x2026))
                    && (shown.isEmpty() || shown == other->text() || shown == parts.last())
                    && other->fontMetrics().horizontalAdvance(shown) <= other->contentsRect().width();
                sawLossAlone = sawLossAlone || shown == parts.last();
            }
            other->resize(widthBefore, other->height());
            check("dropped whole, chain loss last", whole && sawLossAlone && parts.size() == 2);
            check("full text in the tooltip", other->toolTip().contains(QStringLiteral("Chain loss "))
                    && other->toolTip().contains(parts.first().section(QLatin1Char(' '), 1)));
        }
    }
    // Below 1 dB, no chain loss.
    auto lossless = *feed.setup.feedChain;
    lossless.match[0].lossDb = 0.0;
    feed.results.setFeedChain(lossless);
    application.processEvents();
    check("no small chain loss", !text("resultsSwrOther").contains(QStringLiteral("chain loss")));
    feed.showAt(1);
    check("radio SWR 4", text("resultsSwr").startsWith(QStringLiteral("4.0"))
            && text("resultsSwrOther").startsWith(QStringLiteral("antenna 1.0")));
    // Without a feed system, as before.
    feed.results.setFeedChain(std::nullopt);
    application.processEvents();
    check("bare antenna", text("resultsSwrName") == QStringLiteral("SWR") && text("resultsResistanceName") == QStringLiteral("R")
            && text("resultsSwrOther").isEmpty() && text("resultsExtrema").startsWith(QStringLiteral("Min SWR 1")));
    return check.result(__FILE__, __LINE__);
}

// #6 and #12: plain words for the plane and where a file was measured, the saved values as
// before; the Parts toggle labelled, and the controls fit a 430 px pane. #11: the parts drawn in
// the new colours, a little heavier. And the strip with no results yet shows the parts.
auto wordsAndToggle(QApplication& application) -> int
{
    Checks check("feed words and toggle");
    QTemporaryDir folder;
    const auto modelPath = folder.filePath(QStringLiteral("model.nec"));
    necwb::ui::measuredFiles::rememberMeasuredAtRadio(modelPath, true);
    const auto forget = qScopeGuard([&] { necwb::ui::measuredFiles::forget(modelPath); });
    FeedHost feed(application, 430, ExampleDeck, false);
    if (!feed.ready()) return NECWB_SMOKE_FAILURE("feed words host");
    feed.results.openModel(modelPath);
    application.processEvents();
    auto* sweepPlane = feed.results.fullView()->findChild<QComboBox*>(QStringLiteral("sweepPlane"));
    const auto items = [](QComboBox* box) {
        return box != nullptr && box->count() == 2 && box->itemText(0) == QStringLiteral("Show at: Antenna")
            && box->itemText(1) == QStringLiteral("Show at: Radio")
            && box->itemData(0).toInt() == static_cast<int>(necwb::analysis::ReferencePlane::Feedpoint)
            && box->itemData(1).toInt() == static_cast<int>(necwb::analysis::ReferencePlane::Radio)
            && box->toolTip().startsWith(QStringLiteral("Antenna: the antenna's own impedance at its feedpoint. Radio: what the radio sees"));
    };
    check("Show at items", items(feed.plane) && items(sweepPlane));
    auto* atAntenna = feed.results.fullView()->findChild<QAction*>(QStringLiteral("smithMeasuredAtFeedpoint"));
    auto* atRadio = feed.results.fullView()->findChild<QAction*>(QStringLiteral("smithMeasuredAtRadio"));
    check("Measured at words", atAntenna != nullptr && atRadio != nullptr
            && atAntenna->text() == QStringLiteral("Measured at the antenna (feedpoint)")
            && atRadio->text() == QStringLiteral("Measured at the radio (through the feed line)")
            && atRadio->toolTip().contains(QStringLiteral("through the feed line")));
    // The value saved before the new words still reads: measured at the radio.
    check("saved value kept", atRadio != nullptr && atRadio->isChecked());

    // The Parts toggle: a word, checkable, with its tooltip; the row fits 430 px.
    auto* toggle = feed.results.fullView()->findChild<QToolButton*>(QStringLiteral("smithNetworkToggle"));
    check("Parts toggle", toggle != nullptr && toggle->text() == QStringLiteral("Parts") && toggle->isCheckable()
            && toggle->isChecked() && toggle->toolButtonStyle() == Qt::ToolButtonTextOnly
            && toggle->toolTip() == QStringLiteral("Show or hide the list of feed-system parts under the chart")
            && toggle->isVisible());
    auto* controls = feed.results.fullView()->findChild<QWidget*>(QStringLiteral("smithControls"));
    auto fits = controls != nullptr;
    for (auto* scroll : feed.results.fullView()->findChildren<QScrollArea*>()) {
        if (scroll->isVisible() && scroll->horizontalScrollBar()->maximum() > 0
            && !scroll->objectName().startsWith(QStringLiteral("smithNetwork")))
            fits = false;
    }
    for (auto* child : controls != nullptr ? controls->findChildren<QWidget*>(Qt::FindDirectChildrenOnly) : QList<QWidget*>{}) {
        if (child->isVisible() && !controls->rect().contains(child->geometry())) fits = false;
    }
    const auto viewWidth = feed.results.fullView()->width();
    check("controls fit 430 px", fits && viewWidth <= 430 && controls->width() <= viewWidth);
    if (!fits) qWarning() << "controls" << (controls ? controls->size() : QSize()) << viewWidth;

    // The parts a little heavier, in the new colours: the inductor's bluish green.
    feed.showAt(0);
    const auto colors = feed.property("pathColors").toList();
    const auto labels = feed.property("pathLabels").toStringList();
    const auto inductor = labels.indexOf(QStringLiteral("L1"));
    check("new colours", inductor >= 0
            && colors.value(inductor).value<QColor>() == necwb::ui::familyColor(necwb::ui::PartFamily::Inductor, false)
            && colors.value(inductor).value<QColor>() == QColor(0x00, 0x7A, 0x5A));
    return check.result(__FILE__, __LINE__);
}

// No results yet, but a feed system: the strip shows its parts (without values at the radio,
// which it never shows); never an empty band.
auto stripWithoutResults(QApplication& application) -> int
{
    QWidget host;
    necwb::ui::ResultsController results(&host);
    auto* layout = new QHBoxLayout(&host);
    layout->addWidget(results.fullView(), 1);
    host.resize(700, 600);
    host.show();
    results.showView(necwb::ui::ResultView::SmithChart);
    application.processEvents();
    results.setFeedChain(necwb::nec::readFeedChain(necwb::nec::NecParser{}.parse(ExampleDeck)).chain);
    application.processEvents();
    QTest::qWait(20);
    auto* strip = results.fullView()->findChild<QWidget*>(QStringLiteral("smithNetworkStrip"));
    auto chips = strip != nullptr ? strip->findChildren<QAbstractButton*>(QStringLiteral("smithNetworkChip"))
                                  : QList<QAbstractButton*>{};
    chips.removeIf([](QAbstractButton* chip) { return chip->isHidden(); });
    const auto shown = strip != nullptr && strip->isVisible() && chips.size() == 5
        && std::ranges::all_of(chips, [](QAbstractButton* chip) { return chip->isVisible() && chip->width() > 0; });
    if (!shown) return NECWB_SMOKE_FAILURE("feed strip without results");
    return 0;
}

}

// Codex P1 on #47: wrapping the readout always ends, and every line fits, for an overlong
// word, a line of spaces and an overlong word after a continuation's indent.
auto readoutWrapEnds(QApplication&) -> int
{
    Checks check("readout wrapping");
    const QFontMetricsF metrics(QApplication::font());
    const auto longWord = QStringLiteral("measurement %1.s1p").arg(QString(80, QLatin1Char('a')));
    const QStringList lines{
        QString(120, QLatin1Char('a')),
        QString(60, QLatin1Char(' ')),
        QStringLiteral("Measured ") + longWord,
        QStringLiteral("Z 45.6 − j71.6 Ω ") + longWord + QStringLiteral(" and more words after it"),
        QStringLiteral("a   b    ") + QString(70, QLatin1Char('x')),
        QString{},
    };
    for (const auto width : {0.0, 1.0, 5.0, 12.0, 30.0, 60.0, 120.0, 400.0}) {
        for (const auto& line : lines) {
            const auto wrapped = necwb::ui::SmithChartWidget::wrapLines({line}, metrics, width);
            auto fits = !wrapped.isEmpty() && wrapped.size() <= line.size() + 1;
            for (const auto& out : wrapped) fits = fits && metrics.horizontalAdvance(out) <= width + 0.01;
            check("every line fits", fits);
            if (!fits) qWarning() << "wrap" << width << line << wrapped;
        }
    }
    return check.result(__FILE__, __LINE__);
}

auto feedSteps() -> std::vector<SmokeStep>
{
    return {
        {"spin boxes step on every style", &spinBoxSteps},
        {"readout and legend clear of the chart", &readoutAndLegend},
        {"ANT and RADIO apart where they meet", &coincidentEnds},
        {"path tooltips and the hint", &pathTipsAndHint},
        {"hover both ways", &hoverBothWays},
        {"summary at both ends", &summaryBothEnds},
        {"words, colours and the Parts toggle", &wordsAndToggle},
        {"strip without results", &stripWithoutResults},
        {"readout wrapping ends", &readoutWrapEnds},
    };
}
