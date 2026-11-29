#version 440

layout(location = 0) in vec2 qt_VertexPosition;
layout(location = 1) in vec2 localPos;
layout(location = 2) in vec2 barGeom;

layout(location = 0) out vec2 vLocalPos;
layout(location = 1) out vec2 vBarGeom;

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
    gl_Position = qt_Matrix * vec4(qt_VertexPosition, 0.0, 1.0);
    vLocalPos = localPos;
    vBarGeom = barGeom;
}
