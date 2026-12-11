#version 450

struct DirectionalLightData {
    vec4 direction;
    vec4 colorIntensity;
    vec4 shadowData;
};
struct PointLightData {
    vec4 positionRange;
    vec4 colorIntensity;
    vec4 reserved;
};
struct SpotLightData {
    vec4 positionRange;
    vec4 directionInner;
    vec4 colorIntensity;
    vec4 coneParams;
};
layout(set = 0, binding = 0, std140) uniform SceneData {
    mat4 viewProjection;
    mat4 shadowViewProjection;
    vec4 cameraPosition;
    vec4 ambientColorIntensity;
    vec4 environmentColorIntensity;
    uvec4 lightCounts;
    DirectionalLightData directionalLights[4];
    PointLightData pointLights[4];
    SpotLightData spotLights[4];
} sceneData;
layout(set = 0, binding = 1) uniform sampler2D shadowMap;
layout(set = 1, binding = 0) uniform sampler2D baseColorMap;
layout(set = 1, binding = 1) uniform sampler2D normalMap;
layout(set = 1, binding = 2) uniform sampler2D metallicRoughnessMap;
layout(set = 1, binding = 3) uniform sampler2D occlusionMap;
layout(set = 1, binding = 4) uniform sampler2D environmentMap;

layout(location = 0) in vec3 worldPosition;
layout(location = 1) in vec3 worldNormal;
layout(location = 2) in vec2 textureCoordinates;
layout(location = 0) out vec4 outputColor;

layout(push_constant, std430) uniform MeshDraw {
    mat4 modelMatrix;
    vec4 normalColumn0Metallic;
    vec4 normalColumn1Roughness;
    vec4 normalColumn2Occlusion;
    vec4 baseColor;
} drawData;

const float PI = 3.14159265358979323846;
const uint MAX_LIGHTS = 4u;

vec3 FresnelSchlick(float cosine, vec3 f0) {
    return f0 + (1.0 - f0) * pow(1.0 - clamp(cosine, 0.0, 1.0), 5.0);
}

float DistributionGGX(float nDotH, float roughness) {
    float alpha = roughness * roughness;
    float alphaSquared = alpha * alpha;
    float denominator = nDotH * nDotH * (alphaSquared - 1.0) + 1.0;
    return alphaSquared / max(PI * denominator * denominator, 0.000001);
}

float GeometrySchlickGGX(float nDotDirection, float roughness) {
    float k = (roughness + 1.0) * (roughness + 1.0) * 0.125;
    return nDotDirection / max(nDotDirection * (1.0 - k) + k, 0.00001);
}

vec3 EvaluateBRDF(vec3 baseColor, float metallic, float roughness,
                  vec3 normal, vec3 viewDirection, vec3 lightDirection) {
    float nDotV = max(dot(normal, viewDirection), 0.0);
    float nDotL = max(dot(normal, lightDirection), 0.0);
    if (nDotV <= 0.0 || nDotL <= 0.0) {
        return vec3(0.0);
    }
    vec3 halfVector = normalize(viewDirection + lightDirection);
    float nDotH = max(dot(normal, halfVector), 0.0);
    float vDotH = max(dot(viewDirection, halfVector), 0.0);
    vec3 f0 = mix(vec3(0.04), baseColor, metallic);
    vec3 fresnel = FresnelSchlick(vDotH, f0);
    float distribution = DistributionGGX(nDotH, roughness);
    float geometry = GeometrySchlickGGX(nDotV, roughness) *
                     GeometrySchlickGGX(nDotL, roughness);
    vec3 specular = distribution * geometry * fresnel /
                    max(4.0 * nDotV * nDotL, 0.0001);
    vec3 diffuseWeight = (vec3(1.0) - fresnel) * (1.0 - metallic);
    vec3 diffuse = diffuseWeight * baseColor / PI;
    return (diffuse + specular) * nDotL;
}

float DirectionalShadowVisibility(vec3 position, vec3 normal, vec3 lightDirection) {
    vec4 lightClip = sceneData.shadowViewProjection * vec4(position, 1.0);
    if (lightClip.w <= 0.0) {
        return 1.0;
    }
    vec3 projected = lightClip.xyz / lightClip.w;
    if (projected.x < -1.0 || projected.x > 1.0 ||
        projected.y < -1.0 || projected.y > 1.0 ||
        projected.z < 0.0 || projected.z > 1.0) {
        return 1.0;
    }
    vec2 coordinates = projected.xy * 0.5 + 0.5;
    float bias = max(0.0010 * (1.0 - dot(normal, lightDirection)), 0.00035);
    vec2 texel = 1.0 / vec2(textureSize(shadowMap, 0));
    float visible = 0.0;
    visible += projected.z - bias <= texture(shadowMap, coordinates + texel * vec2(-0.45, -0.45)).r ? 1.0 : 0.0;
    visible += projected.z - bias <= texture(shadowMap, coordinates + texel * vec2( 0.45, -0.45)).r ? 1.0 : 0.0;
    visible += projected.z - bias <= texture(shadowMap, coordinates + texel * vec2(-0.45,  0.45)).r ? 1.0 : 0.0;
    visible += projected.z - bias <= texture(shadowMap, coordinates + texel * vec2( 0.45,  0.45)).r ? 1.0 : 0.0;
    return visible * 0.25;
}

vec3 EvaluatePointRadiance(PointLightData light, vec3 position, out vec3 lightDirection) {
    vec3 toLight = light.positionRange.xyz - position;
    float distanceToLight = length(toLight);
    lightDirection = toLight / max(distanceToLight, 0.0001);
    float range = max(light.positionRange.w, 0.001);
    float normalizedDistance = distanceToLight / range;
    float rangeFade = clamp(1.0 - normalizedDistance * normalizedDistance *
                            normalizedDistance * normalizedDistance, 0.0, 1.0);
    float attenuation = rangeFade * rangeFade /
                        max(distanceToLight * distanceToLight, 0.01);
    return light.colorIntensity.rgb * light.colorIntensity.w * attenuation;
}

vec3 EquirectangularDirection(vec3 direction) {
    vec3 d = normalize(direction);
    return vec3(atan(d.z, d.x) / (2.0 * PI) + 0.5,
                0.5 - asin(clamp(d.y, -1.0, 1.0)) / PI,
                0.0);
}

void main() {
    if (drawData.normalColumn0Metallic.w < -0.5) {
        vec3 shellNormal = normalize(worldNormal);
        vec3 shellView = normalize(sceneData.cameraPosition.xyz - worldPosition);
        float rim = pow(1.0 - clamp(dot(shellNormal, shellView), 0.0, 1.0), 2.4);
        float alpha = clamp(drawData.baseColor.a * (0.08 + 0.76 * rim), 0.0, 0.78);
        vec3 atmosphereColor = drawData.baseColor.rgb * (0.26 + 0.74 * rim);
        if (sceneData.lightCounts.w == 0u) {
            atmosphereColor = pow(max(atmosphereColor, vec3(0.0)), vec3(1.0 / 2.2));
        }
        outputColor = vec4(atmosphereColor, alpha);
        return;
    }

    vec4 albedoSample = texture(baseColorMap, textureCoordinates);
    vec4 materialSample = texture(metallicRoughnessMap, textureCoordinates);
    vec3 baseColor = max(drawData.baseColor.rgb * albedoSample.rgb, vec3(0.0));
    float metallic = clamp(drawData.normalColumn0Metallic.w * materialSample.b, 0.0, 1.0);
    float roughness = clamp(drawData.normalColumn1Roughness.w * materialSample.g, 0.04, 1.0);
    float ambientOcclusion = clamp(drawData.normalColumn2Occlusion.w * texture(occlusionMap, textureCoordinates).r,
                                   0.0, 1.0);

    vec3 geometricNormal = normalize(worldNormal);
    vec3 dpdx = dFdx(worldPosition);
    vec3 dpdy = dFdy(worldPosition);
    vec2 duvdx = dFdx(textureCoordinates);
    vec2 duvdy = dFdy(textureCoordinates);
    vec3 tangent = dpdx * duvdy.y - dpdy * duvdx.y;
    vec3 bitangent = -dpdx * duvdy.x + dpdy * duvdx.x;
    float tangentLength = dot(tangent, tangent);
    float bitangentLength = dot(bitangent, bitangent);
    if (tangentLength > 0.000001 && bitangentLength > 0.000001) {
        tangent = normalize(tangent - geometricNormal * dot(geometricNormal, tangent));
        float handedness = sign(dot(cross(geometricNormal, tangent), bitangent));
        bitangent = normalize(cross(geometricNormal, tangent)) * handedness;
    } else {
        tangent = normalize(cross(abs(geometricNormal.y) < 0.99 ? vec3(0.0, 1.0, 0.0)
                                                                  : vec3(1.0, 0.0, 0.0),
                               geometricNormal));
        bitangent = normalize(cross(geometricNormal, tangent));
    }
    vec3 tangentNormal = texture(normalMap, textureCoordinates).xyz * 2.0 - 1.0;
    vec3 normal = normalize(mat3(tangent, bitangent, geometricNormal) * tangentNormal);
    vec3 viewDirection = normalize(sceneData.cameraPosition.xyz - worldPosition);
    vec3 directLighting = vec3(0.0);

    for (uint index = 0u; index < min(sceneData.lightCounts.x, MAX_LIGHTS); ++index) {
        DirectionalLightData light = sceneData.directionalLights[index];
        vec3 lightDirection = normalize(-light.direction.xyz);
        vec3 radiance = light.colorIntensity.rgb * light.colorIntensity.w;
        float visibility = light.shadowData.x > 0.5
            ? DirectionalShadowVisibility(worldPosition, normal, lightDirection)
            : 1.0;
        directLighting += EvaluateBRDF(baseColor, metallic, roughness, normal,
                                       viewDirection, lightDirection) * radiance * visibility;
    }

    for (uint index = 0u; index < min(sceneData.lightCounts.y, MAX_LIGHTS); ++index) {
        PointLightData light = sceneData.pointLights[index];
        vec3 lightDirection;
        vec3 radiance = EvaluatePointRadiance(light, worldPosition, lightDirection);
        directLighting += EvaluateBRDF(baseColor, metallic, roughness, normal,
                                       viewDirection, lightDirection) * radiance;
    }

    for (uint index = 0u; index < min(sceneData.lightCounts.z, MAX_LIGHTS); ++index) {
        SpotLightData light = sceneData.spotLights[index];
        vec3 lightDirection;
        vec3 radiance = EvaluatePointRadiance(
            PointLightData(light.positionRange, light.colorIntensity, vec4(0.0)),
            worldPosition, lightDirection);
        float cone = dot(normalize(-lightDirection), normalize(light.directionInner.xyz));
        float coneAttenuation = smoothstep(light.coneParams.x, light.directionInner.w, cone);
        directLighting += EvaluateBRDF(baseColor, metallic, roughness, normal,
                                       viewDirection, lightDirection) * radiance * coneAttenuation;
    }

    vec3 f0 = mix(vec3(0.04), baseColor, metallic);
    vec3 nDotV = vec3(max(dot(normal, viewDirection), 0.0));
    vec3 ambientFresnel = FresnelSchlick(nDotV.x, f0);
    vec3 diffuseEnvironment = baseColor * (1.0 - metallic) *
        sceneData.ambientColorIntensity.rgb * sceneData.ambientColorIntensity.w;
    vec3 reflectionDirection = reflect(-viewDirection, normal);
    vec2 environmentUv = EquirectangularDirection(reflectionDirection).xy;
    vec3 environmentRadiance = texture(environmentMap, environmentUv).rgb *
        sceneData.environmentColorIntensity.rgb * sceneData.environmentColorIntensity.w;
    float roughReflection = 1.0 - 0.68 * roughness;
    vec3 imageBasedSpecular = environmentRadiance * ambientFresnel * roughReflection;
    vec3 ambientLighting = (diffuseEnvironment + imageBasedSpecular) * ambientOcclusion;
    vec3 linearColor = max(directLighting + ambientLighting, vec3(0.0));
    vec3 mappedColor = linearColor / (linearColor + vec3(1.0));
    // sRGB swapchain attachments perform the transfer function automatically;
    // UNORM attachments need the explicit display gamma here.
    vec3 displayColor = sceneData.lightCounts.w != 0u
        ? mappedColor
        : pow(mappedColor, vec3(1.0 / 2.2));
    outputColor = vec4(displayColor, clamp(drawData.baseColor.a * albedoSample.a, 0.0, 1.0));
}
