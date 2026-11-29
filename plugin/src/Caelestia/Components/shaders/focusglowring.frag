#version 440

layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    vec2 origin;
    vec2 size;
    float time;
    float gain;
    float cell;
    float dotSize;
    float corner;
    float falloff;
    vec4 now;
    vec4 ink;
};

// Signed distance from p to a rounded rect centred on the origin
float outside(vec2 p, vec2 halfSize, float r) {
    vec2 q = abs(p) - halfSize + r;
    return length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - r;
}

// Distance travelled clockwise around the rect's edge from its top-left corner to the side nearest p
float along(vec2 p, vec2 extent) {
    vec2 c = clamp(p, vec2(0.0), extent);
    float u = c.y;
    float r = extent.x - c.x;
    float d = extent.y - c.y;
    float m = min(min(u, r), min(d, c.x));
    if (m == u)
        return c.x;
    if (m == r)
        return extent.x + c.y;
    if (m == d)
        return 2.0 * extent.x + extent.y - c.x;
    return 2.0 * (extent.x + extent.y) - c.y;
}

// Flowing, breathing light waves around the window edge; matched identically on the CPU for seamless particle handoff
float shimmer(vec2 c, vec4 rect) {
    if (rect.z <= 0.0 || rect.w <= 0.0)
        return 0.0;
    float d = outside(c - rect.xy - rect.zw * 0.5, rect.zw * 0.5, corner);
    if (d < 0.0)
        return 0.0;
    float s = along(c - rect.xy, rect.zw);
    float w1 = sin(s * 0.011 - time * 2.6);
    float w2 = sin(s * 0.029 + time * 1.7);
    float w3 = sin(s * 0.067 - time * 3.4);
    float crest = clamp(0.46 + 0.30 * w1 + 0.20 * w2 + 0.11 * w3, 0.0, 1.0);
    float f = falloff * (0.68 + 0.65 * crest);
    float ripple = 0.88 + 0.12 * sin(d * 0.35 - time * 4.2 + s * 0.015);
    return (0.14 + 0.90 * crest) * ripple * exp(-d / f);
}

void main() {
    if (gain <= 0.0) {
        fragColor = vec4(0.0);
        return;
    }

    vec2 p = origin + qt_TexCoord0 * size;
    vec2 g = floor(p / cell);
    vec2 c = (g + 0.5) * cell;

    // Low-discrepancy R2 threshold so dots distribute evenly without banding as the waves ebb and flow
    float tone = shimmer(c, now) * gain;
    float order = fract(dot(g, vec2(0.7548776662, 0.5698402910))) * 0.94 + 0.03;

    if (tone > order) {
        vec2 local = p - g * cell;
        bool inDot = all(lessThan(local, vec2(dotSize)));
        fragColor = inDot ? vec4(ink.rgb * ink.a, ink.a) * qt_Opacity : vec4(0.0);
    } else {
        fragColor = vec4(0.0);
    }
}
