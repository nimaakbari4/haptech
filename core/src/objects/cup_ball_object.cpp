#ifndef C_ENABLE_FRANKA_DEVICE_SUPPORT
#define C_ENABLE_FRANKA_DEVICE_SUPPORT
#endif
#include "cup_ball_object.h"
#include "../simulation_manager.h"
#include "../nima_reaching_task.h"
#include "devices/CFrankaDevices.h"

#include <array>
#include <limits>
#include <mutex>
#include <stdexcept>

namespace {
std::mutex task_mutex;
CupBallObject* active = nullptr;
// The on-screen profile is a symbol. The cart-pendulum dynamics have their own length.
constexpr double display_track_radius_m = 0.009;
constexpr double display_ball_to_track_ratio = 1.0 / 6.0;
constexpr double bazzi_display_ball_to_track_ratio = 1.0 / 3.0;

void buildCup(cMesh& mesh, double track_radius, double ball_radius, double stroke, bool bazzi) {
    constexpr int segments = 40;
    const double inner = track_radius + ball_radius;
    const double extent = bazzi ? cup_ball::pi / 2.0 :
        cup_ball::rim_angle_rad + std::asin(ball_radius / inner);
    const auto point = [inner](double radius, double angle) {
        return cVector3d(0.0, radius * std::sin(angle), inner - radius * std::cos(angle));
    };
    for (int i = 0; i < segments; ++i) {
        const double a = -extent + 2.0 * extent * i / segments;
        const double b = -extent + 2.0 * extent * (i + 1) / segments;
        const auto inner_a = point(inner, a);
        const auto inner_b = point(inner, b);
        const auto outer_a = point(inner + stroke, a);
        const auto outer_b = point(inner + stroke, b);
        mesh.newTriangle(inner_a, outer_a, outer_b);
        mesh.newTriangle(inner_a, outer_b, inner_b);
    }
    mesh.computeAllNormals();
    mesh.setUseCulling(false);
}

double number(const std::map<std::string, std::string>& params, const char* key,
              double fallback, double low, double high) {
    const auto item = params.find(key);
    if (item == params.end()) {
        return fallback;
    }
    std::size_t used = 0;
    const double value = std::stod(item->second, &used);
    if (used != item->second.size() || !std::isfinite(value) || value < low || value > high) {
        throw std::invalid_argument(std::string("Invalid cup-and-ball parameter: ") + key);
    }
    return value;
}
}

CupBallObject::~CupBallObject() {
    std::lock_guard<std::mutex> lock(task_mutex);
    if (active == this) {
        active = nullptr;
    }
}

cGenericObject* CupBallObject::createObject(const std::map<std::string, std::string>& params,
                                           double x, double y, double z,
                                           double r, double g, double b) {
    const auto& sim = SimulationManager::simContext;
    if (!std::dynamic_pointer_cast<cFrankaDevice>(sim.hapticDevice)) {
        throw std::invalid_argument("Cup-and-ball requires a Franka device");
    }
    const double scale = sim.tool->getWorkspaceScaleFactor();
    if (!std::isfinite(scale) || scale <= 0.0) {
        throw std::invalid_argument("Invalid cup-and-ball workspace scale");
    }

    auto& p = pendulum_.parameters;
    p.bazzi_model = number(params, "bazzi_model", 0.0, 0.0, 1.0) == 1.0;
    p.length_m = number(params, "length_m", p.length_m, 0.05, 0.50);
    p.ball_mass_kg = number(params, "ball_mass_kg", p.ball_mass_kg, 0.01, 2.0);
    p.cup_mass_kg = number(params, "cup_mass_kg", p.cup_mass_kg, 0.0, 2.0);
    p.angular_damping_s_inv = number(params, "angular_damping_s_inv", p.angular_damping_s_inv, 0.0, 10.0);
    p.acceleration_filter_s = number(params, "acceleration_filter_s", p.acceleration_filter_s, 0.005, 0.20);
    p.feedback_gain = number(params, "feedback_gain", p.feedback_gain, 0.0, 1.0);
    p.force_cap_n = number(params, "force_cap_n", p.force_cap_n, 0.1, std::numeric_limits<double>::max());
    p.slew_n_s = number(params, "slew_n_s", p.slew_n_s, 1.0, 40.0);

    if (p.bazzi_model && (p.length_m != cup_ball::bazzi_length_m ||
        p.ball_mass_kg != cup_ball::bazzi_ball_mass_kg || p.cup_mass_kg != cup_ball::bazzi_cup_mass_kg ||
        p.angular_damping_s_inv != 0.0)) {
        throw std::invalid_argument("Bazzi cup-and-ball requires the published masses, length and zero damping");
    }

    std::lock_guard<std::mutex> lock(task_mutex);
    if (active) {
        throw std::invalid_argument("Only one cup-and-ball object is supported per trial");
    }
    auto root = std::make_unique<cGenericObject>();
    root->setLocalPos(x, y, z);

    const double stroke_m = p.bazzi_model ? 0.003 : 0.0005;
    const double ballRatio = p.bazzi_model ? bazzi_display_ball_to_track_ratio : display_ball_to_track_ratio;
    const double radius_m = p.bazzi_model
        ? (cup_ball::bazzi_cup_width_m / 2.0 - stroke_m) / (1.0 + ballRatio)
        : display_track_radius_m;
    const double displayScale = scale * (p.bazzi_model ? 1.3 : 1.0);
    scene_length_ = radius_m * displayScale;
    const double ball_radius = scene_length_ * ballRatio;
    auto* cup = new cMesh();
    buildCup(*cup, scene_length_, ball_radius, stroke_m * displayScale, p.bazzi_model);
    cup->m_material->m_ambient.set(r, g, b);
    cup->m_material->m_diffuse.set(r, g, b);
    if (p.bazzi_model) {
        cup->m_material->m_emission.set(0.80 * r, 0.80 * g, 0.80 * b);
        // Keep the flat arc ahead of the guide line when the cup is on it.
        cup->setLocalPos(0.001 * scale, 0.0, 0.0);
    }
    root->addChild(cup);

    auto* ball = new cMesh();
    cCreateSphere(ball, ball_radius);
    if (p.bazzi_model) {
        ball->m_material->setWhite();
        ball->m_material->m_emission.set(0.80, 0.80, 0.80);
    } else {
        ball->m_material->m_ambient.set(0.95, 0.57, 0.18);
        ball->m_material->m_diffuse.set(0.95, 0.57, 0.18);
    }
    ball->setLocalPos(0, 0, ball_radius);
    root->addChild(ball);
    ball_ = ball;

    root->setHapticEnabled(false, true);
    active = this;
    return root.release();
}

void CupBallObject::updatePhysics(cGenericObject* object, double) {
    cVector3d scene_position;
    double angle;
    {
        std::lock_guard<std::mutex> lock(task_mutex);
        if (!running_) {
            return;
        }
        scene_position = scene_position_;
        const double visualGain = pendulum_.parameters.bazzi_model ? cup_ball::bazzi_visual_angle_gain : 1.0;
        angle = visualGain * sample_.ball.angle_rad;
    }
    object->setLocalPos(scene_position);
    const double ballRatio = pendulum_.parameters.bazzi_model
        ? bazzi_display_ball_to_track_ratio : display_ball_to_track_ratio;
    ball_->setLocalPos(0.0, scene_length_ * std::sin(angle),
                      scene_length_ * (ballRatio + 1.0 - std::cos(angle)));
}

void CupBallObject::setRunning(bool running) {
    const bool waitsForGo = running && NimaReachingTask::active();
    std::lock_guard<std::mutex> lock(task_mutex);
    if (!active || active->running_ == running) {
        return;
    }
    auto* tool = SimulationManager::simContext.tool;
    if (tool) {
        if (running) {
            active->tool_was_visible_ = tool->getShowEnabled();
            active->image_was_visible_ = tool->m_image && tool->m_image->getShowEnabled();
            tool->setShowEnabled(false, false);
            if (tool->m_image) {
                tool->m_image->setShowEnabled(false, false);
            }
        } else {
            tool->setShowEnabled(active->tool_was_visible_, false);
            if (tool->m_image) {
                tool->m_image->setShowEnabled(active->image_was_visible_, false);
            }
        }
    }
    active->running_ = running;
    active->waits_for_go_ = waitsForGo;
}

bool CupBallObject::applyHaptics(cGenericTool& tool, const cGenericHapticDevicePtr& device,
                                double dt, bool movementActive, bool returning, bool resumed) {
    std::lock_guard<std::mutex> lock(task_mutex);
    if (!active || (!active->running_ && active->pendulum_.command_n == 0.0)) {
        return false;
    }
    auto& task = *active;
    auto& model = task.pendulum_;
    task.scene_position_ = tool.getDeviceGlobalPos();
    const bool timingValid = std::isfinite(dt) && dt > 0.0 && dt <= 0.050;
    if (!task.running_ || (task.waits_for_go_ && !movementActive) ||
        returning || task.failure_reason_ || resumed) {
        task.have_velocity_ = false;
        task.valid_ = false;
        if (returning || resumed || !timingValid) {
            model.command_n = 0.0;
            task.sample_.ball = {};
        } else {
            model.release(dt);
        }
        tool.setDeviceGlobalForce(cVector3d(0, model.command_n, 0));
        return true;
    }
    if (!timingValid) {
        task.failure_reason_ = "Haptics interval outside (0, 50] ms while rendering";
        task.have_velocity_ = false;
        task.valid_ = false;
        model.command_n = 0.0;
        tool.setDeviceGlobalForce(cVector3d(0, 0, 0));
        return true;
    }

    const auto franka = std::dynamic_pointer_cast<cFrankaDevice>(device);
    std::array<double, 7> joints;
    Sample next;
    if (!franka || !franka->nimaReadState(joints, next.position, next.velocity,
                                        &next.external_force, &next.angular_velocity) ||
        !std::isfinite(next.position.y()) || !std::isfinite(next.velocity.y())) {
        task.failure_reason_ = "Franka position or velocity unavailable or invalid";
        task.have_velocity_ = false;
        task.valid_ = false;
        model.command_n = 0.0;
        tool.setDeviceGlobalForce(cVector3d(0, 0, 0));
        return true;
    }

    double acceleration = model.acceleration_m_s2;
    if (task.have_velocity_) {
        const double input = (next.velocity.y() - task.previous_velocity_) / dt;
        const double weight = -std::expm1(-dt / model.parameters.acceleration_filter_s);
        acceleration += weight * (input - acceleration);
    } else {
        model.state = {};
        acceleration = 0.0;
    }
    task.previous_velocity_ = next.velocity.y();
    task.have_velocity_ = true;
    const int steps = static_cast<int>(std::ceil(dt / 0.002));
    for (int step = 0; step < steps; ++step) {
        model.step(dt / steps, acceleration);
        next.force_limited = next.force_limited || model.force_limited;
        next.slew_limited = next.slew_limited || model.slew_limited;
    }

    if (!std::isfinite(model.ideal_force_n) || !std::isfinite(model.command_n)) {
        task.failure_reason_ = "Nonfinite simulated cup-and-ball force";
        task.valid_ = false;
        model.command_n = 0.0;
        tool.setDeviceGlobalForce(cVector3d(0, 0, 0));
        return true;
    }

    next.time_s = task.sample_.time_s + dt;
    next.dt_s = dt;
    next.ball = model.state;
    next.acceleration_m_s2 = acceleration;
    next.ideal_force_n = model.ideal_force_n;
    next.command_n = model.command_n;
    task.sample_ = next;
    task.valid_ = true;
    tool.setDeviceGlobalForce(cVector3d(0, next.command_n, 0));
    return true;
}

const char* CupBallObject::failureReason() {
    std::lock_guard<std::mutex> lock(task_mutex);
    return active ? active->failure_reason_ : nullptr;
}

bool CupBallObject::readSample(Sample& sample) {
    std::lock_guard<std::mutex> lock(task_mutex);
    if (!active || !active->valid_) {
        return false;
    }
    sample = active->sample_;
    return true;
}
