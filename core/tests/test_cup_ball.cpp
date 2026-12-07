#include "../src/cup_ball/pendulum.h"

#include <cassert>
#include <cmath>
#include <iostream>

int main() {
    constexpr double dt = 0.001;
    cup_ball::Pendulum model;
    model.step(dt, 0.0);
    assert(model.state.angle_rad == 0.0 && model.command_n == 0.0);

    // A stationary undamped pivot gives the small-angle analytical period.
    model.parameters.angular_damping_s_inv = 0.0;
    model.state.angle_rad = 0.01;
    const double period = 2.0 * std::acos(-1.0) *
        std::sqrt(model.parameters.length_m / cup_ball::gravity);
    const int full_steps = static_cast<int>(period / dt);
    for (int i = 0; i < full_steps; ++i) {
        model.step(dt, 0.0);
    }
    model.step(period - full_steps * dt, 0.0);
    assert(std::abs(model.state.angle_rad - 0.01) < 1e-7);
    assert(std::abs(model.state.angular_velocity_rad_s) < 5e-6);

    // At constant acceleration the ball settles at tan(theta) = -a/g.
    model = {};
    model.parameters.angular_damping_s_inv = 2.0;
    constexpr double acceleration = 2.0;
    for (int i = 0; i < 12000; ++i) {
        model.step(dt, acceleration);
    }
    assert(std::abs(model.state.angle_rad + std::atan(acceleration / cup_ball::gravity)) < 1e-5);
    assert(std::abs(model.ideal_force_n +
                    (model.parameters.cup_mass_kg + model.parameters.ball_mass_kg) * acceleration) < 1e-4);

    model = {};
    model.parameters.force_cap_n = 0.25;
    model.parameters.slew_n_s = 5.0;
    model.step(dt, 100.0);
    assert(model.force_limited && model.slew_limited);
    assert(std::abs(model.command_n) <= 5.0 * dt + 1e-12);
    for (int i = 0; i < 100; ++i) {
        const double previous = model.command_n;
        model.step(dt, 100.0);
        assert(std::abs(model.command_n) <= 0.25 + 1e-12);
        assert(std::abs(model.command_n - previous) <= 5.0 * dt + 1e-12);
    }
    for (int i = 0; i < 100; ++i) {
        model.release(dt);
    }
    assert(model.command_n == 0.0);

    model = {};
    model.state.angle_rad = cup_ball::rim_angle_rad - 0.001;
    model.state.angular_velocity_rad_s = 8.0;
    model.step(dt, 0.0);
    assert(model.state.angle_rad == cup_ball::rim_angle_rad);
    assert(model.state.angular_velocity_rad_s == 0.0);
    model.step(dt, -100.0);
    assert(model.state.angle_rad == cup_ball::rim_angle_rad);
    model.step(dt, 0.0);
    assert(model.state.angle_rad < cup_ball::rim_angle_rad);
    assert(model.state.angular_velocity_rad_s < 0.0);

    model = {};
    model.parameters.feedback_gain = 0.0;
    model.step(dt, 2.0);
    assert(model.ideal_force_n != 0.0 && model.command_n == 0.0);
    std::cout << "PASS: equilibrium, period, accelerated pivot, rim stops, limits, release and visual-only feedback\n";
}
