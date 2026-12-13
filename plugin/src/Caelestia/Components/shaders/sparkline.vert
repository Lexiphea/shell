#version 440

layout(location = 0) in vec2 qt_VertexPosition;
layout(location = 1) in vec2 segA;
layout(location = 2) in vec2 segB;
layout(location = 3) in vec4 color;

layout(location = 0) out vec2 vPos;
layout(location = 1) out vec2 vSegA;
layout(location = 2) out vec2 vSegB;
layout(location = 3) out vec4 vColor;

layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    float dpr;
    float halfWidth;
};

void main() {
    gl_Position = qt_Matrix * vec4(qt_VertexPosition, 0.0, 1.0);
    vPos = qt_VertexPosition;
    vSegA = segA;
    vSegB = segB;
    vColor = color;
}
