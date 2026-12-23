#version 440

layout(location = 0) in vec2 qt_VertexPosition;
layout(location = 1) in vec4 aCell; // (s, d, edgeTaper, order)

layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    float time;
    float gain;
    float falloff;
    vec4 ink;
};

void main() {
    if (gain <= 0.0) {
        gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
        gl_PointSize = 1.0;
        return;
    }

    float s = aCell.x;
    float d = aCell.y;
    float w1 = sin(s * 0.015 - time * 2.3);
    float w2 = sin(s * 0.041 + time * 1.5);
    float w3 = sin(s * 0.089 - time * 3.1);
    float crest = clamp(0.45 + 0.30 * w1 + 0.20 * w2 + 0.10 * w3, 0.0, 1.0);
    float f = falloff * (0.72 + 0.52 * crest);
    float tone = (0.16 + 0.84 * crest) * exp(-d / f) * aCell.z * gain;

    if (tone > aCell.w) {
        gl_Position = qt_Matrix * vec4(qt_VertexPosition, 0.0, 1.0);
    } else {
        gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
    }
    gl_PointSize = 1.0;
}
