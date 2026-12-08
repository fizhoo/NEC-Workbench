#pragma once

#include "model/AntennaModel.h"
#include "model/Point3D.h"

#include <optional>

namespace necwb::model {

// The axis-aligned box around every wire path point (arcs and helices included) and every
// surface-patch corner; none for a model with neither.
struct ModelBounds {
    Point3D minimum;
    Point3D maximum;
};

[[nodiscard]] auto modelBounds(const AntennaModel& model) -> std::optional<ModelBounds>;

}
