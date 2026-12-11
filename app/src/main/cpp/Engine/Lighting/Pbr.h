#pragma once

#include "Engine/Core/Math/Vector3.h"

namespace EnginePreview::EngineCore::Lighting {

// CPU reference for the renderer's compact GGX metallic-roughness BRDF. It is
// intentionally small enough for deterministic host tests and tool previews.
Math::Vector3 EvaluateMetallicRoughness(const Math::Vector3& baseColor,
                                        float metallic,
                                        float roughness,
                                        const Math::Vector3& normal,
                                        const Math::Vector3& viewDirection,
                                        const Math::Vector3& lightDirection,
                                        const Math::Vector3& incidentRadiance) noexcept;

Math::Vector3 EvaluatePointLight(const Math::Vector3& baseColor,
                                 float metallic,
                                 float roughness,
                                 const Math::Vector3& normal,
                                 const Math::Vector3& viewDirection,
                                 const Math::Vector3& surfacePosition,
                                 const Math::Vector3& lightPosition,
                                 const Math::Vector3& lightColor,
                                 float intensity,
                                 float range) noexcept;

Math::Vector3 ToneMapReinhardGamma(const Math::Vector3& linearColor,
                                   float gamma = 2.2f) noexcept;

}  // namespace EnginePreview::EngineCore::Lighting
