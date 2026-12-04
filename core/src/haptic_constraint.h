#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <stdexcept>
#include <string_view>

class HapticConstraint {
public:
    using Vector = std::array<double, 3>;
    static constexpr double defaultStiffness = 200.0;

    HapticConstraint(std::string_view kind, Vector origin, Vector axis,
                     double stiffness = defaultStiffness)
        : kind_(parseKind(kind)), origin_(origin), axis_(axis), stiffness_(stiffness) {
        if (!finite(origin_) || !std::isfinite(stiffness_) || stiffness_ < 0.0) {
            throw std::invalid_argument("expected finite position and nonnegative stiffness_n_m");
        }
        if (kind_ != Kind::Point) {
            const double length = std::hypot(axis_[0], axis_[1], axis_[2]);
            if (!std::isfinite(length) || length == 0.0) {
                throw std::invalid_argument("expected a finite nonzero direction or normal");
            }
            for (double& component : axis_) {
                component /= length;
            }
        }
    }

    Vector forceAt(const Vector& position) const {
        if (!finite(position)) {
            return {};
        }
        Vector offset{};
        for (std::size_t i = 0; i < offset.size(); ++i) {
            offset[i] = position[i] - origin_[i];
        }
        double projection = offset[0] * axis_[0] + offset[1] * axis_[1] + offset[2] * axis_[2];
        Vector force{};
        for (std::size_t i = 0; i < force.size(); ++i) {
            switch (kind_) {
                case Kind::Point: force[i] = -stiffness_ * offset[i]; break;
                case Kind::Line: force[i] = -stiffness_ * (offset[i] - projection * axis_[i]); break;
                case Kind::Plane: force[i] = -stiffness_ * projection * axis_[i]; break;
                case Kind::Wall: force[i] = -stiffness_ * std::min(0.0, projection) * axis_[i]; break;
            }
        }
        return finite(force) ? force : Vector{};
    }

private:
    enum class Kind { Point, Line, Plane, Wall };

    static Kind parseKind(std::string_view kind) {
        if (kind == "point") return Kind::Point;
        if (kind == "line") return Kind::Line;
        if (kind == "plane") return Kind::Plane;
        if (kind == "wall") return Kind::Wall;
        throw std::invalid_argument("expected kind point, line, plane, or wall");
    }

    static bool finite(const Vector& vector) {
        return std::all_of(vector.begin(), vector.end(),
                           [](double value) { return std::isfinite(value); });
    }

    Kind kind_;
    Vector origin_;
    Vector axis_;
    double stiffness_;
};
