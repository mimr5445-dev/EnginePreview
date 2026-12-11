#version 450

layout(location = 0) in vec3 worldNormal;
layout(location = 1) in vec2 textureCoordinates;
layout(location = 0) out vec4 outputColor;

layout(push_constant, std430) uniform MeshDraw {
    mat4 modelViewProjection;
    mat3 normalMatrix;
    vec4 baseColor;
} drawData;

void main() {
    const vec3 lightDirection = normalize(vec3(-0.45, 0.75, 0.55));
    const float ambient = 0.28;
    const float diffuse = 0.72 * max(dot(normalize(worldNormal), lightDirection), 0.0);
    const float uvShade = 0.98 + 0.02 * clamp(textureCoordinates.y, 0.0, 1.0);
    outputColor = vec4(drawData.baseColor.rgb * (ambient + diffuse) * uvShade,
                       drawData.baseColor.a);
}
