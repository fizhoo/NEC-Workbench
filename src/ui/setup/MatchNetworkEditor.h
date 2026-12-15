#pragma once

#include "model/FeedChain.h"

#include <QString>
#include <QWidget>

#include <functional>
#include <vector>

class QComboBox;
class QDoubleSpinBox;
class QFormLayout;
class QListWidget;
class QToolButton;

namespace necwb::ui {

// "Shunt C 120 pF · Q 500", "Series line 3.2 m RG-213".
[[nodiscard]] auto matchElementText(const model::MatchElement& element) -> QString;

// The matching network on the Feed page: its parts as a short list, numbered as the Smith chart
// numbers their paths, from the antenna toward the radio (the feedpoint end's parts first), and
// the selected part's fields below. + adds a part after the selected one, at its end; − removes
// it; ↑ and ↓ move it within its end.
class MatchNetworkEditor final : public QWidget {
public:
    explicit MatchNetworkEditor(QWidget* parent = nullptr);

    [[nodiscard]] auto elements() const -> const std::vector<model::MatchElement>& { return elements_; }
    // Keeps the selected row where it can.
    void setElements(std::vector<model::MatchElement> elements);
    // Lengths in feet rather than meters.
    void setFeet(bool feet);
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
    void changed(bool now);
    [[nodiscard]] auto selected() const -> int;

    std::vector<model::MatchElement> elements_;
    bool feet_{};
    bool updating_{};
    std::function<void(bool)> changed_;
    QListWidget* list_{};
    QToolButton* remove_{};
    QToolButton* up_{};
    QToolButton* down_{};
    QFormLayout* form_{};
    QComboBox* place_{};
    QDoubleSpinBox* value_{};
    QDoubleSpinBox* q_{};
    QComboBox* line_{};
    QDoubleSpinBox* length_{};
    QDoubleSpinBox* lineImpedance_{};
    QDoubleSpinBox* velocityFactor_{};
    QDoubleSpinBox* loss_{};
};

}
