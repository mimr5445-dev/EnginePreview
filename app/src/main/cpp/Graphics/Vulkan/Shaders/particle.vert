#version 450

layout(location = 0) in vec4 inPositionSize;
layout(location = 1) in vec4 inColorAlpha;
layout(location = 2) in vec4 inRotationTexture;

layout(push_constant, std430) uniform ParticleBillboard {
    mat4 viewProjection;
    vec4 cameraRight;
    vec4 cameraUp;
    vec4 timeSeconds;
} billboard;

layout(location = 0) out vec4 fragmentColor;
layout(location = 1) out vec2 fragmentUv;
layout(location = 2) out vec4 fragmentParams;

const vec2 quadCorners[6] = vec2[](
    vec2(-1.0, -1.0),
    vec2( 1.0, -1.0),
    vec2( 1.0,  1.0),
    vec2(-1.0, -1.0),
    vec2( 1.0,  1.0),
    vec2(-1.0,  1.0)
);

void main() {
    const vec2 corner = quadCorners[gl_VertexIndex];
    const float rotation = inRotationTexture.x;
    const float cosine = cos(rotation);
    const float sine = sin(rotation);
    const float stretch = 1.0 + max(0.0, inRotationTexture.w);
    const vec2 scaled = vec2(corner.x, corner.y * stretch);
    const vec2 rotated = vec2(cosine * scaled.x - sine * scaled.y,
                              sine * scaled.x + cosine * scaled.y);
    const vec3 worldPosition = inPositionSize.xyz +
        billboard.cameraRight.xyz * (rotated.x * inPositionSize.w) +
        billboard.cameraUp.xyz * (rotated.y * inPositionSize.w);
    gl_Position = billboard.viewProjection * vec4(worldPosition, 1.0);
    fragmentColor = inColorAlpha;
    fragmentUv = corner * 0.5 + 0.5;
    fragmentParams = vec4(inRotationTexture.y, inRotationTexture.z,
                          billboard.timeSeconds.x, stretch);
}