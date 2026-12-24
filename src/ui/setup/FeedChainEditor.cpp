#include "ui/setup/FeedChainEditor.h"

#include "ui/setup/MatchNetworkEditor.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPoint>
#include <QSignalBlocker>
#include <QTextDocument>

#include <algorithm>
#include <cmath>

namespace necwb::ui {
namespace {

constexpr auto CustomRatio = -1.0;
constexpr auto FeetPerMeter = 1.0 / 0.3048;
// How long editing pauses before the change is written to the deck.
constexpr auto CommitDelayMs = 700;

auto spin(QWidget* parent, const char* name, double minimum, double maximum, int decimals,
    const QString& suffix) -> QDoubleSpinBox*
{
    auto* box = new QDoubleSpinBox(parent);
    box->setObjectName(QString::fromLatin1(name));
    box->setRange(minimum, maximum);
    box->setDecimals(decimals);
    box->setSuffix(suffix);
    box->setKeyboardTracking(false);
    box->setMinimumWidth(80);
    return box;
}

auto combo(QWidget* parent, const char* name) -> QComboBox*
{
    auto* box = new QComboBox(parent);
    box->setObjectName(QString::fromLatin1(name));
    box->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    box->setMinimumContentsLength(8);
    return box;
}

// A loss and its frequency on one line: "[1.1 dB/100 ft] @ [10 MHz]".
auto lossRow(QWidget* parent, QDoubleSpinBox* loss, QDoubleSpinBox* frequency) -> QWidget*
{
    auto* row = new QWidget(parent);
    auto* layout = new QHBoxLayout(row);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(4);
    layout->addWidget(loss, 1);
    layout->addWidget(new QLabel(QStringLiteral("@"), row));
    layout->addWidget(frequency, 1);
    return row;
}

auto ratioText(double ratio) -> QString
{
    return QObject::tr("%1:1").arg(QString::number(ratio, 'g', 6));
}

}

FeedChainEditor::FeedChainEditor(QTextDocument* deck, QWidget* parent)
    : QWidget(parent)
    , deck_(deck)
{
    setObjectName(QStringLiteral("feedChainPage"));
    hide();
    form_ = new QFormLayout(this);
    form_->setContentsMargins(6, 6, 6, 6);
    form_->setRowWrapPolicy(QFormLayout::WrapLongRows);
    form_->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);

    balun_ = combo(this, "feedBalun");
    balun_->setToolTip(tr("A balun or unun, by impedance ratio antenna side : radio side: "
                          "4:1 turns a 200 Ω antenna into 50 Ω at the radio"));
    balun_->addItem(tr("None"), 0.0);
    for (const auto ratio : {1.0, 4.0, 9.0, 49.0}) balun_->addItem(ratioText(ratio), ratio);
    balun_->addItem(tr("Custom"), CustomRatio);
    ratio_ = spin(this, "feedBalunRatio", 0.01, 1000.0, 3, tr(" : 1"));
    ratio_->setToolTip(tr("Impedance ratio, antenna side : radio side"));
    ratio_->setValue(4.0);
    balunPlace_ = combo(this, "feedBalunPlace");
    balunPlace_->setToolTip(tr("Where the balun sits: at the antenna, or at the radio end of the "
                               "line, as for ladder line into a balun at the tuner"));
    balunPlace_->addItem(tr("Feedpoint end"), static_cast<int>(model::MatchPlace::Feedpoint));
    balunPlace_->addItem(tr("Along line"), static_cast<int>(model::MatchPlace::Along));
    balunPlace_->addItem(tr("Radio end"), static_cast<int>(model::MatchPlace::Radio));
    balunDistance_ = spin(this, "feedBalunDistance", 0.0, 100000.0, 3, {});
    balunDistance_->setToolTip(tr("Distance from the antenna along the line"));
    balunLoss_ = spin(this, "feedBalunLoss", 0.0, 1000.0, 2, tr(" dB"));
    balunLoss_->setSingleStep(0.1);
    balunLoss_->setToolTip(tr("A fixed loss, as a matched pad on the balun's radio side"));

    line_ = combo(this, "feedLine");
    line_->addItem(tr("None"), QString{});
    for (const auto& preset : model::feedLinePresets()) {
        line_->addItem(QString::fromUtf8(preset.name.data(), static_cast<qsizetype>(preset.name.size())),
            QString::fromUtf8(preset.name.data(), static_cast<qsizetype>(preset.name.size())));
        line_->setItemData(line_->count() - 1,
            tr("%1; %2 dB/100 ft at %3 MHz, %4 at %5 MHz")
                .arg(QString::fromUtf8(preset.description.data(),
                         static_cast<qsizetype>(preset.description.size())))
                .arg(preset.loss.dbPer100Feet).arg(preset.loss.frequencyMHz)
                .arg(preset.secondLoss.dbPer100Feet).arg(preset.secondLoss.frequencyMHz),
            Qt::ToolTipRole);
    }
    line_->addItem(tr("Custom"), QString::fromLatin1(model::CustomLineType));
    line_->setToolTip(tr("The line from the feedpoint (or the balun) to the radio"));
    length_ = spin(this, "feedLineLength", 0.0, 100000.0, 3, {});
    length_->setToolTip(tr("Physical length of the line"));
    lineImpedance_ = spin(this, "feedLineZ0", 1.0, 2000.0, 2, tr(" Ω"));
    lineImpedance_->setToolTip(tr("The line's nominal characteristic impedance"));
    velocityFactor_ = spin(this, "feedLineVf", 0.01, 1.0, 3, {});
    velocityFactor_->setSingleStep(0.01);
    velocityFactor_->setToolTip(tr("Velocity factor"));
    loss_ = spin(this, "feedLineLoss", 0.0, 1000.0, 4, tr(" dB/100 ft"));
    lossFrequency_ = spin(this, "feedLineLossFrequency", 0.001, 100000.0, 4, tr(" MHz"));
    lossRow_ = lossRow(this, loss_, lossFrequency_);
    lossRow_->setToolTip(tr("Matched loss at one frequency, from the datasheet. One point "
                            "scales it as √f (conductor loss)."));
    secondPoint_ = new QCheckBox(tr("Second point"), this);
    secondPoint_->setObjectName(QStringLiteral("feedLineSecondLoss"));
    secondPoint_->setToolTip(tr("A second matched-loss point, which splits the loss between "
                                "√f (conductor) and f (dielectric)"));
    secondLoss_ = spin(this, "feedLineLoss2", 0.0, 1000.0, 4, tr(" dB/100 ft"));
    secondLossFrequency_ = spin(this, "feedLineLossFrequency2", 0.001, 100000.0, 4, tr(" MHz"));
    secondLossRow_ = lossRow(this, secondLoss_, secondLossFrequency_);
    source_ = combo(this, "feedSource");
    source_->setToolTip(tr("The source the feed system feeds"));

    form_->addRow(tr("Balun"), balun_);
    form_->addRow(tr("Ratio"), ratio_);
    form_->addRow(tr("At"), balunPlace_);
    form_->addRow(tr("Distance"), balunDistance_);
    form_->addRow(tr("Loss"), balunLoss_);
    form_->addRow(tr("Line"), line_);
    form_->addRow(tr("Length"), length_);
    form_->addRow(tr("Line Z0"), lineImpedance_);
    form_->addRow(tr("VF"), velocityFactor_);
    form_->addRow(tr("Line loss"), lossRow_);
    form_->addRow(QString{}, secondPoint_);
    form_->addRow(QString{}, secondLossRow_);
    warning_ = new QLabel(this);
    warning_->setObjectName(QStringLiteral("feedWarning"));
    warning_->setWordWrap(true);
    warning_->setStyleSheet(QStringLiteral("color: #c0392b;"));
    form_->addRow(warning_);
    form_->addRow(tr("Source"), source_);
    network_ = new MatchNetworkEditor(this);
    form_->addRow(tr("Match"), network_);
    note_ = new QLabel(tr("Feedpoint → match → balun → line → radio, the balun and match parts "
                          "at either end of the line or at a distance along it, measured from "
                          "the antenna. Ratios are antenna side : radio side. Worked out after "
                          "the solve, so changes need no new run; drag a match part's end on the "
                          "Smith chart. Saved in the deck as CM NECWB lines."),
        this);
    note_->setObjectName(QStringLiteral("feedNote"));
    note_->setWordWrap(true);
    note_->setStyleSheet(QStringLiteral("color: palette(mid);"));
    form_->addRow(note_);

    commitTimer_.setSingleShot(true);
    commitTimer_.setInterval(CommitDelayMs);
    connect(&commitTimer_, &QTimer::timeout, this, [this] { commit(); });
    // Saved during a drag: cancelling it leaves the deck saved.
    if (deck_ != nullptr) {
        connect(deck_, &QTextDocument::modificationChanged, this, [this](bool modified) {
            if (drag_ && !modified) drag_->deckModified = false;
        });
    }
    for (auto* box : {balun_, balunPlace_, source_}) {
        connect(box, &QComboBox::activated, this, [this] {
            updateRows();
            edited();
            commit();
        });
    }
    connect(line_, &QComboBox::activated, this, [this] { lineTypePicked(); });
    for (auto* box : {ratio_, balunLoss_, balunDistance_, length_, lineImpedance_,
             velocityFactor_, loss_, lossFrequency_, secondLoss_, secondLossFrequency_}) {
        connect(box, &QDoubleSpinBox::valueChanged, this, [this] { edited(); });
        connect(box, &QDoubleSpinBox::editingFinished, this, [this] { commit(); });
    }
    network_->setChangedCallback([this](bool now) {
        edited();
        if (now) commit();
    });
    // A value typed but not entered yet is a pending edit: Save is ready at once. The boxes
    // emit nothing while typing, as keyboard tracking is off; their line edits do.
    for (auto* box : findChildren<QDoubleSpinBox*>()) {
        if (auto* text = box->findChild<QLineEdit*>()) {
            connect(text, &QLineEdit::textEdited, this, [this] {
                if (deck_ != nullptr) deck_->setModified(true);
            });
        }
    }
    connect(secondPoint_, &QCheckBox::toggled, this, [this] {
        updateRows();
        edited();
        commit();
    });
    showChain(std::nullopt);
}

void FeedChainEditor::setData(const model::ModelSetup& setup)
{
    deckChain_ = setup.feedChain && !setup.feedChain->empty() ? setup.feedChain : std::nullopt;
    {
        const QSignalBlocker blocker(source_);
        const auto selected = source_->currentData();
        source_->clear();
        source_->addItem(tr("First source"));
        std::vector<std::pair<int, int>> sources;
        for (const auto& excitation : setup.excitations) {
            const std::pair source{excitation.wireTag, excitation.segment};
            if (std::ranges::find(sources, source) == sources.end()) sources.push_back(source);
        }
        std::ranges::sort(sources);
        for (const auto& [tag, segment] : sources)
            source_->addItem(tr("W%1:S%2").arg(tag).arg(segment), QPoint(tag, segment));
        source_->setCurrentIndex(std::max(0, source_->findData(selected)));
    }
    // Keep an edit that is not written yet; otherwise show the deck's chain, or, when the page
    // already says the same, take its exact values as what the page shows.
    if (!commitTimer_.isActive() && !drag_) {
        if (chain() != deckChain_) showChain(deckChain_);
        else if (deckChain_) adoptChain(*deckChain_);
    }
    updateRows();
}

void FeedChainEditor::setLengthUnit(model::LengthUnit unit)
{
    const auto feet = unit == model::LengthUnit::Foot || unit == model::LengthUnit::Inch;
    if (feet == feet_) return;
    const auto current = chain();
    feet_ = feet;
    network_->setFeet(feet_);
    showLength();
    // The balun's distance as it is now, edited or not, which stays exact while untouched.
    if (const auto* balun = current ? model::findBalun(*current) : nullptr) {
        const QSignalBlocker blocker(balunDistance_);
        balunDistance_->setValue(balun->distanceMeters * (feet_ ? FeetPerMeter : 1.0));
        shownBalunDistance_ = balunDistance_->value();
        if (shownBalun_) {
            shownBalun_->distanceMeters = balun->distanceMeters;
            shownBalun_->distanceInFeet = balun->distanceInFeet;
        }
    }
    if (current && current->line && shownLength_) {
        const QSignalBlocker blocker(length_);
        length_->setValue(current->line->lengthMeters * (feet_ ? FeetPerMeter : 1.0));
        shownLengthValue_ = length_->value();
        shownLength_ = std::pair{current->line->lengthMeters, current->line->lengthInFeet};
    }
}

void FeedChainEditor::setPreviewCallback(std::function<void(std::optional<model::FeedChain>)> callback)
{
    preview_ = std::move(callback);
}

void FeedChainEditor::setCommitCallback(std::function<void(std::optional<model::FeedChain>)> callback)
{
    commit_ = std::move(callback);
}

auto FeedChainEditor::chain() const -> std::optional<model::FeedChain>
{
    model::FeedChain chain;
    chain.match = network_->elements();
    const auto ratio = balun_->currentData().toDouble();
    if (ratio != 0.0) {
        auto balun = shownBalun_.value_or(model::MatchElement{});
        balun.kind = model::MatchKind::Balun;
        balun.value = ratio == CustomRatio ? valueOf(ratio_) : ratio;
        balun.lossDb = valueOf(balunLoss_);
        const auto place = static_cast<model::MatchPlace>(balunPlace_->currentData().toInt());
        // An untouched distance is written as it was.
        if (place == model::MatchPlace::Along
            && !(shownBalun_ && balunDistance_->value() == shownBalunDistance_)) {
            balun.distanceMeters = balunDistance_->value() / (feet_ ? FeetPerMeter : 1.0);
            balun.distanceInFeet = feet_;
        }
        // Where it was among the parts while its place is the same: ahead of the part it was
        // ahead of, wherever that is now listed. Else next to the line.
        const auto moved = !shownBalun_ || shownBalun_->place != place;
        balun.place = place;
        auto slot = place == model::MatchPlace::Radio ? std::size_t{0} : chain.match.size();
        if (!moved && !balunAhead_) {
            slot = chain.match.size();
        } else if (!moved) {
            const auto ahead = std::ranges::find(chain.match, *balunAhead_, &model::MatchElement::id);
            slot = ahead != chain.match.end() ? static_cast<std::size_t>(ahead - chain.match.begin())
                                              : std::min(balunSlot_, chain.match.size());
        }
        chain.match.insert(chain.match.begin() + static_cast<std::ptrdiff_t>(slot), balun);
    }
    const auto type = line_->currentData().toString();
    if (!type.isEmpty()) {
        model::FeedLine line;
        line.type = type.toStdString();
        // An untouched length is written as it was.
        if (shownLength_ && length_->value() == shownLengthValue_) {
            line.lengthMeters = shownLength_->first;
            line.lengthInFeet = shownLength_->second;
        } else {
            line.lengthMeters = length_->value() / (feet_ ? FeetPerMeter : 1.0);
            line.lengthInFeet = feet_;
        }
        if (line.type == model::CustomLineType) {
            line.characteristicImpedanceOhms = valueOf(lineImpedance_);
            line.velocityFactor = valueOf(velocityFactor_);
            line.loss = {valueOf(lossFrequency_), valueOf(loss_)};
            if (secondPoint_->isChecked())
                line.secondLoss = model::LineLossPoint{valueOf(secondLossFrequency_), valueOf(secondLoss_)};
        }
        chain.line = std::move(line);
    }
    if (const auto source = source_->currentData(); source.isValid())
        chain.source = std::pair{source.toPoint().x(), source.toPoint().y()};
    if (chain.empty()) return std::nullopt;
    return chain;
}

void FeedChainEditor::showChain(const std::optional<model::FeedChain>& chain)
{
    updating_ = true;
    const QSignalBlocker blockers[]{QSignalBlocker(balun_), QSignalBlocker(ratio_),
        QSignalBlocker(balunPlace_), QSignalBlocker(balunDistance_), QSignalBlocker(balunLoss_),
        QSignalBlocker(line_),
        QSignalBlocker(length_), QSignalBlocker(lineImpedance_), QSignalBlocker(velocityFactor_),
        QSignalBlocker(loss_), QSignalBlocker(lossFrequency_), QSignalBlocker(secondPoint_),
        QSignalBlocker(secondLoss_), QSignalBlocker(secondLossFrequency_), QSignalBlocker(source_)};
    // The balun has its own fields; the other parts are the matching network's.
    const auto balunAt = chain ? model::balunIndex(*chain) : std::nullopt;
    shownBalun_ = balunAt ? std::optional{chain->match[*balunAt]} : std::nullopt;
    std::vector<model::MatchElement> parts;
    balunSlot_ = 0;
    balunAhead_.reset();
    for (std::size_t index = 0; chain && index < chain->match.size(); ++index) {
        if (chain->match[index].kind == model::MatchKind::Balun) {
            if (index == balunAt) balunSlot_ = parts.size();
            continue;
        }
        if (balunAt && index > *balunAt && !balunAhead_) balunAhead_ = chain->match[index].id;
        parts.push_back(chain->match[index]);
    }
    const auto& balun = shownBalun_;
    const auto preset = balun ? balun_->findData(balun->value) : 0;
    balun_->setCurrentIndex(!balun ? 0 : preset > 0 ? preset : balun_->findData(CustomRatio));
    showValue(ratio_, balun ? balun->value : 4.0);
    balunPlace_->setCurrentIndex(balunPlace_->findData(static_cast<int>(
        balun ? balun->place : model::MatchPlace::Feedpoint)));
    showValue(balunLoss_, balun ? balun->lossDb : 0.0);
    balunDistance_->setValue(balun ? balun->distanceMeters * (feet_ ? FeetPerMeter : 1.0) : 0.0);
    shownBalunDistance_ = balunDistance_->value();

    const auto line = chain ? chain->line : std::nullopt;
    line_->setCurrentIndex(line ? std::max(0, line_->findData(QString::fromStdString(line->type))) : 0);
    lastLineType_ = line_->currentData().toString();
    showLength();
    length_->setValue(line ? line->lengthMeters * (feet_ ? FeetPerMeter : 1.0) : 0.0);
    shownLengthValue_ = length_->value();
    shownLength_ = line ? std::optional{std::pair{line->lengthMeters, line->lengthInFeet}}
                        : std::nullopt;
    const model::FeedLine defaults;
    const auto& custom = line && line->type == model::CustomLineType ? *line : defaults;
    showValue(lineImpedance_, custom.characteristicImpedanceOhms);
    showValue(velocityFactor_, custom.velocityFactor);
    showValue(loss_, custom.loss.dbPer100Feet);
    showValue(lossFrequency_, custom.loss.frequencyMHz);
    secondPoint_->setChecked(custom.secondLoss.has_value());
    showValue(secondLoss_, custom.secondLoss ? custom.secondLoss->dbPer100Feet : 0.0);
    showValue(secondLossFrequency_, custom.secondLoss ? custom.secondLoss->frequencyMHz : 100.0);

    const auto source = chain && chain->source
        ? QVariant(QPoint(chain->source->first, chain->source->second)) : QVariant{};
    source_->setCurrentIndex(std::max(0, source_->findData(source)));
    network_->setElements(std::move(parts));
    updating_ = false;
    updateRows();
}

void FeedChainEditor::adoptChain(const model::FeedChain& chain)
{
    const auto remember = [this](QDoubleSpinBox* box, double value) {
        exact_[box] = {box->value(), value};
    };
    const auto balunAt = model::balunIndex(chain);
    shownBalun_ = balunAt ? std::optional{chain.match[*balunAt]} : std::nullopt;
    std::vector<model::MatchElement> parts;
    balunSlot_ = 0;
    balunAhead_.reset();
    for (std::size_t index = 0; index < chain.match.size(); ++index) {
        if (chain.match[index].kind == model::MatchKind::Balun) {
            if (index == balunAt) balunSlot_ = parts.size();
            continue;
        }
        if (balunAt && index > *balunAt && !balunAhead_) balunAhead_ = chain.match[index].id;
        parts.push_back(chain.match[index]);
    }
    if (shownBalun_) {
        remember(ratio_, shownBalun_->value);
        remember(balunLoss_, shownBalun_->lossDb);
    }
    shownBalunDistance_ = balunDistance_->value();
    if (const auto& line = chain.line) {
        shownLength_ = std::pair{line->lengthMeters, line->lengthInFeet};
        shownLengthValue_ = length_->value();
        if (line->type == model::CustomLineType) {
            remember(lineImpedance_, line->characteristicImpedanceOhms);
            remember(velocityFactor_, line->velocityFactor);
            remember(loss_, line->loss.dbPer100Feet);
            remember(lossFrequency_, line->loss.frequencyMHz);
            if (line->secondLoss) {
                remember(secondLoss_, line->secondLoss->dbPer100Feet);
                remember(secondLossFrequency_, line->secondLoss->frequencyMHz);
            }
        }
    }
    network_->setElements(std::move(parts));
}

void FeedChainEditor::showValue(QDoubleSpinBox* box, double value)
{
    box->setValue(value);
    exact_[box] = {box->value(), value};
}

auto FeedChainEditor::valueOf(const QDoubleSpinBox* box) const -> double
{
    const auto found = exact_.find(box);
    return found != exact_.end() && found->second.first == box->value() ? found->second.second
                                                                         : box->value();
}

void FeedChainEditor::showLength()
{
    length_->setSuffix(feet_ ? tr(" ft") : tr(" m"));
    balunDistance_->setSuffix(feet_ ? tr(" ft") : tr(" m"));
}

void FeedChainEditor::showLineNotes()
{
    const auto current = chain();
    network_->setLineLength(current && current->line ? std::optional{model::lineLength(*current)}
                                                     : std::nullopt);
    QStringList warnings;
    if (current) {
        for (const auto& warning : model::partWarnings(*current))
            warnings.push_back(QString::fromStdString(warning.message));
    }
    warning_->setText(warnings.join(QLatin1Char('\n')));
    form_->setRowVisible(warning_, !warnings.isEmpty());
}

void FeedChainEditor::updateRows()
{
    const auto hasBalun = balun_->currentData().toDouble() != 0.0;
    const auto type = line_->currentData().toString();
    const auto custom = type == QString::fromLatin1(model::CustomLineType);
    form_->setRowVisible(ratio_, balun_->currentData().toDouble() == CustomRatio);
    form_->setRowVisible(balunPlace_, hasBalun);
    form_->setRowVisible(balunDistance_, hasBalun
        && balunPlace_->currentData().toInt() == static_cast<int>(model::MatchPlace::Along));
    form_->setRowVisible(balunLoss_, hasBalun);
    form_->setRowVisible(length_, !type.isEmpty());
    form_->setRowVisible(lineImpedance_, custom);
    form_->setRowVisible(velocityFactor_, custom);
    form_->setRowVisible(lossRow_, custom);
    form_->setRowVisible(secondPoint_, custom);
    form_->setRowVisible(secondLossRow_, custom && secondPoint_->isChecked());
    form_->setRowVisible(source_, source_->count() > 2);
    line_->setToolTip(line_->itemData(line_->currentIndex(), Qt::ToolTipRole).toString());
    showLineNotes();
}

void FeedChainEditor::flush()
{
    // A value typed but not entered yet counts, as Ctrl+S leaves the focus in its field.
    for (auto* box : findChildren<QDoubleSpinBox*>()) box->interpretText();
    if (!drag_) {
        if (commitTimer_.isActive()) commit();
        return;
    }
    // A drag under way is not saved, as its release or Escape is still to come: what it began
    // from is, an edit that was waiting included, and the drag carries on from there.
    drag_->pending = false;
    if (drag_->chain != deckChain_ && commit_) commit_(drag_->chain);
}

void FeedChainEditor::setEditedChain(const model::FeedChain& chain, ChainEditStage stage)
{
    if (!drag_) {
        drag_ = DragStart{this->chain(), deck_ != nullptr && deck_->isModified(),
            commitTimer_.isActive()};
    }
    if (stage == ChainEditStage::Cancelled) {
        restoreDragStart();
        return;
    }
    showChain(chain);
    // A drag writes once, when it ends, and only what it changed.
    edited(false);
    if (stage == ChainEditStage::Moving) return;
    if (this->chain() == drag_->chain) restoreDragStart();
    else commit();
}

void FeedChainEditor::restoreDragStart()
{
    const auto start = *std::exchange(drag_, std::nullopt);
    showChain(start.chain);
    if (preview_) preview_(start.chain);
    if (deck_ != nullptr) deck_->setModified(start.deckModified);
    if (start.pending) commitTimer_.start();
}

void FeedChainEditor::edited(bool schedule)
{
    if (updating_) return;
    const auto edited = chain();
    showLineNotes();
    if (preview_) preview_(edited);
    if (edited != deckChain_ && deck_ != nullptr) deck_->setModified(true);
    if (schedule) commitTimer_.start();
    else commitTimer_.stop();
}

void FeedChainEditor::commit()
{
    commitTimer_.stop();
    drag_.reset();
    if (updating_) return;
    const auto edited = chain();
    if (edited == deckChain_ || !commit_) return;
    commit_(edited);
}

void FeedChainEditor::lineTypePicked()
{
    const auto type = line_->currentData().toString();
    // Custom starts from the line it replaces.
    if (type == QString::fromLatin1(model::CustomLineType) && lastLineType_ != type) {
        if (const auto* preset = model::findFeedLinePreset(lastLineType_.toStdString())) {
            updating_ = true;
            showValue(lineImpedance_, preset->characteristicImpedanceOhms);
            showValue(velocityFactor_, preset->velocityFactor);
            showValue(loss_, preset->loss.dbPer100Feet);
            showValue(lossFrequency_, preset->loss.frequencyMHz);
            secondPoint_->setChecked(true);
            showValue(secondLoss_, preset->secondLoss.dbPer100Feet);
            showValue(secondLossFrequency_, preset->secondLoss.frequencyMHz);
            updating_ = false;
        }
    }
    lastLineType_ = type;
    updateRows();
    edited();
    commit();
}

}
