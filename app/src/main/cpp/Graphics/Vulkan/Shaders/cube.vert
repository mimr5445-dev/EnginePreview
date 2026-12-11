#version 450

layout(location = 0) in vec3 inPosition;
layout(location = 1) in vec3 inColor;
layout(location = 0) out vec3 vertexColor;

layout(push_constant) uniform CubeTransform {
    mat4 modelViewProjection;
} transformData;

void main() {
    gl_Position = transformData.modelViewProjection * vec4(inPosition, 1.0);
    vertexColor = inColor;
}
