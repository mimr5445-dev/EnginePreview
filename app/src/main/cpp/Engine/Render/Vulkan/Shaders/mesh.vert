#version 450

layout(location = 0) in vec3 inPosition;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec2 inUv;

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

layout(push_constant, std430) uniform MeshDraw {
    mat4 modelMatrix;
    vec4 normalColumn0Metallic;
    vec4 normalColumn1Roughness;
    vec4 normalColumn2Occlusion;
    vec4 baseColor;
} drawData;

layout(location = 0) out vec3 worldPosition;
layout(location = 1) out vec3 worldNormal;
layout(location = 2) out vec2 textureCoordinates;

void main() {
    vec4 position = drawData.modelMatrix * vec4(inPosition, 1.0);
    worldPosition = position.xyz;
    mat3 normalMatrix = mat3(drawData.normalColumn0Metallic.xyz,
                             drawData.normalColumn1Roughness.xyz,
                             drawData.normalColumn2Occlusion.xyz);
    worldNormal = normalize(normalMatrix * inNormal);
    textureCoordinates = inUv;
    gl_Position = sceneData.viewProjection * position;
}
