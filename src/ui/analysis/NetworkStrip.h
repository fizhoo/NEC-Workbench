#pragma once

#include "model/FeedChain.h"
#include "model/FeedChainEdit.h"

#include <QString>
#include <QWidget>

#include <functional>
#include <optional>
#include <vector>

class QHBoxLayout;
class QScrollArea;
class QToolButton;

namespace necwb::ui {

// The feed system in one line under the Smith chart, from the antenna to the radio:
// ANT → B1 4:1 → 10 ft → OS2 2.4 ft → … → RADIO. Each part is a chip with its family's swatch
// and its label (as the Feed page and the chart label it), and the main line's slices are plain
// text. Hovering a chip highlights its path on the chart; a click selects it, by id, on the chart
// and the Feed page, which reaches parts whose paths overlap or have no length. It never takes
// more than one line: on a narrow chart or a long network it scrolls sideways (the wheel, the
// ‹ › buttons, or Left and Right on a focused chip, which select the part before or after),
// keeping the selected chip in view. Escape on a chip clears the selection. Only the Feed page
// edits; the strip selects.
class NetworkStrip final : public QWidget {
public:
    explicit NetworkStrip(QWidget* parent = nullptr);

    // The chain shown; nothing, or a chain with neither a line nor a part, shows nothing.
    void setChain(const std::optional<model::FeedChain>& chain);
    void setSelection(model::FeedSelection selection);
    // The part, or the main line, under the pointer on the chart or the Feed page: its chip (or
    // the slices) lit, as under the pointer here. It selects nothing.
    void setHighlighted(model::FeedSelection selection);
    [[nodiscard]] auto highlighted() const -> model::FeedSelection { return highlighted_; }
    // Called when a chip or slice is clicked, or Left or Right picks another part.
    void setSelectedCallback(std::function<void(model::FeedSelection)> callback);
    // Called as the pointer enters a chip or slice, and with none when it leaves.
    void setHoveredCallback(std::function<void(model::FeedSelection)> callback);
    // The line as text, for the exported image's caption.
    [[nodiscard]] auto text() const -> QString;
    [[nodiscard]] auto isEmpty() const -> bool { return items_.empty(); }

protected:
    auto eventFilter(QObject* watched, QEvent* event) -> bool override;
    void resizeEvent(QResizeEvent* event) override;
    void changeEvent(QEvent* event) override;

private:
    struct Item {
        QWidget* widget{};
        QString text;
        model::FeedSelection selection;
    };

    void rebuild();
    void showChecks();
    void showHighlight();
    void showScrollButtons();
    void pick(const model::FeedSelection& selection);
    void step(int direction);

    std::optional<model::FeedChain> chain_;
    // What the items were built from, so an equal chain with the same ids keeps them (and the
    // chip under the pointer).
    QStringList builtFrom_;
    std::vector<Item> items_;
    model::FeedSelection selection_;
    model::FeedSelection highlighted_;
    std::function<void(model::FeedSelection)> selected_;
    std::function<void(model::FeedSelection)> hovered_;
    QScrollArea* scroll_{};
    QWidget* content_{};
    QHBoxLayout* row_{};
    QToolButton* left_{};
    QToolButton* right_{};
};

}
