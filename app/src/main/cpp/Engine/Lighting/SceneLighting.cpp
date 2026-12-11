#include "Engine/Lighting/SceneLighting.h"

namespace EnginePreview::EngineCore::Lighting {

bool SceneLighting::AddDirectionalLight(const DirectionalLight& light) noexcept {
    if (directionalCount_ >= directional_.size()) {
        return false;
    }
    directional_[directionalCount_++] = light;
    return true;
}

bool SceneLighting::AddPointLight(const PointLight& light) noexcept {
    if (pointCount_ >= points_.size()) {
        return false;
    }
    points_[pointCount_++] = light;
    return true;
}

bool SceneLighting::AddSpotLight(const SpotLight& light) noexcept {
    if (spotCount_ >= spots_.size()) {
        return false;
    }
    spots_[spotCount_++] = light;
    return true;
}

void SceneLighting::ClearLights() noexcept {
    directionalCount_ = 0;
    pointCount_ = 0;
    spotCount_ = 0;
}

}  // namespace EnginePreview::EngineCore::Lighting
