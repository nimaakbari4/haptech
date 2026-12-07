#pragma once

#include <algorithm>
#include <cmath>

namespace cup_ball {

constexpr double gravity = 9.81;
constexpr double pi = 3.14159265358979323846;
constexpr double bazzi_length_m = 0.50;
constexpr double bazzi_ball_mass_kg = 1.10;
constexpr double bazzi_cup_mass_kg = 1.90;
constexpr double bazzi_cup_width_m = 0.023;
constexpr double bazzi_visual_angle_gain = 3.0;
constexpr double rim_angle_rad = 0.9599310885968813; // 55 degrees

struct Parameters {
    double length_m = 0.20;
    double ball_mass_kg = 0.20;
    double cup_mass_kg = 0.10;
    double angular_damping_s_inv = 0.5;
    double acceleration_filter_s = 0.025;
    double feedback_gain = 1.0;
    double force_cap_n = 3.0;
    double slew_n_s = 20.0;
    bool bazzi_model = false;
};

struct State {
    double angle_rad = 0.0;
    double angular_velocity_rad_s = 0.0;
};

class Pendulum {
public:
    Parameters parameters;
    State state;
    double acceleration_m_s2 = 0.0;
    double ideal_force_n = 0.0;
    double required_user_force_n = 0.0;
    double command_n = 0.0;
    bool force_limited = false;
    bool slew_limited = false;

    void step(double dt, double acceleration) {
        acceleration_m_s2 = acceleration;
        const State k1 = derivative(state, acceleration);
        const State k2 = derivative(advance(state, k1, dt / 2), acceleration);
        const State k3 = derivative(advance(state, k2, dt / 2), acceleration);
        const State k4 = derivative(advance(state, k3, dt), acceleration);
        state.angle_rad += dt / 6 * (k1.angle_rad + 2 * k2.angle_rad + 2 * k3.angle_rad + k4.angle_rad);
        state.angular_velocity_rad_s += dt / 6 * (k1.angular_velocity_rad_s +
            2 * k2.angular_velocity_rad_s + 2 * k3.angular_velocity_rad_s + k4.angular_velocity_rad_s);

        // A dissipative rim stop keeps the ball on the circular track.
        if (!parameters.bazzi_model && std::abs(state.angle_rad) >= rim_angle_rad) {
            state.angle_rad = std::clamp(state.angle_rad, -rim_angle_rad, rim_angle_rad);
            if (state.angle_rad * state.angular_velocity_rad_s > 0.0) {
                state.angular_velocity_rad_s = 0.0;
            }
        }

        const double angle = state.angle_rad;
        const double omega = state.angular_velocity_rad_s;
        const double alpha = derivative(state, acceleration).angular_velocity_rad_s;
        // Bazzi Eq. (1): (mc + mp) * cup_acceleration = F_user + F_ball.
        // From a measured cup trajectory, compute the term rendered by their robot.
        const double ball_force = parameters.ball_mass_kg * parameters.length_m *
            (omega * omega * std::sin(angle) - alpha * std::cos(angle));
        required_user_force_n = (parameters.cup_mass_kg + parameters.ball_mass_kg) *
            acceleration - ball_force;
        ideal_force_n = parameters.bazzi_model ? ball_force : -required_user_force_n;
        updateCommand(dt, parameters.feedback_gain * ideal_force_n);
    }

    void release(double dt) { updateCommand(dt, 0.0); }

private:
    State derivative(State s, double acceleration) const {
        const double alpha =
            -(gravity * std::sin(s.angle_rad) + acceleration * std::cos(s.angle_rad)) /
                parameters.length_m - parameters.angular_damping_s_inv * s.angular_velocity_rad_s;
        if (!parameters.bazzi_model && std::abs(s.angle_rad) >= rim_angle_rad && s.angular_velocity_rad_s == 0.0 &&
            s.angle_rad * alpha > 0.0) {
            return {};
        }
        return {s.angular_velocity_rad_s, alpha};
    }

    static State advance(State state, State derivative, double dt) {
        return {state.angle_rad + dt * derivative.angle_rad,
            state.angular_velocity_rad_s + dt * derivative.angular_velocity_rad_s};
    }

    void updateCommand(double dt, double target) {
        const double bounded = std::clamp(target, -parameters.force_cap_n, parameters.force_cap_n);
        const double step = dt * parameters.slew_n_s;
        const double delta = bounded - command_n;
        force_limited = bounded != target;
        slew_limited = std::abs(delta) > step;
        command_n += std::clamp(delta, -step, step);
    }
};

} // namespace cup_ball
