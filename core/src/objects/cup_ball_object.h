#pragma once

#include "custom_object_interface.h"
#include "../cup_ball/pendulum.h"

class CupBallObject : public CustomObjectInterface {
public:
    struct Sample {
        double time_s = 0.0;
        double dt_s = 0.0;
        cVector3d position{0, 0, 0};
        cVector3d velocity{0, 0, 0};
        cVector3d external_force{0, 0, 0};
        cVector3d angular_velocity{0, 0, 0};
        cup_ball::State ball;
        double acceleration_m_s2 = 0.0;
        double ideal_force_n = 0.0;
        double command_n = 0.0;
        bool force_limited = false;
        bool slew_limited = false;
    };

    ~CupBallObject() override;
    cGenericObject* createObject(const std::map<std::string, std::string>& params,
                                double x, double y, double z, double r, double g, double b) override;
    void updatePhysics(cGenericObject* object, double deltaTime) override;
    std::string getTypeName() const override { return "cup_ball"; }

    static void setRunning(bool running);
    static bool applyHaptics(cGenericTool& tool, const cGenericHapticDevicePtr& device,
                             double dt, bool movementActive, bool returning, bool resumed);
    static bool readSample(Sample& sample);
    static const char* failureReason();

private:
    cup_ball::Pendulum pendulum_;
    Sample sample_;
    cGenericObject* ball_ = nullptr;
    double scene_length_ = 0.0;
    bool tool_was_visible_ = true;
    bool image_was_visible_ = true;
    cVector3d scene_position_{0, 0, 0};
    double previous_velocity_ = 0.0;
    bool have_velocity_ = false;
    bool running_ = false;
    bool valid_ = false;
    bool waits_for_go_ = false;
    const char* failure_reason_ = nullptr;
};
