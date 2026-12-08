#include "model/ModelBounds.h"

#include "model/WireGeometry.h"

#include <algorithm>

namespace necwb::model {

auto modelBounds(const AntennaModel& model) -> std::optional<ModelBounds>
{
    std::optional<ModelBounds> bounds;
    const auto include = [&bounds](const Point3D& point) {
        if (!bounds) {
            bounds = ModelBounds{point, point};
            return;
        }
        auto& [low, high] = *bounds;
        low = {std::min(low.x, point.x), std::min(low.y, point.y), std::min(low.z, point.z)};
        high = {std::max(high.x, point.x), std::max(high.y, point.y), std::max(high.z, point.z)};
    };
    for (const auto& wire : model.wires())
        for (auto index = std::size_t{}; index < wirePathPointCount(wire); ++index)
            include(wirePathPoint(wire, index));
    for (const auto& patch : model.surfacePatches())
        for (const auto& point : patch.corners) include(point);
    return bounds;
}

}
