#version 440

layout(location = 0) in vec2 qt_VertexPosition; // (startX, startY)
layout(location = 1) in vec4 aDeltaArc;         // (dx, dy, arcOffsetX, arcOffsetY)
layout(location = 2) in vec3 aTiming;           // (delay, invDuration, fadeMode)
layout(location = 3) in vec4 aExtras;           // (initCarryVx, initCarryVy, scrollVecX, scrollVecY)

layout(location = 0) out float vAlpha;

layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    float elapsed;
    float hasCarry;
    float hasScroll;
    vec4 ink;
};

float fastSinPi(float x) {
    float p = 4.0 * x * (1.0 - x);
    return p * (0.775 + 0.225 * p);
}

void main() {
    float delay = aTiming.x;
    float invDuration = aTiming.y;
    float fadeMode = aTiming.z;

    float u = clamp((elapsed - delay) * invDuration, 0.0, 1.0);

    float alpha = 1.0;
    if (fadeMode > 1.5) {
        alpha = max(0.0, 1.0 - u * 1.8);
    } else if (fadeMode > 0.5) {
        float preT = min(elapsed, delay);
        float postT = max(0.0, elapsed - delay);
        alpha = min(1.0, preT * 20.0 + postT * (1.0 / 0.07));
    }

    if (alpha <= 0.01) {
        gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
        gl_PointSize = 1.0;
        vAlpha = 0.0;
        return;
    }

    float inv = 1.0 - u;
    float inv2 = inv * inv;
    float ease = 1.0 - inv2 * inv2 * inv;
    float spatialEnv = fastSinPi(ease);

    vec2 pos = qt_VertexPosition + aDeltaArc.xy * ease + aDeltaArc.zw * spatialEnv;
    if (hasCarry > 0.5) {
        float mEnv = u * inv2 * 0.07;
        pos += aExtras.xy * mEnv;
    }
    if (hasScroll > 0.5) {
        float sEnv = fastSinPi(sqrt(u));
        pos += aExtras.zw * sEnv;
    }

    gl_Position = qt_Matrix * vec4(floor(pos) + 0.5, 0.0, 1.0);
    gl_PointSize = 1.0;
    vAlpha = alpha;
}
