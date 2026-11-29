#version 440

layout(location = 0) in vec2 qt_VertexPosition;
layout(location = 1) in float aAlpha;

layout(location = 0) out float vAlpha;

layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    float _pad0;
    float _pad1;
    float _pad2;
    vec4 ink;
};

void main() {
    gl_Position = qt_Matrix * vec4(qt_VertexPosition, 0.0, 1.0);
    gl_PointSize = 1.0;
    vAlpha = aAlpha;
}
