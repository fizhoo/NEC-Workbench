#include "ui/analysis/SmithChartView.h"

#include "analysis/HistoricalOverlayCompatibility.h"
#include "analysis/SmithChart.h"
#include "ui/DisplayFormat.h"
#include "ui/analysis/SmithChartWidget.h"

#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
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
// The range combo's entries: every frequency, a band by name, the custom range, and the entry
// that asks for one.
const auto AllKey = QString{};
const auto CustomKey = QStringLiteral("custom");
const auto ChooseKey = QStringLiteral("choose");

auto sourceName(int tag, int segment) -> QString
{
    return QObject::tr("W%1:S%2").arg(tag).arg(segment);
}

// Distinct hues, so several feedpoints stay apart on one chart; the first is the theme's.
auto traceColor(const QPalette& palette, int index) -> QColor
{
    static const std::array others{QColor(220, 50, 45), QColor(35, 150, 85),
        QColor(135, 75, 180), QColor(230, 130, 20)};
    if (index == 0) return palette.color(QPalette::Highlight);
    return others[static_cast<std::size_t>(index - 1) % others.size()];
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
    auto* controls = new QHBoxLayout;
    controls->setContentsMargins(0, 0, 0, 0);
    controls->setSpacing(6);
    source_ = new QComboBox(this);
    source_->setObjectName(QStringLiteral("smithSource"));
    source_->setToolTip(tr("Which feedpoint to show"));
    range_ = new QComboBox(this);
    range_->setObjectName(QStringLiteral("smithRange"));
    range_->setToolTip(tr("Show only the frequencies of one band or a range"));
    range_->setSizeAdjustPolicy(QComboBox::AdjustToContents);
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
    plane_->setToolTip(tr("Show the impedance at the antenna's feedpoint, or at the radio end of "
                          "the feed system set in the model tree's Feed row"));
    plane_->addItem(tr("Plane: Feedpoint"), static_cast<int>(analysis::ReferencePlane::Feedpoint));
    plane_->addItem(tr("Plane: Radio"), static_cast<int>(analysis::ReferencePlane::Radio));
    measuredAt_ = new QComboBox(this);
    measuredAt_->setObjectName(QStringLiteral("smithMeasuredAt"));
    measuredAt_->setToolTip(tr("Where the measured file was measured: it is moved through the "
                               "feed system to the plane shown"));
    measuredAt_->addItem(tr("Measured at feedpoint"),
        static_cast<int>(analysis::ReferencePlane::Feedpoint));
    measuredAt_->addItem(tr("Measured at radio"), static_cast<int>(analysis::ReferencePlane::Radio));
    auto* loadMeasured = new QPushButton(tr("Measured…"), this);
    loadMeasured->setObjectName(QStringLiteral("smithLoadMeasured"));
    loadMeasured->setToolTip(tr("Show a measured .s1p file (S11) over the model"));
    removeMeasured_ = new QToolButton(this);
    removeMeasured_->setObjectName(QStringLiteral("smithRemoveMeasured"));
    removeMeasured_->setText(QStringLiteral("✕"));
    removeMeasured_->setAutoRaise(true);
    removeMeasured_->setVisible(false);
    auto* exportImage = new QPushButton(tr("Image…"), this);
    exportImage->setObjectName(QStringLiteral("smithExportImage"));
    exportImage->setToolTip(tr("Export the Smith chart as an image, as zoomed"));
    auto* exportData = new QPushButton(tr("CSV…"), this);
    exportData->setObjectName(QStringLiteral("smithExportData"));
    exportData->setToolTip(
        tr("Export the impedance at the plane shown, Γ, SWR, return loss and chain loss in "
           "range as CSV"));
    controls->addWidget(source_);
    controls->addWidget(plane_);
    controls->addWidget(range_);
    controls->addWidget(fit_);
    controls->addWidget(swrCircle_);
    controls->addWidget(loadMeasured);
    controls->addWidget(removeMeasured_);
    controls->addWidget(measuredAt_);
    controls->addStretch();
    controls->addWidget(exportImage);
    controls->addWidget(exportData);
    chart_ = new SmithChartWidget(this);
    chart_->setObjectName(QStringLiteral("smithChart"));
    chart_->setToolTip(tr("Click a point to select its frequency. Wheel to zoom, drag to pan, "
                          "double-click to fit."));
    layout->addLayout(controls);
    layout->addWidget(chart_, 1);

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
            static_cast<analysis::ReferencePlane>(measuredAt_->currentData().toInt()));
    };
    connect(plane_, &QComboBox::activated, this, planePicked);
    connect(measuredAt_, &QComboBox::activated, this, planePicked);
    connect(range_, &QComboBox::activated, this, [this] { rangePicked(); });
    connect(fit_, &QToolButton::clicked, this, [this] { chart_->toggleFit(); });
    connect(loadMeasured, &QPushButton::clicked, this, [this] { if (loadMeasured_) loadMeasured_(); });
    connect(removeMeasured_, &QToolButton::clicked, this,
        [this] { if (removeMeasuredRequested_) removeMeasuredRequested_(); });
    connect(exportImage, &QPushButton::clicked, this, &SmithChartView::exportImage);
    connect(exportData, &QPushButton::clicked, this, &SmithChartView::exportData);
    refreshPlaneControls();
    refreshSources();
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
    chart_->setSelectedFrequency(frequencyMHz);
}

void SmithChartView::setLivePoints(std::vector<analysis::FeedpointResult> points)
{
    livePoints_ = std::move(points);
    refreshSources();
}

void SmithChartView::setMeasured(MeasuredData::Pointer measured)
{
    measured_ = std::move(measured);
    removeMeasured_->setVisible(measured_ != nullptr);
    removeMeasured_->setToolTip(measured_ ? tr("Remove %1").arg(measured_->name) : QString{});
    refreshPlaneControls();
    refreshChart();
}

void SmithChartView::setFeedPlanes(analysis::FeedPlanes planes)
{
    feed_ = std::move(planes);
    refreshPlaneControls();
    refreshSources();
}

void SmithChartView::setPlaneChangedCallback(
    std::function<void(analysis::ReferencePlane, analysis::ReferencePlane)> callback)
{
    planeChanged_ = std::move(callback);
}

void SmithChartView::refreshPlaneControls()
{
    plane_->setCurrentIndex(plane_->findData(static_cast<int>(feed_.shown)));
    measuredAt_->setCurrentIndex(measuredAt_->findData(static_cast<int>(feed_.measuredAt)));
    plane_->setVisible(feed_.hasChain());
    measuredAt_->setVisible(feed_.hasChain() && measured_ != nullptr);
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
    return chart_->exportImage();
}

void SmithChartView::refreshRanges()
{
    std::vector<double> frequencies;
    for (const auto& point : data_->result().feedpoints) frequencies.push_back(point.frequencyMHz);
    const auto before = shownRange();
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
    refreshRanges();
    // A new filter frames what it leaves.
    chart_->fitView();
}

auto SmithChartView::chooseCustomRange() -> std::optional<analysis::FrequencySpan>
{
    // Start from the range shown, else the shown solve's frequencies.
    auto initial = shownRange();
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
        const auto color = traceColor(palette(), colorIndex++);
        SmithTrace trace{several ? sourceName(source.first, source.second) : tr("Model"), color, {}};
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
        SmithTrace trace{measured_->name, measuredTraceColor(), {}, false, true};
        for (const auto& point : measured_->points) {
            if (const auto at = feed_.measured(point.frequencyMHz, referenceImpedanceOhms_,
                    point.impedance))
                trace.points.push_back({point.frequencyMHz, *at, std::nullopt});
        }
        traces.push_back(std::move(trace));
    }
    chart_->setTraces(std::move(traces), std::move(live), referenceImpedanceOhms_,
        feed_.atRadio() ? tr("at radio") : QString{});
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
