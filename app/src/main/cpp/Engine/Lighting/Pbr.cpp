#include "Engine/Lighting/Pbr.h"

#include <algorithm>
#include <cmath>

namespace EnginePreview::EngineCore::Lighting {
namespace {

constexpr float kPi = 3.14159265358979323846f;
constexpr float kMinimumRoughness = 0.04f;

float ClampFinite(float value, float minimum, float maximum, float fallback) noexcept {
    return std::isfinite(value) ? std::clamp(value, minimum, maximum) : fallback;
}

Math::Vector3 Multiply(const Math::Vector3& left, const Math::Vector3& right) noexcept {
    return {left.x * right.x, left.y * right.y, left.z * right.z};
}

Math::Vector3 Saturate(const Math::Vector3& value) noexcept {
    return {std::clamp(value.x, 0.0f, 1.0f),
            std::clamp(value.y, 0.0f, 1.0f),
            std::clamp(value.z, 0.0f, 1.0f)};
}

}  // namespace

Math::Vector3 EvaluateMetallicRoughness(const Math::Vector3& baseColor,
                                        float metallic,
                                        float roughness,
                                        const Math::Vector3& normal,
                                        const Math::Vector3& viewDirection,
                                        const Math::Vector3& lightDirection,
                                        const Math::Vector3& incidentRadiance) noexcept {
    const Math::Vector3 n = normal.Normalized();
    const Math::Vector3 v = viewDirection.Normalized();
    const Math::Vector3 l = lightDirection.Normalized();
    const Math::Vector3 halfVector = (v + l).Normalized();
    const float nDotV = std::max(n.Dot(v), 0.0f);
    const float nDotL = std::max(n.Dot(l), 0.0f);
    const float nDotH = std::max(n.Dot(halfVector), 0.0f);
    const float vDotH = std::max(v.Dot(halfVector), 0.0f);
    if (nDotV <= 0.0f || nDotL <= 0.0f) {
        return {};
    }

    const float metal = ClampFinite(metallic, 0.0f, 1.0f, 0.0f);
    const float rough = ClampFinite(roughness, kMinimumRoughness, 1.0f, 0.5f);
    const float alpha = rough * rough;
    const float alphaSquared = alpha * alpha;
    const float denominator = nDotH * nDotH * (alphaSquared - 1.0f) + 1.0f;
    const float distribution = alphaSquared /
        std::max(kPi * denominator * denominator, 1.0e-6f);
    const float smithK = (rough + 1.0f) * (rough + 1.0f) * 0.125f;
    const auto geometrySchlick = [smithK](float nDotDirection) {
        return nDotDirection /
               std::max(nDotDirection * (1.0f - smithK) + smithK, 1.0e-5f);
    };
    const float geometry = geometrySchlick(nDotV) * geometrySchlick(nDotL);

    const Math::Vector3 f0 = Math::Vector3{0.04f, 0.04f, 0.04f} * (1.0f - metal) +
                             baseColor * metal;
    const float fresnelFactor = std::pow(1.0f - vDotH, 5.0f);
    const Math::Vector3 fresnel = f0 + (Math::Vector3{1.0f, 1.0f, 1.0f} - f0) * fresnelFactor;
    const Math::Vector3 specular = fresnel *
        (distribution * geometry / std::max(4.0f * nDotV * nDotL, 1.0e-4f));
    const Math::Vector3 diffuseWeight = Math::Vector3{1.0f, 1.0f, 1.0f} - fresnel;
    const Math::Vector3 diffuse = Multiply(diffuseWeight, baseColor) *
        ((1.0f - metal) / kPi);
    return Multiply(diffuse + specular, incidentRadiance) * nDotL;
}

Math::Vector3 EvaluatePointLight(const Math::Vector3& baseColor,
                                 float metallic,
                                 float roughness,
                                 const Math::Vector3& normal,
                                 const Math::Vector3& viewDirection,
                                 const Math::Vector3& surfacePosition,
                                 const Math::Vector3& lightPosition,
                                 const Math::Vector3& lightColor,
                                 float intensity,
                                 float range) noexcept {
    const Math::Vector3 toLight = lightPosition - surfacePosition;
    const float distanceSquared = toLight.LengthSquared();
    if (!std::isfinite(distanceSquared) || distanceSquared <= 1.0e-8f ||
        !std::isfinite(intensity) || intensity <= 0.0f ||
        !std::isfinite(range) || range <= 0.0f) {
        return {};
    }
    const float distance = std::sqrt(distanceSquared);
    const float normalizedDistance = std::clamp(distance / range, 0.0f, 1.0f);
    const float falloff = 1.0f - normalizedDistance * normalizedDistance *
                                   normalizedDistance * normalizedDistance;
    const float attenuation = falloff * falloff / std::max(distanceSquared, 0.01f);
    const Math::Vector3 radiance = lightColor * (intensity * attenuation);
    return EvaluateMetallicRoughness(baseColor, metallic, roughness, normal,
                                     viewDirection, toLight / distance, radiance);
}

Math::Vector3 ToneMapReinhardGamma(const Math::Vector3& linearColor, float gamma) noexcept {
    const float safeGamma = ClampFinite(gamma, 0.1f, 5.0f, 2.2f);
    const float inverseGamma = 1.0f / safeGamma;
    const Math::Vector3 nonNegative{
        std::max(std::isfinite(linearColor.x) ? linearColor.x : 0.0f, 0.0f),
        std::max(std::isfinite(linearColor.y) ? linearColor.y : 0.0f, 0.0f),
        std::max(std::isfinite(linearColor.z) ? linearColor.z : 0.0f, 0.0f),
    };
    const Math::Vector3 mapped{
        nonNegative.x / (1.0f + nonNegative.x),
        nonNegative.y / (1.0f + nonNegative.y),
        nonNegative.z / (1.0f + nonNegative.z),
    };
    return Saturate({std::pow(mapped.x, inverseGamma),
                     std::pow(mapped.y, inverseGamma),
                     std::pow(mapped.z, inverseGamma)});
}

}  // namespace EnginePreview::EngineCore::Lighting
