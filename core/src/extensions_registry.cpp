#include "extensions_registry.h"
#include "objects/cup_ball_object.h"
#include "nima_reaching_task.h"
#include <iostream>

bool ExtensionsRegistry::registered_ = false;

void ExtensionsRegistry::registerAllExtensions() {
    if (registered_) {
        return;
    }
    
    // Register custom objects
    
    // Register SpringObject
    registerCustomObject("spring", []() -> std::unique_ptr<CustomObjectInterface> {
        return std::make_unique<SpringObject>();
    });
    
    // Register CupObject
    registerCustomObject("cup", []() -> std::unique_ptr<CustomObjectInterface> {
        return std::make_unique<CupObject>();
    });
    
    registerCustomObject("cup_ball", [] {
        return std::make_unique<CupBallObject>();
    });

    // Register built-in objects as custom objects
    registerCustomObject("sphere", []() -> std::unique_ptr<CustomObjectInterface> {
        return std::make_unique<SphereObject>();
    });
    
    registerCustomObject("box", []() -> std::unique_ptr<CustomObjectInterface> {
        return std::make_unique<BoxObject>();
    });
    
    registerCustomObject("cylinder", []() -> std::unique_ptr<CustomObjectInterface> {
        return std::make_unique<CylinderObject>();
    });
    
    registerCustomObject("ball", []() -> std::unique_ptr<CustomObjectInterface> {
        return std::make_unique<BallObject>();
    });
    
    registerCustomObject("torus", []() -> std::unique_ptr<CustomObjectInterface> {
        return std::make_unique<TorusObject>();
    });
    
    registerCustomObject("ellipsoid", []() -> std::unique_ptr<CustomObjectInterface> {
        return std::make_unique<EllipsoidObject>();
    });
    
    registerCustomObject("line", []() -> std::unique_ptr<CustomObjectInterface> {
        return std::make_unique<LineObject>();
    });

    registerCustomObject("pong_ball", []() -> std::unique_ptr<CustomObjectInterface> {
        return std::make_unique<PongBallObject>();
    });

    registerCustomObject("pong_paddle", []() -> std::unique_ptr<CustomObjectInterface> {
        return std::make_unique<PongPaddleObject>();
    });
    
    // Register trial end conditions
    std::cout << "[ExtensionsRegistry] Registering trial end conditions..." << std::endl;
    registerTrialCondition("time", [](std::map<std::string, std::string>& params, bool success, int priority) -> std::unique_ptr<TrialConditionInterface> {
        return std::make_unique<TimeCondition>(params, success, priority);
    });

    registerTrialCondition("position", [](std::map<std::string, std::string>& params, bool success, int priority) -> std::unique_ptr<TrialConditionInterface> {
        return std::make_unique<PositionCondition>(params, success, priority);
    });
    
    registerTrialCondition("velocity", [](std::map<std::string, std::string>& params, bool success, int priority) -> std::unique_ptr<TrialConditionInterface> {
        return std::make_unique<VelocityCondition>(params, success, priority);
    });
    
    registerTrialCondition("nima_reaching", [](std::map<std::string,std::string>& params,bool success,int priority) -> std::unique_ptr<TrialConditionInterface> {
        return std::make_unique<NimaReachingCondition>(params,success,priority);
    });

    // Aliases for common config names
    registerTrialCondition("reach_target", [](std::map<std::string, std::string>& params, bool success, int priority) -> std::unique_ptr<TrialConditionInterface> {
        // Map 'target_distance' -> 'tolerance' for PositionCondition
        auto tolIt = params.find("target_distance");
        if (tolIt != params.end()) {
            params["tolerance"] = tolIt->second;
        }
        return std::make_unique<PositionCondition>(params, success, priority);
    });
    registerTrialCondition("time_limit", [](std::map<std::string, std::string>& params, bool success, int priority) -> std::unique_ptr<TrialConditionInterface> {
        // Map 'max_time' -> 'duration_seconds' for TimeCondition
        auto maxIt = params.find("max_time");
        if (maxIt != params.end()) {
            params["duration_seconds"] = maxIt->second;
        }
        return std::make_unique<TimeCondition>(params, success, priority);
    });
    
    // TODO: Researchers can add their own extensions here
    // Example:
    // CustomObjectRegistry::registerType("my_object", []() -> std::unique_ptr<CustomObjectInterface> {
    //     return std::make_unique<MyCustomObject>();
    // });
    // TrialConditionRegistry::registerCondition("my_condition", [](std::map<std::string, std::string>& params, bool success, int priority) -> std::unique_ptr<TrialConditionInterface> {
    //     return std::make_unique<MyCondition>(params, success, priority);
    // });
    
    registered_ = true;
}

void ExtensionsRegistry::registerCustomObject(const std::string& typeName, 
                                             std::function<std::unique_ptr<CustomObjectInterface>()> creator) {
    CustomObjectRegistry::registerType(typeName, creator);
}

void ExtensionsRegistry::registerTrialCondition(const std::string& typeName, 
                                             TrialConditionRegistry::ConditionCreator creator) {
    TrialConditionRegistry::registerCondition(typeName, creator);
}
