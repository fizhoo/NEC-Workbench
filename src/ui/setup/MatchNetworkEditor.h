#pragma once

#include "model/FeedChain.h"

#include <QString>
#include <QWidget>

#include <functional>
#include <optional>
#include <vector>

class QComboBox;
class QDoubleSpinBox;
class QFormLayout;
class QLabel;
class QListWidget;
class QToolButton;

namespace necwb::ui {

// "Shunt C 120 pF · Q 500", "Series line 3.2 m RG-213".
[[nodiscard]] auto matchElementText(const model::MatchElement& element) -> QString;

// The matching network on the Feed page: its parts as a short list, numbered as the Smith chart
// numbers their paths, from the antenna toward the radio (the feedpoint end's parts first), and
// the selected part's fields below. + adds a part after the selected one, at its place; −
// removes it; ↑ and ↓ move it past a part at the same place (the same end, or the same distance
// along the line). The balun is not among them: the Feed page has its own fields for it.
class MatchNetworkEditor final : public QWidget {
public:
    explicit MatchNetworkEditor(QWidget* parent = nullptr);

    [[nodiscard]] auto elements() const -> const std::vector<model::MatchElement>& { return elements_; }
    // Keeps the selected row where it can; parts that read the same keep the list as it is and
    // take the new ones' ids.
    void setElements(std::vector<model::MatchElement> elements);
    // Lengths in feet rather than meters.
    void setFeet(bool feet);
    // The main line's length, or nothing without a line: a part along it shows how far it is
    // from the radio, or where it is worked out when it cannot be where it is asked to be.
    void setLineLength(std::optional<double> meters);
    // Called at every change, with whether to write it now (a choice, or a part added, removed
    // or moved) or once editing pauses.
    void setChangedCallback(std::function<void(bool now)> callback);

private:
    void add(model::MatchKind kind);
    void remove();
    void move(int step);
    void placePicked();
    void lineTypePicked();
    void fieldsEdited();
    void showList();
    void showSelected();
    void showDistanceNote();
    void changed(bool now);
    [[nodiscard]] auto selected() const -> int;

    std::vector<model::MatchElement> elements_;
    bool feet_{};
    std::optional<double> lineLength_;
    bool updating_{};
    std::function<void(bool)> changed_;
    QListWidget* list_{};
    QToolButton* remove_{};
    QToolButton* up_{};
    QToolButton* down_{};
    QFormLayout* form_{};
    QComboBox* place_{};
    QWidget* distanceRow_{};
    QDoubleSpinBox* distance_{};
    QLabel* distanceNote_{};
    QDoubleSpinBox* value_{};
    QDoubleSpinBox* q_{};
    QComboBox* line_{};
    QDoubleSpinBox* length_{};
    QDoubleSpinBox* lineImpedance_{};
    QDoubleSpinBox* velocityFactor_{};
    QDoubleSpinBox* loss_{};
};

}
