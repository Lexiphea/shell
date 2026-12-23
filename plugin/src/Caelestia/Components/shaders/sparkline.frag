#version 440

layout(location = 0) in vec2 vPos;
layout(location = 1) in vec2 vSegA;
layout(location = 2) in vec2 vSegB;
layout(location = 3) in vec4 vColor;

layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    float dpr;
    float halfWidth;
};

void main() {
    vec2 pa = vPos - vSegA;
    vec2 ba = vSegB - vSegA;
    float denom = dot(ba, ba);
    float h = denom > 1e-6 ? clamp(dot(pa, ba) / denom, 0.0, 1.0) : 0.0;
    float d = length(pa - ba * h) - halfWidth;

    float coverage = clamp(0.5 - d * dpr, 0.0, 1.0);
    if (coverage <= 0.0)
        discard;

    fragColor = vColor * coverage * qt_Opacity;
}
