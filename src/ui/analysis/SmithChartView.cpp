#include "ui/analysis/SmithChartView.h"

#include "analysis/FrequencyComparison.h"
#include "analysis/HistoricalOverlayCompatibility.h"
#include "analysis/MatchNetwork.h"
#include "analysis/SmithChart.h"
#include "analysis/TwoPort.h"
#include "ui/DisplayFormat.h"
#include "ui/analysis/FeedPartStyle.h"
#include "ui/analysis/NetworkStrip.h"
#include "ui/analysis/SmithChartWidget.h"
#include "ui/setup/MatchNetworkEditor.h"

#include <QActionGroup>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QEvent>
#include <QFile>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QMenu>
#include <QPainter>
#include <QPushButton>
#include <QSettings>
#include <QTextStream>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <tuple>
#include <utility>

namespace necwb::ui {

namespace {

const auto SwrCircleKey = QStringLiteral("results/smithSwrCircle");
const auto NetworkStripKey = QStringLiteral("results/smithNetworkStrip");
// Set once the hint about the feed system's path has been shown.
const auto PathHintKey = QStringLiteral("results/smithPathHintShown");
constexpr auto FeetPerMeter = 1.0 / 0.3048;
// The range combo's entries: every frequency, a band by name, the custom range, and the entry
// that asks for one.
const auto AllKey = QString{};
const auto CustomKey = QStringLiteral("custom");
const auto ChooseKey = QStringLiteral("choose");

auto sourceName(int tag, int segment) -> QString
{
    return QObject::tr("W%1:S%2").arg(tag).arg(segment);
}

// Distinct hues, so several feedpoints stay apart on one chart; the first is neutral, as the
// feed system's parts take the bold hues (design §9).
auto traceColor(const QPalette& palette, int index) -> QColor
{
    static const std::array others{QColor(220, 50, 45), QColor(35, 150, 85),
        QColor(135, 75, 180), QColor(230, 130, 20)};
    if (index == 0) return chartTraceColor(ChartTrace::Model, isDarkBackground(palette));
    return others[static_cast<std::size_t>(index - 1) % others.size()];
}

auto lengthText(double meters, bool feet) -> QString
{
    return feet ? QObject::tr("%1 ft").arg(meters * FeetPerMeter, 0, 'g', 4)
                : QObject::tr("%1 m").arg(meters, 0, 'g', 4);
}

auto rangeText(const analysis::FrequencySpan& range) -> QString
{
    return QObject::tr("%1–%2 MHz").arg(formatDecimal(range.lowMHz), formatDecimal(range.highMHz));
}

auto bandRange(const QString& name) -> std::optional<analysis::FrequencySpan>
{
    for (const auto& band : analysis::amateurBands()) {
        if (QString::fromUtf8(band.name.data(), static_cast<qsizetype>(band.name.size())) == name)
            return band.range;
    }
    return std::nullopt;
}

}

SmithChartView::SmithChartView(QWidget* parent)
    : QWidget(parent)
{
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(4, 4, 4, 4);
    layout->setSpacing(3);
    // One row of controls that shrinks, eliding its combos, rather than widen the view: the
    // chart below takes the largest square that fits.
    auto* controlRow = new QWidget(this);
    controlRow->setObjectName(QStringLiteral("smithControls"));
    auto* controls = new QHBoxLayout(controlRow);
    controls->setContentsMargins(0, 0, 0, 0);
    controls->setSpacing(6);
    const auto shrinkable = [](QComboBox* box) {
        box->setSizeAdjustPolicy(QComboBox::AdjustToContents);
        box->setMinimumWidth(48);
    };
    source_ = new QComboBox(this);
    source_->setObjectName(QStringLiteral("smithSource"));
    source_->setToolTip(tr("Which feedpoint to show"));
    range_ = new QComboBox(this);
    range_->setObjectName(QStringLiteral("smithRange"));
    range_->setToolTip(tr("Show only the frequencies of one band or a range"));
    fit_ = new QToolButton(this);
    fit_->setObjectName(QStringLiteral("smithFit"));
    fit_->setText(tr("Fit"));
    fit_->setToolTip(tr("Fit the chart to the traces; again for the whole chart (or double-click)"));
    swrCircle_ = new QComboBox(this);
    swrCircle_->setObjectName(QStringLiteral("smithSwrCircle"));
    swrCircle_->setToolTip(tr("A constant-SWR circle about the centre"));
    swrCircle_->addItem(tr("No SWR circle"), 0.0);
    for (const auto swr : {1.5, 2.0, 3.0})
        swrCircle_->addItem(tr("SWR %1 circle").arg(formatAxisTick(swr, 0.1)), swr);
    plane_ = new QComboBox(this);
    plane_->setObjectName(QStringLiteral("smithPlane"));
    addShowAtItems(plane_);
    for (auto* box : {source_, range_, swrCircle_, plane_}) shrinkable(box);

    // Measured ▾: load, where it was measured, remove.
    measuredButton_ = new QToolButton(this);
    measuredButton_->setObjectName(QStringLiteral("smithMeasured"));
    measuredButton_->setText(tr("Measured"));
    measuredButton_->setPopupMode(QToolButton::InstantPopup);
    measuredButton_->setToolTip(tr("Show a measured .s1p file (S11) over the model"));
    auto* measuredMenu = new QMenu(measuredButton_);
    auto* load = measuredMenu->addAction(tr("Load…"));
    load->setObjectName(QStringLiteral("smithLoadMeasured"));
    load->setToolTip(tr("Show a measured .s1p file (S11) over the model"));
    measuredMenu->addSeparator();
    auto* atGroup = new QActionGroup(measuredMenu);
    measuredAtFeedpoint_ = measuredMenu->addAction(tr("Measured at the antenna (feedpoint)"));
    measuredAtFeedpoint_->setObjectName(QStringLiteral("smithMeasuredAtFeedpoint"));
    measuredAtRadio_ = measuredMenu->addAction(tr("Measured at the radio (through the feed line)"));
    measuredAtRadio_->setObjectName(QStringLiteral("smithMeasuredAtRadio"));
    for (auto* action : {measuredAtFeedpoint_, measuredAtRadio_}) {
        action->setCheckable(true);
        action->setToolTip(tr("Where the analyzer was connected. At the antenna: straight to the "
                              "feedpoint, so the file is the antenna alone. At the radio: at the "
                              "radio end, through the feed line and the rest of the feed system. "
                              "Workbench moves the file through the feed system when it is shown "
                              "at the other end."));
        atGroup->addAction(action);
    }
    measuredMenu->setToolTipsVisible(true);
    measuredMenu->addSeparator();
    removeMeasured_ = measuredMenu->addAction(tr("Remove"));
    removeMeasured_->setObjectName(QStringLiteral("smithRemoveMeasured"));
    measuredButton_->setMenu(measuredMenu);

    // Export ▾: the chart as an image, its values as CSV.
    auto* exportButton = new QToolButton(this);
    exportButton->setObjectName(QStringLiteral("smithExport"));
    exportButton->setText(tr("Export"));
    exportButton->setPopupMode(QToolButton::InstantPopup);
    auto* exportMenu = new QMenu(exportButton);
    exportMenu->setToolTipsVisible(true);
    auto* exportImage = exportMenu->addAction(tr("Image…"));
    exportImage->setObjectName(QStringLiteral("smithExportImage"));
    exportImage->setToolTip(tr("Export the Smith chart as an image, as zoomed"));
    auto* exportData = exportMenu->addAction(tr("CSV…"));
    exportData->setObjectName(QStringLiteral("smithExportData"));
    exportData->setToolTip(
        tr("Export the impedance at the plane shown, Γ, SWR, return loss and chain loss in "
           "range as CSV"));
    exportButton->setMenu(exportMenu);

    controls->addWidget(source_);
    controls->addWidget(plane_);
    controls->addWidget(range_);
    controls->addWidget(fit_);
    controls->addWidget(swrCircle_);
    controls->addWidget(measuredButton_);
    // The network strip under the chart, shown or collapsed to nothing; there only with a feed
    // system.
    networkToggle_ = new QToolButton(this);
    networkToggle_->setObjectName(QStringLiteral("smithNetworkToggle"));
    // A word, not an icon: a first-time user could not tell three coloured squares apart.
    networkToggle_->setText(tr("Parts"));
    networkToggle_->setAccessibleName(tr("Parts strip"));
    networkToggle_->setToolButtonStyle(Qt::ToolButtonTextOnly);
    networkToggle_->setCheckable(true);
    networkToggle_->setToolTip(tr("Show or hide the list of feed-system parts under the chart"));
    networkToggle_->setChecked(QSettings{}.value(NetworkStripKey, true).toBool());
    controls->addWidget(networkToggle_);
    controls->addStretch();
    controls->addWidget(exportButton);
    chart_ = new SmithChartWidget(this);
    chart_->setObjectName(QStringLiteral("smithChart"));
    chart_->setToolTip(tr("Click a point to select its frequency. Click a feed part to select it, "
                          "then drag its circle to change its value or its square to move it "
                          "along the line; Esc clears the selection. Wheel to zoom, drag to pan, "
                          "double-click to fit."));
    chart_->installEventFilter(this);
    strip_ = new NetworkStrip(this);
    layout->addWidget(controlRow);
    layout->addWidget(chart_, 1);
    layout->addWidget(strip_);
    strip_->setSelectedCallback([this](model::FeedSelection selection) { picked(selection); });
    strip_->setHoveredCallback([this](model::FeedSelection selection) {
        stripHovered_ = selection;
        refreshHighlight();
        if (feedHovered_) feedHovered_(selection);
    });
    // The piece under the pointer on the chart: its chip on the strip and its row on the Feed
    // page light up. Hover selects nothing and changes nothing.
    chart_->setPathHoveredCallback([this](std::optional<int> part) {
        const auto selection = part ? selectionOf(*part) : model::FeedSelection{};
        strip_->setHighlighted(selection);
        if (feedHovered_) feedHovered_(selection);
    });
    chart_->setHintClosedCallback([] { QSettings{}.setValue(PathHintKey, true); });
    connect(networkToggle_, &QToolButton::toggled, this, [this](bool shown) {
        QSettings{}.setValue(NetworkStripKey, shown);
        if (!shown) {
            stripHovered_ = {};
            refreshHighlight();
        }
        refreshStrip();
    });

    const auto saved = QSettings{}.value(SwrCircleKey, 2.0).toDouble();
    swrCircle_->setCurrentIndex(std::max(0, swrCircle_->findData(saved)));
    chart_->setSwrCircle(swrCircle_->currentData().toDouble());
    connect(swrCircle_, &QComboBox::currentIndexChanged, this, [this] {
        const auto swr = swrCircle_->currentData().toDouble();
        QSettings{}.setValue(SwrCircleKey, swr);
        chart_->setSwrCircle(swr);
    });
    connect(source_, &QComboBox::currentIndexChanged, this, [this] { refreshChart(); });
    const auto planePicked = [this] {
        if (!planeChanged_) return;
        planeChanged_(static_cast<analysis::ReferencePlane>(plane_->currentData().toInt()),
            measuredAtRadio_->isChecked() ? analysis::ReferencePlane::Radio
                                          : analysis::ReferencePlane::Feedpoint);
    };
    connect(plane_, &QComboBox::activated, this, planePicked);
    connect(atGroup, &QActionGroup::triggered, this, planePicked);
    connect(range_, &QComboBox::activated, this, [this] { rangePicked(); });
    connect(fit_, &QToolButton::clicked, this, [this] { chart_->toggleFit(); });
    chart_->setPathDraggedCallback([this](int part, PathHandle handle,
                                        std::optional<std::complex<double>> target,
                                        ChainEditStage stage) {
        pathDragged(part, handle, target, stage);
    });
    chart_->setPathClickedCallback([this](std::optional<int> part) { pathClicked(part); });
    connect(load, &QAction::triggered, this, [this] { if (loadMeasured_) loadMeasured_(); });
    connect(removeMeasured_, &QAction::triggered, this,
        [this] { if (removeMeasuredRequested_) removeMeasuredRequested_(); });
    connect(exportImage, &QAction::triggered, this, &SmithChartView::exportImage);
    connect(exportData, &QAction::triggered, this, &SmithChartView::exportData);
    refreshPlaneControls();
    refreshSources();
    refreshStrip();
}

void SmithChartView::setResults(ResultData::Pointer data, const QString& /*runDirectory*/)
{
    data_ = data ? std::move(data) : ResultData::empty();
    referenceImpedanceOhms_ = data_->result().referenceImpedanceOhms;
    refreshRanges();
    refreshSources();
}

void SmithChartView::setReferenceResults(ResultData::Pointer data, QString label)
{
    referenceData_ = std::move(data);
    referenceLabel_ = std::move(label);
    refreshChart();
}

void SmithChartView::clearReferenceResults()
{
    referenceData_.reset();
    referenceLabel_.clear();
    refreshChart();
}

void SmithChartView::setReferenceVisible(bool visible)
{
    referenceVisible_ = visible;
    refreshChart();
}

void SmithChartView::setReferenceImpedance(double ohms)
{
    referenceImpedanceOhms_ = ohms;
    refreshChart();
}

void SmithChartView::setSelectedFrequency(double frequencyMHz)
{
    selectedFrequencyMHz_ = frequencyMHz;
    chart_->setSelectedFrequency(frequencyMHz);
    refreshPath();
}

void SmithChartView::setLivePoints(std::vector<analysis::FeedpointResult> points)
{
    livePoints_ = std::move(points);
    refreshSources();
}

void SmithChartView::setMeasured(MeasuredData::Pointer measured)
{
    measured_ = std::move(measured);
    removeMeasured_->setEnabled(measured_ != nullptr);
    removeMeasured_->setText(measured_ ? tr("Remove %1").arg(measured_->name) : tr("Remove"));
    measuredButton_->setToolTip(measured_ ? tr("Showing %1").arg(measured_->name)
                                           : tr("Show a measured .s1p file (S11) over the model"));
    refreshPlaneControls();
    refreshChart();
}

void SmithChartView::setFeedPlanes(analysis::FeedPlanes planes)
{
    feed_ = std::move(planes);
    refreshPlaneControls();
    refreshStrip();
    refreshSources();
}

void SmithChartView::refreshStrip()
{
    strip_->setChain(feed_.hasChain() ? feed_.chain : std::nullopt);
    strip_->setSelection(selection_);
    networkToggle_->setVisible(feed_.hasChain());
    strip_->setVisible(feed_.hasChain() && networkToggle_->isChecked() && !strip_->isEmpty());
}

void SmithChartView::refreshHighlight()
{
    std::vector<int> parts;
    // The strip's chip under the pointer, else the Feed page's row.
    const auto hovered = stripHovered_.kind != model::FeedSelection::Kind::None ? stripHovered_
                                                                                : pageHovered_;
    if (feed_.chain && hovered.kind != model::FeedSelection::Kind::None) {
        for (std::size_t index = 0; index < path_.size(); ++index) {
            const auto& step = path_[index].step;
            const auto lit = step.kind == analysis::ChainStep::Kind::Slice
                ? hovered.kind == model::FeedSelection::Kind::MainLine
                : step.index < feed_.chain->match.size()
                    && hovered == model::FeedSelection::part(feed_.chain->match[step.index].id);
            if (lit) parts.push_back(static_cast<int>(index));
        }
    }
    chart_->setHighlightedParts(std::move(parts));
}

void SmithChartView::setFeedHighlight(model::FeedSelection selection)
{
    if (selection == pageHovered_) return;
    pageHovered_ = selection;
    strip_->setHighlighted(selection);
    refreshHighlight();
}

void SmithChartView::setFeedHoveredCallback(std::function<void(model::FeedSelection)> callback)
{
    feedHovered_ = std::move(callback);
}

auto SmithChartView::selectionOf(int part) const -> model::FeedSelection
{
    if (!feed_.chain || part < 0 || static_cast<std::size_t>(part) >= path_.size()) return {};
    const auto& step = path_[static_cast<std::size_t>(part)].step;
    if (step.kind == analysis::ChainStep::Kind::Slice) return model::FeedSelection::mainLine();
    if (step.index < feed_.chain->match.size())
        return model::FeedSelection::part(feed_.chain->match[step.index].id);
    return {};
}

auto SmithChartView::eventFilter(QObject* watched, QEvent* event) -> bool
{
    // The traces and the parts take the light or dark set.
    if (watched == chart_ && event->type() == QEvent::PaletteChange) refreshChart();
    return QWidget::eventFilter(watched, event);
}

void SmithChartView::setFeedSelection(model::FeedSelection selection)
{
    if (selection == selection_) return;
    selection_ = selection;
    chart_->setHasSelection(selection_.kind != model::FeedSelection::Kind::None);
    strip_->setSelection(selection_);
    refreshPath();
}

void SmithChartView::setFeedSelectedCallback(std::function<void(model::FeedSelection)> callback)
{
    feedSelected_ = std::move(callback);
}

void SmithChartView::setChainEditedCallback(
    std::function<void(model::FeedChain, ChainEditStage)> callback)
{
    chainEdited_ = std::move(callback);
}

void SmithChartView::setPlaneChangedCallback(
    std::function<void(analysis::ReferencePlane, analysis::ReferencePlane)> callback)
{
    planeChanged_ = std::move(callback);
}

void SmithChartView::refreshPlaneControls()
{
    plane_->setCurrentIndex(plane_->findData(static_cast<int>(feed_.shown)));
    (feed_.measuredAt == analysis::ReferencePlane::Radio ? measuredAtRadio_ : measuredAtFeedpoint_)
        ->setChecked(true);
    plane_->setVisible(feed_.hasChain());
    // Where it was measured matters only with a feed system to move it through.
    for (auto* action : {measuredAtFeedpoint_, measuredAtRadio_})
        action->setEnabled(feed_.hasChain() && measured_ != nullptr);
}

auto SmithChartView::fedSource() const -> std::optional<std::pair<int, int>>
{
    if (!feed_.hasChain()) return std::nullopt;
    auto feedpoints = data_->result().feedpoints;
    feedpoints.insert(feedpoints.end(), livePoints_.begin(), livePoints_.end());
    return analysis::fedSource(*feed_.chain, feedpoints);
}

auto SmithChartView::shownPoint(const analysis::FeedpointResult& point,
    const std::optional<std::pair<int, int>>& fed) const -> std::optional<SmithPoint>
{
    const auto impedance = feed_.model(point.frequencyMHz, referenceImpedanceOhms_, point.impedance);
    if (!impedance) return std::nullopt;
    SmithPoint shown{point.frequencyMHz, *impedance, std::nullopt};
    if (feed_.hasChain() && fed == std::pair{point.wireTag, point.segment}) {
        shown.chainLossDb = analysis::feedChainLossDb(*feed_.chain, point.frequencyMHz,
            referenceImpedanceOhms_, point.impedance);
    }
    return shown;
}

void SmithChartView::openModel(const QString& modelPath)
{
    modelPath_ = modelPath;
    const auto remembered = modelPath.isEmpty() ? choices_.end() : choices_.find(modelPath);
    choice_ = remembered == choices_.end() ? RangeChoice{} : remembered->second;
    chart_->showWholeChart();
    refreshRanges();
}

void SmithChartView::modelSavedAs(const QString& modelPath)
{
    modelPath_ = modelPath;
    if (!modelPath_.isEmpty()) choices_[modelPath_] = choice_;
}

void SmithChartView::setFrequencyActivatedCallback(std::function<void(double)> callback)
{
    chart_->setFrequencyActivatedCallback(std::move(callback));
}

void SmithChartView::setMeasuredCallbacks(std::function<void()> load, std::function<void()> remove)
{
    loadMeasured_ = std::move(load);
    removeMeasuredRequested_ = std::move(remove);
}

void SmithChartView::setExportedCallback(std::function<void(const QString&)> callback)
{
    exported_ = std::move(callback);
}

auto SmithChartView::exportedImage() const -> QPixmap
{
    auto image = chart_->exportImage();
    if (!feed_.hasChain() || strip_->isEmpty()) return image;
    // One caption line under the chart with the network, elided to the chart's width.
    const auto ratio = image.devicePixelRatio();
    const auto logicalWidth = image.width() / ratio;
    const auto metrics = chart_->fontMetrics();
    const auto lineHeight = metrics.height() + 8;
    QPixmap captioned(image.width(), image.height() + static_cast<int>(std::ceil(lineHeight * ratio)));
    captioned.setDevicePixelRatio(ratio);
    captioned.fill(chart_->palette().color(QPalette::Base));
    QPainter painter(&captioned);
    painter.drawPixmap(0, 0, image);
    painter.setFont(chart_->font());
    painter.setPen(chart_->palette().color(QPalette::Text));
    const auto caption = metrics.elidedText(strip_->text(), Qt::ElideRight,
        static_cast<int>(logicalWidth) - 12);
    painter.drawText(QRectF(6, image.height() / ratio, logicalWidth - 12, lineHeight),
        Qt::AlignLeft | Qt::AlignVCenter, caption);
    painter.end();
    return captioned;
}

void SmithChartView::refreshRanges()
{
    std::vector<double> frequencies;
    for (const auto& point : data_->result().feedpoints) frequencies.push_back(point.frequencyMHz);
    // What the chart shows now: the combo may already be on Custom….
    const auto before = chart_->range();
    const QSignalBlocker blocker(range_);
    range_->clear();
    range_->addItem(tr("All"), AllKey);
    for (const auto& band : analysis::bandsWithPoints(frequencies)) {
        const auto name = QString::fromUtf8(band.name.data(), static_cast<qsizetype>(band.name.size()));
        range_->addItem(name, name);
        range_->setItemData(range_->count() - 1, rangeText(band.range), Qt::ToolTipRole);
    }
    if (choice_.custom) range_->addItem(rangeText(*choice_.custom), CustomKey);
    range_->addItem(tr("Custom…"), ChooseKey);
    range_->setCurrentIndex(std::max(0, range_->findData(choice_.key)));
    const auto after = shownRange();
    chart_->setRange(after);
    // A range that comes or goes with the solve is a change of filter too.
    const auto same = before.has_value() == after.has_value()
        && (!before || (before->lowMHz == after->lowMHz && before->highMHz == after->highMHz));
    if (!same) chart_->fitView();
}

void SmithChartView::rangePicked()
{
    auto picked = range_->currentData().toString();
    if (picked == ChooseKey) {
        const auto custom = chooseCustomRange();
        if (custom) {
            choice_.custom = custom;
            picked = CustomKey;
        } else {
            picked = choice_.key;
        }
    }
    choice_.key = picked;
    if (!modelPath_.isEmpty()) choices_[modelPath_] = choice_;
    // A new filter frames what it leaves; the same one, or a cancelled Custom…, keeps the zoom.
    refreshRanges();
}

auto SmithChartView::chooseCustomRange() -> std::optional<analysis::FrequencySpan>
{
    // Start from the range shown, else the shown solve's frequencies. The combo is already on
    // Custom… here, so the chart says what is shown.
    auto initial = chart_->range();
    if (!initial) {
        const auto& points = data_->result().feedpoints;
        const auto [low, high] = std::ranges::minmax_element(points, {},
            &analysis::FeedpointResult::frequencyMHz);
        initial = points.empty() ? analysis::FrequencySpan{14.0, 14.35}
                                 : analysis::FrequencySpan{low->frequencyMHz, high->frequencyMHz};
    }
    QDialog dialog(this);
    dialog.setObjectName(QStringLiteral("smithCustomRange"));
    dialog.setWindowTitle(tr("Smith Chart Range"));
    auto* form = new QFormLayout(&dialog);
    const auto spin = [&dialog](const char* name, double value) {
        auto* box = new QDoubleSpinBox(&dialog);
        box->setObjectName(QString::fromLatin1(name));
        box->setDecimals(4);
        box->setRange(0.0, 1.0e6);
        box->setSuffix(QStringLiteral(" MHz"));
        box->setValue(value);
        return box;
    };
    auto* start = spin("smithRangeStart", initial->lowMHz);
    auto* stop = spin("smithRangeStop", initial->highMHz);
    form->addRow(tr("Start"), start);
    form->addRow(tr("Stop"), stop);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    form->addRow(buttons);
    const auto validate = [start, stop, buttons] {
        buttons->button(QDialogButtonBox::Ok)->setEnabled(start->value() < stop->value());
    };
    connect(start, &QDoubleSpinBox::valueChanged, &dialog, validate);
    connect(stop, &QDoubleSpinBox::valueChanged, &dialog, validate);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    validate();
    if (dialog.exec() != QDialog::Accepted) return std::nullopt;
    return analysis::FrequencySpan{start->value(), stop->value()};
}

auto SmithChartView::shownRange() const -> std::optional<analysis::FrequencySpan>
{
    const auto key = range_->currentData().toString();
    if (key == CustomKey) return choice_.custom;
    if (key.isEmpty() || key == ChooseKey) return std::nullopt;
    return bandRange(key);
}

auto SmithChartView::rangeNote() const -> QString
{
    const auto range = shownRange();
    if (!range) return {};
    const auto key = range_->currentData().toString();
    return key == CustomKey ? tr("%1 only").arg(rangeText(*range))
                            : tr("%1 (%2) only").arg(key, rangeText(*range));
}

void SmithChartView::refreshSources()
{
    // Every source in the run or its live points, by tag and segment.
    std::vector<std::pair<int, int>> sources;
    const auto add = [&sources](const auto& feedpoints) {
        for (const auto& point : feedpoints) {
            const std::pair source{point.wireTag, point.segment};
            if (std::ranges::find(sources, source) == sources.end()) sources.push_back(source);
        }
    };
    add(data_->result().feedpoints);
    add(livePoints_);
    std::ranges::sort(sources);
    const auto selected = source_->currentData();
    const QSignalBlocker blocker(source_);
    source_->clear();
    source_->addItem(tr("All sources"));
    for (const auto& [tag, segment] : sources)
        source_->addItem(sourceName(tag, segment), QPoint(tag, segment));
    source_->setCurrentIndex(std::max(0, source_->findData(selected)));
    // At the radio only the fed source shows.
    source_->setVisible(sources.size() > 1 && !feed_.atRadio());
    refreshChart();
}

void SmithChartView::refreshChart()
{
    const auto fed = fedSource();
    const auto picked = feed_.atRadio() && fed ? QVariant(QPoint(fed->first, fed->second))
                                               : source_->currentData();
    const auto shown = [&picked](const analysis::FeedpointResult& point) {
        return !picked.isValid() || picked.toPoint() == QPoint(point.wireTag, point.segment);
    };
    const auto add = [this, &fed](std::vector<SmithPoint>& points,
                         const analysis::FeedpointResult& point) {
        if (const auto at = shownPoint(point, fed)) points.push_back(*at);
    };
    std::map<std::pair<int, int>, std::vector<analysis::FeedpointResult>> bySource;
    for (const auto& point : data_->result().feedpoints) {
        if (shown(point)) bySource[{point.wireTag, point.segment}].push_back(point);
    }
    for (const auto& point : livePoints_) {
        if (shown(point)) bySource.try_emplace({point.wireTag, point.segment});
    }
    std::vector<SmithTrace> traces;
    std::vector<SmithLivePoint> live;
    const auto several = bySource.size() > 1;
    auto colorIndex = 0;
    for (auto& [source, points] : bySource) {
        std::ranges::stable_sort(points, {}, &analysis::FeedpointResult::frequencyMHz);
        const auto color = traceColor(chart_->palette(), colorIndex++);
        // With a feed system the legend says which end the swept curve is at, beside the path.
        const auto name = several ? sourceName(source.first, source.second)
            : !feed_.hasChain() ? tr("Model")
            : feed_.atRadio()   ? tr("whole sweep at radio")
                                : tr("whole sweep at antenna");
        SmithTrace trace{name, color, {}};
        for (const auto& point : points) add(trace.points, point);
        const auto index = static_cast<int>(traces.size());
        traces.push_back(std::move(trace));
        for (const auto& point : livePoints_) {
            if (point.wireTag != source.first || point.segment != source.second) continue;
            if (const auto at = shownPoint(point, fed)) live.push_back({index, *at});
        }
        if (!referenceVisible_ || !referenceData_) continue;
        SmithTrace overlay{tr("Overlay %1%2").arg(referenceLabel_,
                               several ? QStringLiteral(" ") + sourceName(source.first, source.second)
                                       : QString{}),
            color, {}, true};
        auto matched = analysis::matchingReferenceFeedpoints(points,
            referenceData_->result().feedpoints);
        std::ranges::stable_sort(matched, {}, &analysis::FeedpointResult::frequencyMHz);
        // The overlay goes through the current chain, so the antennas compare, not the feedlines.
        for (const auto& point : matched) add(overlay.points, point);
        if (!overlay.points.empty()) traces.push_back(std::move(overlay));
    }
    // The whole file, whichever source is picked: it measured one port.
    if (measured_) {
        SmithTrace trace{measured_->name,
            chartTraceColor(ChartTrace::Measured, isDarkBackground(chart_->palette())), {}, false, true};
        for (const auto& point : measured_->points) {
            if (const auto at = feed_.measured(point.frequencyMHz, referenceImpedanceOhms_,
                    point.impedance))
                trace.points.push_back({point.frequencyMHz, *at, std::nullopt});
        }
        traces.push_back(std::move(trace));
    }
    chart_->setTraces(std::move(traces), std::move(live), referenceImpedanceOhms_,
        feed_.atRadio() ? tr("at radio") : QString{});
    refreshPath();
}

auto SmithChartView::pathFeedpoint() const -> std::optional<std::complex<double>>
{
    const auto fed = fedSource();
    const auto picked = source_->currentData();
    const auto pickedOther = !feed_.atRadio() && picked.isValid() && fed
        && picked.toPoint() != QPoint(fed->first, fed->second);
    if (!feed_.hasChain() || !fed || pickedOther) return std::nullopt;
    // The live point there, else the run's.
    const auto at = [this, &fed](const analysis::FeedpointResult& point) {
        return std::pair{point.wireTag, point.segment} == *fed
            && nearlyEqual(point.frequencyMHz, selectedFrequencyMHz_);
    };
    const auto live = std::ranges::find_if(livePoints_, at);
    const auto& run = data_->result().feedpoints;
    const auto solved = std::ranges::find_if(run, at);
    if (live != livePoints_.end()) return live->impedance;
    if (solved != run.end()) return solved->impedance;
    return std::nullopt;
}

void SmithChartView::refreshPath()
{
    path_.clear();
    const auto feedpoint = pathFeedpoint();
    if (feedpoint) {
        path_ = analysis::chainPath(*feed_.chain, selectedFrequencyMHz_, referenceImpedanceOhms_,
            *feedpoint);
    }
    std::vector<SmithPathPart> parts;
    std::optional<SmithPartReadout> readout;
    const auto labels = path_.empty() ? std::vector<std::string>{} : model::partLabels(*feed_.chain);
    const auto lineName = feed_.chain && feed_.chain->line
            && feed_.chain->line->type != model::CustomLineType
        ? QString::fromStdString(feed_.chain->line->type) : tr("the line");
    for (const auto& segment : path_) {
        // Every part labelled as the Feed page lists it (L1, B2); the balun's value and the
        // line's slices are not dragged here.
        const auto& match = feed_.chain->match;
        const auto part = segment.step.kind == analysis::ChainStep::Kind::Part
            && segment.step.index < match.size();
        SmithPathPart shown;
        shown.impedances = segment.impedances;
        shown.label = part ? QString::fromStdString(labels[segment.step.index]) : QString{};
        shown.draggable = part && match[segment.step.index].kind != model::MatchKind::Balun;
        shown.selected = part
            ? selection_ == model::FeedSelection::part(match[segment.step.index].id)
            : selection_.kind == model::FeedSelection::Kind::MainLine;
        shown.lineName = lineName;
        const auto family = part ? partFamily(match[segment.step.index].kind) : PartFamily::MainLine;
        shown.color = familyColor(family, chart_->palette());
        shown.style = familyPenStyle(family);
        // What it is, where, and which way the path goes.
        if (part) {
            const auto& element = match[segment.step.index];
            shown.tip = tr("%1 %2, %3 (antenna → radio)")
                            .arg(shown.label, matchElementText(element), matchElementPlaceText(element));
        } else {
            const auto feet = feed_.chain->line && feed_.chain->line->lengthInFeet;
            shown.tip = tr("Feed line %1, %2–%3 from the antenna (antenna → radio)")
                            .arg(lineName == tr("the line") ? tr("(custom)") : lineName,
                                lengthText(segment.step.fromMeters, feet).section(QLatin1Char(' '), 0, 0),
                                lengthText(segment.step.toMeters, feet));
        }
        // The selected part's line in the readout: in, out and what it loses.
        if (part && shown.selected && segment.impedances.size() >= 2) {
            const auto network = analysis::chainStepTwoPort(*feed_.chain, segment.step,
                selectedFrequencyMHz_, referenceImpedanceOhms_);
            readout = SmithPartReadout{shown.label, segment.impedances.front(),
                segment.impedances.back(),
                network ? analysis::powerLossDb(*network, segment.impedances.front()) : std::nullopt};
        }
        // The selected part along the line moves along it, where its track can be worked out.
        if (part && shown.selected && match[segment.step.index].place == model::MatchPlace::Along) {
            const auto& element = match[segment.step.index];
            if (const auto track = analysis::positionTrack(*feed_.chain, element.id,
                    selectedFrequencyMHz_, referenceImpedanceOhms_, *feedpoint)) {
                shown.positionDraggable = true;
                shown.positionSpan = analysis::positionSpan(*track,
                    std::clamp(model::effectiveDistance(*feed_.chain, element), track->fromMeters,
                        track->toMeters));
            }
        }
        parts.push_back(std::move(shown));
    }
    // The path reaches the radio unless a part on the way cannot be worked out.
    const auto complete = feed_.chain
        && path_.size() == analysis::electricalSequence(*feed_.chain).size();
    const auto drawn = !parts.empty();
    chart_->setPath(std::move(parts), complete);
    chart_->setPartReadout(std::move(readout));
    chart_->setPathLegend(drawn ? tr("feed system at %1 MHz").arg(formatDecimal(selectedFrequencyMHz_))
                                : QString{});
    // Once, the first time a path is drawn: what it shows.
    if (drawn && !QSettings{}.value(PathHintKey, false).toBool()) {
        QSettings{}.setValue(PathHintKey, true);
        chart_->setHint(tr("The path shows how your feed system moves the antenna's impedance to "
                           "the radio: ANT is the antenna, RADIO is what your radio sees. Select a "
                           "part to drag it."));
    }
    refreshHighlight();
}

auto SmithChartView::startDrag(int part, PathHandle handle) const -> std::optional<Drag>
{
    if (!feed_.chain || part < 0 || static_cast<std::size_t>(part) >= path_.size()) return std::nullopt;
    const auto& segment = path_[static_cast<std::size_t>(part)];
    if (segment.step.kind != analysis::ChainStep::Kind::Part
        || segment.step.index >= feed_.chain->match.size() || segment.impedances.empty())
        return std::nullopt;
    const auto& element = feed_.chain->match[segment.step.index];
    Drag drag{element.id, handle, *feed_.chain, *feed_.chain, selectedFrequencyMHz_,
        referenceImpedanceOhms_, segment.impedances.front(), std::nullopt, 0.0, 0.0};
    if (handle == PathHandle::Position) {
        const auto feedpoint = pathFeedpoint();
        if (feedpoint) {
            drag.track = analysis::positionTrack(*feed_.chain, element.id, selectedFrequencyMHz_,
                referenceImpedanceOhms_, *feedpoint);
        }
        if (!drag.track) return std::nullopt;
        drag.startMeters = std::clamp(model::effectiveDistance(*feed_.chain, element),
            drag.track->fromMeters, drag.track->toMeters);
        drag.meters = drag.startMeters;
    }
    return drag;
}

void SmithChartView::pathDragged(int part, PathHandle handle,
    std::optional<std::complex<double>> target, ChainEditStage stage)
{
    if (!feed_.chain || !chainEdited_) {
        drag_.reset();
        return;
    }
    // Whoever started the edit puts back what it had; the chain shown is passed on as it is.
    if (stage == ChainEditStage::Cancelled) {
        drag_.reset();
        chainEdited_(*feed_.chain, stage);
        return;
    }
    // What the drag began with, kept until it ends: live solves and re-reads of the deck
    // arriving meanwhile do not move it.
    if (!drag_) drag_ = startDrag(part, handle);
    if (!drag_) return;
    // Back at the press, the chain is exactly as the drag found it.
    auto chain = drag_->start;
    if (!target && drag_->handle == PathHandle::Position && drag_->track
        && std::abs(drag_->meters - drag_->startMeters) > drag_->track->halfWaveMeters / 2.0) {
        // The pointer back on the press point after a turn of the line or more: the part is
        // far from where it began, and stays where it is.
        chain = drag_->last;
    } else if (!target) {
        drag_->meters = drag_->startMeters;
    } else if (drag_->handle == PathHandle::Value) {
        // A step the part cannot reach keeps its last value.
        chain = drag_->last;
        if (const auto index = model::partIndex(chain, drag_->id)) {
            auto& element = chain.match[*index];
            // Rounded as the deck writes it, so the chart shows what is written.
            if (const auto moved = analysis::elementForImpedance(element, drag_->frequencyMHz,
                    drag_->before, *target))
                element = model::roundedForDrag(*moved);
        }
    } else if (const auto pointer
               = analysis::reflectionCoefficient(*target, drag_->referenceImpedanceOhms)) {
        // Along the line's own trajectory, from where the part is now: never across a
        // neighbour, never a turn of the spiral away.
        drag_->meters = analysis::projectPosition(*drag_->track, drag_->meters, *pointer);
        // The deck's distance rounded in the part's unit, held within its limits (a neighbour's
        // distance as written may be finer); the projection keeps following the exact one.
        const auto index = model::partIndex(chain, drag_->id);
        const auto inFeet = index && chain.match[*index].distanceInFeet;
        model::setPartDistance(chain, drag_->id,
            std::clamp(model::roundedLength(drag_->meters, inFeet), drag_->track->fromMeters,
                drag_->track->toMeters));
    }
    drag_->last = chain;
    const auto done = stage == ChainEditStage::Done;
    if (done) drag_.reset();
    // Its end is always passed on, so whoever started it can finish it, and finds the chain it
    // began with unchanged.
    if (chain != *feed_.chain || done) chainEdited_(std::move(chain), stage);
}

void SmithChartView::pathClicked(std::optional<int> part)
{
    picked(part ? selectionOf(*part) : model::FeedSelection{});
}

void SmithChartView::picked(model::FeedSelection selection)
{
    if (selection == selection_) return;
    setFeedSelection(selection);
    if (feedSelected_) feedSelected_(selection);
}

void SmithChartView::exportImage()
{
    const auto path = QFileDialog::getSaveFileName(this, tr("Export Smith Chart"),
        QStringLiteral("smith-chart.png"), tr("PNG image (*.png);;JPEG image (*.jpg *.jpeg)"));
    if (!path.isEmpty() && exportedImage().save(path) && exported_) exported_(rangeNote());
}

void SmithChartView::exportData()
{
    const auto path = QFileDialog::getSaveFileName(this, tr("Export Smith Chart Data"),
        QStringLiteral("smith-chart.csv"), tr("CSV file (*.csv)"));
    if (path.isEmpty()) return;
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) return;
    QTextStream output(&file);
    output << "frequency_mhz,wire_tag,segment,plane,r_ohms,x_ohms,z0_ohms,gamma_magnitude,"
              "gamma_angle_degrees,swr,return_loss_db,chain_loss_db\n";
    auto points = data_->result().feedpoints;
    const auto fed = fedSource();
    std::erase_if(points, [this, &fed, range = shownRange()](const auto& point) {
        return (range && !range->contains(point.frequencyMHz))
            || (feed_.atRadio() && fed && *fed != std::pair{point.wireTag, point.segment});
    });
    const auto plane = feed_.atRadio() ? QStringLiteral("radio") : QStringLiteral("feedpoint");
    std::ranges::stable_sort(points, {}, [](const auto& point) {
        return std::tuple{point.wireTag, point.segment, point.frequencyMHz};
    });
    const auto number = [](double value) { return QString::number(value, 'g', 10); };
    for (const auto& feedpoint : points) {
        const auto point = shownPoint(feedpoint, fed);
        if (!point) continue;
        const auto values = analysis::reflectionValues(point->impedance, referenceImpedanceOhms_);
        output << number(point->frequencyMHz) << ',' << feedpoint.wireTag << ','
               << feedpoint.segment << ',' << plane << ','
               << number(point->impedance.real()) << ',' << number(point->impedance.imag()) << ','
               << number(referenceImpedanceOhms_) << ','
               << (values ? number(values->magnitude) : QString{}) << ','
               << (values ? number(values->angleDegrees) : QString{}) << ','
               << (values && std::isfinite(values->swr) ? number(values->swr) : QStringLiteral("inf"))
               << ','
               << (values && std::isfinite(values->returnLossDb) ? number(values->returnLossDb)
                                                                  : QStringLiteral("inf"))
               << ',' << (point->chainLossDb ? number(*point->chainLossDb) : QString{}) << '\n';
    }
    output.flush();
    if (file.error() == QFileDevice::NoError && exported_) exported_(rangeNote());
}

}
