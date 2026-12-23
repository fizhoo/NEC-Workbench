#pragma once

#include "model/LengthUnit.h"
#include "model/ModelSetup.h"
#include "ui/analysis/ChainEdit.h"

#include <QTimer>
#include <QWidget>

#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <utility>
#include <vector>

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QFormLayout;
class QLabel;
class QTextDocument;

namespace necwb::ui {

class MatchNetworkEditor;

// The feed system page of the properties pane, from the model tree's Feed row: a balun or unun
// (ratio antenna side : radio side, at the feedpoint end, along the line or at the radio end,
// with a fixed loss), a line (a preset or custom, its length in feet or meters as the app's
// length unit) and a matching network (MatchNetworkEditor). The balun keeps its place among the
// parts while its own place is unchanged; moved to another, it goes last at the feedpoint end or
// first at the radio end. A part along the line where it cannot be is warned about. Every change shows at once in the results; it is
// written to the deck's CM NECWB lines as one Undo step when a field is left, a choice is made,
// or editing pauses. An edit not yet written marks the deck modified, so Save is offered at
// once; flush writes it before the deck is saved.
class FeedChainEditor final : public QWidget {
public:
    FeedChainEditor(QTextDocument* deck, QWidget* parent = nullptr);

    // Writes an edit that is waiting for editing to pause. A drag under way is left to finish:
    // the chain it began from is written instead, and Escape then goes back to that.
    void flush();
    // A chain edited elsewhere, as a matching part dragged on the Smith chart: shown and
    // previewed at each step, and written once when done, as one Undo step. Cancelled, or done
    // with nothing changed, puts back the chain, the pending edit and the deck's modified state
    // as they were when the drag began, and writes nothing.
    void setEditedChain(const model::FeedChain& chain, ChainEditStage stage);

    // The deck's chain and sources. A chain being edited is kept until it is written.
    void setData(const model::ModelSetup& setup);
    // Feet for imperial display units, meters otherwise.
    void setLengthUnit(model::LengthUnit unit);
    // Called with the chain as edited, at every change; nothing for an empty chain.
    void setPreviewCallback(std::function<void(std::optional<model::FeedChain>)> callback);
    // Called with the chain to write to the deck.
    void setCommitCallback(std::function<void(std::optional<model::FeedChain>)> callback);

private:
    [[nodiscard]] auto chain() const -> std::optional<model::FeedChain>;
    void showChain(const std::optional<model::FeedChain>& chain);
    // The chain the page already says, as the deck now has it: its exact values, the balun's
    // place among the parts and the parts' ids become what the page shows, without touching
    // the fields, so an untouched field gives back the deck's value and not an older one.
    void adoptChain(const model::FeedChain& chain);
    void showLength();
    void updateRows();
    // A value changed: preview it, and write it once editing pauses (or, unscheduled, when
    // flushed or committed).
    void edited(bool schedule = true);
    void commit();
    // Ends a drag with what it began from.
    void restoreDragStart();
    void lineTypePicked();
    // The main line's length for the match parts' notes, and the warning for parts along the
    // line where it cannot hold them.
    void showLineNotes();

    QTextDocument* deck_{};
    std::optional<model::FeedChain> deckChain_;
    // Shows a value in a box, remembering it exactly: a box rounds to its decimals and holds to
    // its range, so an untouched one gives back the value it was shown, not its rounding.
    void showValue(QDoubleSpinBox* box, double value);
    [[nodiscard]] auto valueOf(const QDoubleSpinBox* box) const -> double;

    // Each box's value as shown, and the exact value it stands for.
    std::map<const QDoubleSpinBox*, std::pair<double, double>> exact_;
    // The line length as shown, in meters and in its written unit, so an untouched length is
    // written back as it was.
    std::optional<std::pair<double, bool>> shownLength_;
    double shownLengthValue_{};
    // The balun shown, exactly; the part listed right after it, by id, which it stays ahead of
    // (nothing: it was last); and how many parts were listed before it, for when that part goes.
    std::optional<model::MatchElement> shownBalun_;
    std::optional<std::uint64_t> balunAhead_;
    std::size_t balunSlot_{};
    // Its distance along the line as shown, to tell an untouched one.
    double shownBalunDistance_{};
    bool feet_{};
    bool updating_{};
    // A drag on the Smith chart is under way: what it began from, its chain written when it ends.
    struct DragStart {
        std::optional<model::FeedChain> chain;
        bool deckModified{};
        // An edit was waiting for editing to pause.
        bool pending{};
    };
    std::optional<DragStart> drag_;
    QString lastLineType_;
    QTimer commitTimer_;
    std::function<void(std::optional<model::FeedChain>)> preview_;
    std::function<void(std::optional<model::FeedChain>)> commit_;
    QFormLayout* form_{};
    QComboBox* balun_{};
    QDoubleSpinBox* ratio_{};
    QComboBox* balunPlace_{};
    QDoubleSpinBox* balunDistance_{};
    QDoubleSpinBox* balunLoss_{};
    QComboBox* line_{};
    QDoubleSpinBox* length_{};
    QDoubleSpinBox* lineImpedance_{};
    QDoubleSpinBox* velocityFactor_{};
    QWidget* lossRow_{};
    QDoubleSpinBox* loss_{};
    QDoubleSpinBox* lossFrequency_{};
    QCheckBox* secondPoint_{};
    QWidget* secondLossRow_{};
    QDoubleSpinBox* secondLoss_{};
    QDoubleSpinBox* secondLossFrequency_{};
    QComboBox* source_{};
    MatchNetworkEditor* network_{};
    QLabel* note_{};
    QLabel* warning_{};
};

}
