#version 450

layout(location = 0) in vec4 fragmentColor;
layout(location = 1) in vec2 fragmentUv;
layout(location = 2) in vec4 fragmentParams;

layout(set = 0, binding = 0) uniform sampler2D particleAtlas;

layout(location = 0) out vec4 outputColor;

void main() {
    const float tile = floor(clamp(fragmentParams.x, 0.0, 7.0) + 0.5);
    vec2 atlasUv = vec2((tile + fragmentUv.x) * 0.125, fragmentUv.y);
    // Smoke, flame, and fog tiles receive a small time-varying domain warp;
    // the other tiles stay crisp for sparks, flashes, and shockwaves.
    if ((tile > 0.5 && tile < 3.5) || (tile > 4.5 && tile < 5.5)) {
        const float time = fragmentParams.z;
        atlasUv += 0.012 * vec2(sin(fragmentUv.y * 11.0 + time * 1.7),
                                cos(fragmentUv.x * 11.0 - time * 1.3));
    }
    const vec4 texel = texture(particleAtlas, atlasUv);
    const float alpha = texel.a * fragmentColor.a;
    if (alpha < 0.003) {
        discard;
    }
    const float glow = max(0.0, fragmentParams.y);
    const vec3 color = texel.rgb * fragmentColor.rgb * (1.0 + glow * 0.35);
    outputColor = vec4(color, alpha);
}