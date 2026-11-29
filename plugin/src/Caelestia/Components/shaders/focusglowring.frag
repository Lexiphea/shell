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

// Flowing, tight dithered shimmer around the window edge; stays strictly inside the gap without encroaching on neighbors
float shimmer(vec2 c, vec4 rect) {
    if (rect.z <= 0.0 || rect.w <= 0.0)
        return 0.0;
    float d = outside(c - rect.xy - rect.zw * 0.5, rect.zw * 0.5, corner);
    if (d < 0.0 || d > 14.5)
        return 0.0;
    float s = along(c - rect.xy, rect.zw);
    float w1 = sin(s * 0.015 - time * 2.3);
    float w2 = sin(s * 0.041 + time * 1.5);
    float w3 = sin(s * 0.089 - time * 3.1);
    float crest = clamp(0.45 + 0.30 * w1 + 0.20 * w2 + 0.10 * w3, 0.0, 1.0);
    float f = falloff * (0.72 + 0.52 * crest);
    float edgeTaper = smoothstep(14.5, 9.5, d);
    return (0.16 + 0.84 * crest) * exp(-d / f) * edgeTaper;
}

void main() {
    if (gain <= 0.0) {
        fragColor = vec4(0.0);
        return;
    }

    vec2 p = origin + qt_TexCoord0 * size;
    vec2 g = floor(p / cell);

    // Skip the 75% of pixels outside the dot inside each cell before evaluating trig/exp shimmer
    vec2 local = p - g * cell;
    if (any(greaterThanEqual(local, vec2(dotSize)))) {
        fragColor = vec4(0.0);
        return;
    }

    vec2 c = (g + 0.5) * cell;

    // Low-discrepancy R2 threshold so dots distribute evenly without banding as the waves ebb and flow
    float tone = shimmer(c, now) * gain;
    float order = fract(dot(g, vec2(0.7548776662, 0.5698402910))) * 0.94 + 0.03;

    fragColor = tone > order ? ink * qt_Opacity : vec4(0.0);
}
