#version 440

layout(location = 0) in vec2 vLocalPos;
layout(location = 1) in vec2 vBarGeom;

layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    float dpr;
    float barWidth;
    float maxBarHeight;
    vec4 primaryColor;
    vec4 secondaryColor;
};

void main() {
    float barHeight = vBarGeom.x;
    float r = vBarGeom.y;

    // Exact SDF to left/right/top edges with top-only corner rounding of radius r
    float halfW = barWidth * 0.5;
    float px = abs(vLocalPos.x - halfW);
    float dx = px - (halfW - r);
    float dy = r - vLocalPos.y;
    float d = (dx > 0.0 && dy > 0.0) ? (length(vec2(dx, dy)) - r) : max(px - halfW, -vLocalPos.y);

    float coverage = clamp(0.5 - d * dpr, 0.0, 1.0);
    if (coverage <= 0.0)
        discard;

    // Vertical gradient anchored to [h - maxBarHeight, h], matching QLinearGradient
    float t = clamp(1.0 - (barHeight - vLocalPos.y) / max(maxBarHeight, 1.0), 0.0, 1.0);
    vec4 color = mix(primaryColor, secondaryColor, t);
    fragColor = color * coverage * qt_Opacity;
}
