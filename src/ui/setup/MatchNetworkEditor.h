#pragma once

#include "analysis/FeedChain.h"
#include "model/FeedChain.h"
#include "model/FeedChainEdit.h"

#include <QString>
#include <QWidget>

#include <functional>
#include <optional>
#include <vector>

class QAction;
class QComboBox;
class QDoubleSpinBox;
class QFormLayout;
class QLabel;
class QListWidget;
class QToolButton;

namespace necwb::ui {

// "Shunt C 120 pF · Q 500", "Series line 3.2 m RG-213", "Balun 4:1 · 0.2 dB": a line's length
// as written, or in feet or meters as asked.
[[nodiscard]] auto matchElementText(const model::MatchElement& element,
    std::optional<bool> inFeet = std::nullopt) -> QString;
// The value alone, short, for the network strip: "4:1", "120 pF", "2.4 ft".
// One arrow click or Up key on a length or distance: 0.1 ft, or 0.01 m. A typed value is kept as
// typed.
[[nodiscard]] auto feedLengthStep(bool feet) -> double;
[[nodiscard]] auto matchElementValueText(const model::MatchElement& element) -> QString;
// Where it is: "at the feedpoint end", "at 25 ft", "at the radio end".
[[nodiscard]] auto matchElementPlaceText(const model::MatchElement& element,
    std::optional<bool> inFeet = std::nullopt) -> QString;

// The feed system's physical network on the Feed page: one list from the antenna to the radio
// in electrical order, with ANTENNA and RADIO at its ends, every part (the balun among them)
// labelled as the Smith chart labels it (L1, B2, OS3), and the main line's slices between the
// parts along it as read-only rows. The selected part's fields are below the list. + adds a part
// after the selected one, at its place (a second balun cannot be added); − removes it; ↑ and ↓
// swap it with its neighbour at the same place (the same end, or the same distance), the only
// way to reorder parts there. A slice row selects the main line. Parts are known by id, so the
// selection and every edit follow the part, never its row.
class MatchNetworkEditor final : public QWidget {
public:
    explicit MatchNetworkEditor(QWidget* parent = nullptr);

    [[nodiscard]] auto elements() const -> const std::vector<model::MatchElement>& { return chain_.match; }
    // Parts that read the same keep the list as it is and take the new ones' ids, the selection
    // following its part.
    void setElements(std::vector<model::MatchElement> elements);
    // Lengths in feet rather than meters.
    void setFeet(bool feet);
    // The main line, for the slice rows and how far a part along it is from the radio.
    void setLine(std::optional<model::FeedLine> line);
    // Called at every change, with whether to write it now (a choice, or a part added, removed
    // or moved) or once editing pauses.
    void setChangedCallback(std::function<void(bool now)> callback);
    [[nodiscard]] auto selection() const -> model::FeedSelection { return selection_; }
    // Selects a part or the main line, as a drag on the Smith chart does; calls nothing back.
    void select(model::FeedSelection selection);
    // Called when the selection is changed here, by a click, an edit, or Escape in the list,
    // which clears it.
    void setSelectionCallback(std::function<void(model::FeedSelection)> callback);
    // The part, or the main line, under the pointer on the Smith chart or its strip: its row (or
    // the slice rows) tinted. It selects nothing.
    void setHighlighted(model::FeedSelection selection);
    [[nodiscard]] auto highlighted() const -> model::FeedSelection { return highlighted_; }
    // Called with the part, or the main line, whose row the pointer comes over, and with none
    // when it leaves the list.
    void setHoverCallback(std::function<void(model::FeedSelection)> callback);

protected:
    auto eventFilter(QObject* watched, QEvent* event) -> bool override;
    // New swatches for a light or dark theme.
    void changeEvent(QEvent* event) override;

private:
    void add(model::MatchKind kind);
    void remove();
    void move(int step);
    void placePicked();
    void lineTypePicked();
    void fieldsEdited();
    void rowPicked(int row);
    // The rows again from the chain, the selection kept by id; the fields as they are.
    void showRows();
    void showSelected();
    void showDistanceNote();
    void showButtons();
    void showHighlight();
    // What a row stands for: its part, the main line for a slice, nothing for an end.
    [[nodiscard]] auto rowSelection(int row) const -> model::FeedSelection;
    void changed(bool now);
    void setSelection(model::FeedSelection selection, bool notify);
    // The selected part's index in the chain, or -1.
    [[nodiscard]] auto selected() const -> int;
    [[nodiscard]] auto rowText(const analysis::NetworkRow& row) const -> QString;

    // The line and the parts; the line only for the rows.
    model::FeedChain chain_;
    std::vector<analysis::NetworkRow> rows_;
    model::FeedSelection selection_;
    model::FeedSelection highlighted_;
    model::FeedSelection hoveredRow_;
    std::function<void(model::FeedSelection)> hovered_;
    bool feet_{};
    bool updating_{};
    std::function<void(bool)> changed_;
    std::function<void(model::FeedSelection)> selectionChanged_;
    QListWidget* list_{};
    QAction* addBalun_{};
    QToolButton* remove_{};
    QToolButton* up_{};
    QToolButton* down_{};
    QLabel* heading_{};
    QLabel* problem_{};
    QFormLayout* form_{};
    QComboBox* place_{};
    QWidget* distanceRow_{};
    QDoubleSpinBox* distance_{};
    QLabel* distanceNote_{};
    QDoubleSpinBox* value_{};
    QDoubleSpinBox* q_{};
    QDoubleSpinBox* balunLoss_{};
    QComboBox* line_{};
    QDoubleSpinBox* length_{};
    QDoubleSpinBox* lineImpedance_{};
    QDoubleSpinBox* velocityFactor_{};
    QDoubleSpinBox* loss_{};
};

}
