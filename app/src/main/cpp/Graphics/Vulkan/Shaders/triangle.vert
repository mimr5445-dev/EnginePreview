#version 450

layout(location = 0) out vec3 vertexColor;

layout(push_constant) uniform OverlayData {
    uint mode;
    uint textScale;
    uint lineCount;
    uint charactersPerLine;
    uint originX;
    uint originY;
    uint packedText[24];
} pushData;

const vec2 trianglePositions[3] = vec2[](
    vec2(0.0, -0.58),
    vec2(0.58, 0.46),
    vec2(-0.58, 0.46)
);

const vec3 triangleColors[3] = vec3[](
    vec3(1.0, 0.24, 0.18),
    vec3(0.18, 0.72, 1.0),
    vec3(0.48, 1.0, 0.34)
);

const vec2 overlayPositions[6] = vec2[](
    vec2(-1.0, -1.0),
    vec2(1.0, -1.0),
    vec2(1.0, 1.0),
    vec2(-1.0, -1.0),
    vec2(1.0, 1.0),
    vec2(-1.0, 1.0)
);

void main() {
    if (pushData.mode == 0u) {
        gl_Position = vec4(trianglePositions[gl_VertexIndex], 0.0, 1.0);
        vertexColor = triangleColors[gl_VertexIndex];
    } else {
        gl_Position = vec4(overlayPositions[gl_VertexIndex], 0.0, 1.0);
        vertexColor = vec3(1.0);
    }
}
