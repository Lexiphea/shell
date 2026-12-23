#version 440

layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    float time;
    float gain;
    float falloff;
    vec4 ink;
};

void main() {
    fragColor = ink * qt_Opacity;
}
