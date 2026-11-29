#version 440

layout(location = 0) in float vAlpha;

layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    float _pad0;
    float _pad1;
    float _pad2;
    vec4 ink;
};

void main() {
    fragColor = ink * (vAlpha * qt_Opacity);
}
