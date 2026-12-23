#version 440

layout(location = 0) in vec2 qt_VertexPosition;

layout(location = 0) out vec2 vPos;

layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    float time;
    float gain;
    float cell;
    float dotSize;
    float corner;
    float falloff;
    float _pad0;
    vec4 now;
    vec4 ink;
};

void main() {
    gl_Position = qt_Matrix * vec4(qt_VertexPosition, 0.0, 1.0);
    vPos = qt_VertexPosition;
}
