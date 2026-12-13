#version 440

layout(location = 0) in vec2 qt_VertexPosition;
layout(location = 1) in float aAlpha;

layout(location = 0) out float vAlpha;

layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    float elapsed;
    float hasCarry;
    float hasScroll;
    vec4 ink;
};

void main() {
    gl_Position = qt_Matrix * vec4(qt_VertexPosition, 0.0, 1.0);
    gl_PointSize = 1.0;
    vAlpha = aAlpha;
}
