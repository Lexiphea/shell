#version 440

layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;

// Must match blob.vert
layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    float paddedX;
    float paddedY;
    float paddedW;
    float paddedH;
    float smoothFactor;
    int rectCount;
    int myIndex;
    vec4 color;
    int hasInverted;
    float invertedRadius;
    float dpr;
    float kFrame;
    vec4 invertedOuter;
    vec4 invertedInner;
    vec4 rectData[80];
};

float sdRoundedBox(vec2 p, vec2 center, vec2 halfSize, float radius) {
    vec2 d = abs(p - center) - halfSize + vec2(radius);
    return length(max(d, vec2(0.0))) + min(max(d.x, d.y), 0.0) - radius;
}

float sdRoundedBox4(vec2 p, vec2 center, vec2 halfSize, vec4 r) {
    // r = (topRight, bottomRight, bottomLeft, topLeft)
    p -= center;
    r.xy = (p.x > 0.0) ? r.xy : r.wz;
    r.x  = (p.y > 0.0) ? r.y : r.x;
    vec2 q = abs(p) - halfSize + r.x;
    return min(max(q.x, q.y), 0.0) + length(max(q, 0.0)) - r.x;
}

float smin(float a, float b, float k) {
    // Circular smooth min — the blend fillet is a true circular arc of radius k,
    // tangent to both surfaces. Deviates from min(a, b) only in the corner region
    // where BOTH a < k and b < k. Always <= min(a, b); max blend depth at a == b is
    // (sqrt(2) - 1) * k. It is C1 but not C2 at the support boundary, so the fillet
    // shows the usual line-meets-arc curvature step — that is the "circular" look.
    return max(k, min(a, b)) - length(max(vec2(k) - vec2(a, b), vec2(0.0)));
}

float smax(float a, float b, float k) {
    // Circular smooth max — dual of smin: -smin(-a, -b, k). Always >= max(a, b).
    return min(-k, max(a, b)) + length(max(vec2(a, b) + vec2(k), vec2(0.0)));
}

float smaxSharpA(float a, float b, float k) {
    // Circular smax variant that keeps a's boundary sharp (no inward rounding at
    // a = 0). Used for the frame outer edge so it always fills to the edges.
    float blend = (smax(a, b, k) - max(a, b)) * smoothstep(0.0, k * 0.5, -a);
    return max(a, b) + blend;
}

bool inRange(int i, vec2 pixel) {
    vec2 extent = rectData[i * 5 + 3].xy + vec2(smoothFactor * 1.5);
    return all(lessThanEqual(abs(pixel - rectData[i * 5].xy), extent));
}

bool isolated(int index, vec2 pixel) {
    if (hasInverted != 0) {
        vec2 margin = invertedInner.zw - abs(pixel - invertedInner.xy);
        if (min(margin.x, margin.y) <= invertedRadius + smoothFactor)
            return false;
    }
    for (int i = 0; i < rectCount; ++i) {
        if (i != index && inRange(i, pixel))
            return false;
    }
    return true;
}

float distanceAt(vec2 pixel) {
    // In the interior of a resting panel the rounded box reduces to its
    // straight edges. Only take this path outside every other blend region.
    if (myIndex >= 0) {
        int base = myIndex * 5;
        vec4 box = rectData[base];
        vec4 props = rectData[base + 1];
        vec4 radii = rectData[base + 4];
        vec2 q = abs(pixel - box.xy) - box.zw;
        float d = max(q.x, q.y);
        float radius = max(max(radii.x, radii.y), max(radii.z, radii.w));
        if (d < -radius && props.yzw == vec3(0.0, 0.0, 1.0) &&
            rectData[base + 2] == vec4(1.0, 0.0, 0.0, 1.0) && isolated(myIndex, pixel))
            return d;
    }

    // Phase 1: per-rect SDF, hard-min baseline and owner. The smooth blend comes later
    // because excluded pairs must skip it, which needs the pairwise pass.
    float dArr[16];
    int owner = -2;
    int nearby = 0;
    float minDist = 1e10;
    float mergedSdf = 1e10;

    for (int i = 0; i < rectCount; i++) {
        vec4 rect = rectData[i * 5];         // cx, cy, hw, hh
        vec4 props = rectData[i * 5 + 1];    // excludeMask(int bits), xProx, yProx, minEig
        vec4 invDm = rectData[i * 5 + 2];    // inverse deform matrix
        vec4 sh = rectData[i * 5 + 3];       // screenHalfX, screenHalfY, hasSink, 0
        vec4 radii = rectData[i * 5 + 4];    // effective per-corner radii (tr, br, bl, tl)

        vec2 center = rect.xy;

        if (!inRange(i, pixel))
            continue;

        // Apply pre-computed inverse deformation to the evaluation point
        mat2 invDeform = mat2(invDm.xy, invDm.zw);
        vec2 transformedPixel = center + invDeform * (pixel - center);

        // Use pre-computed effective per-corner radii
        float d = sdRoundedBox4(transformedPixel, center, rect.zw, radii);

        // Use pre-computed minimum eigenvalue for SDF correction
        d *= max(props.w, 0.01);

        // Scale SDF on the axis facing a nearby border to narrow the smin blend zone
        // in that direction only, without reducing k (which would cause sharp edges).
        // xProx and yProx are pre-computed on CPU in props.yz (0 when far from border or no inverted rect).
        float xProx = props.y;
        float yProx = props.z;
        if (xProx > 0.0 || yProx > 0.0) {
            vec2 screenHalf = sh.xy;

            // Smooth axis weights: gradient-based at corners, face-based inside.
            vec2 q = abs(pixel - center) - screenHalf;
            vec2 qp = max(q, vec2(0.0));
            float cornerLen = length(qp);

            // Gradient direction in corner region (smooth 90-degree rotation)
            float gradX = qp.x / max(cornerLen, 0.001);
            float gradY = qp.y / max(cornerLen, 0.001);

            // Smooth face weights for inside/edge (no hard branch)
            float faceY = smoothstep(-4.0, 4.0, q.y - q.x);
            float faceX = 1.0 - faceY;

            // Blend: gradient in corner region, face-based inside
            float t = smoothstep(0.0, 2.0, cornerLen);
            float xWeight = mix(faceX, gradX, t);
            float yWeight = mix(faceY, gradY, t);

            float boost = 3.0;
            float scale = 1.0 + (xProx * xWeight + yProx * yWeight) * boost;
            d *= scale;
        }

        mergedSdf = min(mergedSdf, d);
        if (d < smoothFactor) {
            nearby |= 1 << i;
            dArr[i] = d;
            if (d < minDist) {
                minDist = d;
                owner = i;
            }
        }
    }

    // Each renderer only outputs pixels it owns, so every pixel is drawn exactly once and
    // translucent overlaps aren't doubly opaque. An owner is always within smoothFactor of
    // its shape, which its padded quad covers, so this leaves no gaps.
    // myIndex == -1: inverted rect renders border-owned pixels
    // myIndex >= 0: individual rect renders its owned pixels
    // The frame can only take a pixel from a rect, never give one, so a rect renderer that
    // doesn't own the pixel yet can skip everything below.
    if (myIndex >= 0 && owner != myIndex)
        discard;

    float dFrame = 1e10;
    if (hasInverted != 0) {
        float dOuter = sdRoundedBox(pixel, invertedOuter.xy, invertedOuter.zw, 0.0) - 1.0;
        float dInner = sdRoundedBox(pixel, invertedInner.xy, invertedInner.zw, invertedRadius);

        // Border sinks: only run when at least one rect penetrates the border (hasInverted > 1)
        if (hasInverted > 1) {
            float innerTop = invertedInner.y - invertedInner.w;
            float innerBot = invertedInner.y + invertedInner.w;
            float innerLeft = invertedInner.x - invertedInner.z;
            float innerRight = invertedInner.x + invertedInner.z;
            float outerTop = invertedOuter.y - invertedOuter.w;
            float outerBot = invertedOuter.y + invertedOuter.w;
            float outerLeft = invertedOuter.x - invertedOuter.z;
            float outerRight = invertedOuter.x + invertedOuter.z;

            // Half the circular smin gap-closing distance, (2 - sqrt(2)) / 2 * smoothFactor
            float preOff = smoothFactor * 0.29289322;
            float s = smoothFactor * 2.0;

            // Perpendicular proximity: full strength in border, fade inside inner area
            float topZone = 1.0 - smoothstep(innerTop, innerTop + smoothFactor, pixel.y);
            float botZone = smoothstep(innerBot - smoothFactor, innerBot, pixel.y);
            float leftZone = 1.0 - smoothstep(innerLeft, innerLeft + smoothFactor, pixel.x);
            float rightZone = smoothstep(innerRight - smoothFactor, innerRight, pixel.x);

            float sinkValue = 0.0;
            for (int i = 0; i < rectCount; i++) {
                vec4 sinkData = rectData[i * 5 + 3];
                if (sinkData.z <= 0.0)
                    continue;

                // Screen-space center and pre-computed AABB half-extents
                vec2 ctr = rectData[i * 5].xy;
                vec2 sinkSh = sinkData.xy;

                // Top border: track rect's BOTTOM edge, only within border thickness
                float topPen = clamp(innerTop - (ctr.y + sinkSh.y) - preOff, 0.0, innerTop - outerTop);

                // Bottom border: track rect's TOP edge
                float botPen = clamp((ctr.y - sinkSh.y) - innerBot - preOff, 0.0, outerBot - innerBot);

                // Left border: track rect's RIGHT edge
                float leftPen = clamp(innerLeft - (ctr.x + sinkSh.x) - preOff, 0.0, innerLeft - outerLeft);

                // Right border: track rect's LEFT edge
                float rightPen = clamp((ctr.x - sinkSh.x) - innerRight - preOff, 0.0, outerRight - innerRight);

                // Lateral distance from pixel to rect's extent along each edge
                float hLat = max(abs(pixel.x - ctr.x) - sinkSh.x, 0.0);
                float vLat = max(abs(pixel.y - ctr.y) - sinkSh.y, 0.0);

                float sink = max(
                    max(topPen * smoothstep(s, 0.0, hLat) * topZone,
                        botPen * smoothstep(s, 0.0, hLat) * botZone),
                    max(leftPen * smoothstep(s, 0.0, vLat) * leftZone,
                        rightPen * smoothstep(s, 0.0, vLat) * rightZone)
                );
                sinkValue = max(sinkValue, sink);
            }

            dInner -= sinkValue;
        }

        dFrame = smaxSharpA(dOuter, -dInner, kFrame);

        if (dFrame < minDist)
            owner = -1;
    }

    if (owner != myIndex)
        discard;

    // Phase 2: circular smin only blends pairs within smoothFactor. Clearing the
    // lowest set bit leaves zero unless at least two panels qualify.
    if ((nearby & (nearby - 1)) != 0) {
        for (int i = 0; i < rectCount; ++i) {
            if ((nearby & (1 << i)) == 0)
                continue;
            int partners = nearby & ~floatBitsToInt(rectData[i * 5 + 1].x);
            for (int j = i + 1; j < rectCount; ++j) {
                if ((partners & (1 << j)) != 0)
                    mergedSdf = min(mergedSdf, smin(dArr[i], dArr[j], smoothFactor));
            }
        }
    }

    if (hasInverted != 0)
        mergedSdf = smin(mergedSdf, dFrame, smoothFactor);

    return mergedSdf;
}

void main() {
    // Snap all renderers to the same device pixel to break ownership ties
    // consistently across differently sized quads.
    vec2 pixel = vec2(paddedX, paddedY) + qt_TexCoord0 * vec2(paddedW, paddedH);
    pixel = (floor(pixel * dpr) + 0.5) / dpr;

    // Compute derivatives after both paths rejoin. Returning a solid colour
    // early would leave undefined derivatives along the interior boundary.
    float mergedSdf = distanceAt(pixel);
    float fw = fwidth(mergedSdf);
    float alpha = 1.0 - smoothstep(-fw, fw, mergedSdf);
    if (color.a > 0.5)
        fragColor = vec4(color.rgb * (alpha * qt_Opacity), alpha);
    else
        fragColor = vec4(color.rgb * alpha, alpha) * qt_Opacity;
}
