#version 450

layout(location = 0) in vec3 inPosition;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec2 inUv;

layout(location = 0) out vec3 worldNormal;
layout(location = 1) out vec2 textureCoordinates;

layout(push_constant, std430) uniform MeshDraw {
    mat4 modelViewProjection;
    mat3 normalMatrix;
    vec4 baseColor;
} drawData;

void main() {
    gl_Position = drawData.modelViewProjection * vec4(inPosition, 1.0);
    worldNormal = normalize(drawData.normalMatrix * inNormal);
    textureCoordinates = inUv;
}
