#version 450

layout(location = 0) in vec3 inPosition;

layout(set = 0, binding = 0, std140) uniform SceneData {
    mat4 viewProjection;
    mat4 shadowViewProjection;
} sceneData;
layout(push_constant, std430) uniform ShadowDraw {
    mat4 modelMatrix;
} drawData;

void main() {
    gl_Position = sceneData.shadowViewProjection * drawData.modelMatrix * vec4(inPosition, 1.0);
}
