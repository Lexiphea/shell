#include "blobmaterial.hpp"

#include <array>
#include <cstring>

namespace caelestia::shell::blobs {

using Qt::StringLiterals::operator""_s;

static_assert(sizeof(decltype(BlobRectData::excludeMask)) == sizeof(float),
    "BlobMaterial packs excludeMask into a float slot via memcpy");

QSGMaterialType* BlobMaterial::type() const {
    static QSGMaterialType s_type;
    static QSGMaterialType s_replaceType;
    return m_replaceUnderneath ? &s_replaceType : &s_type;
}

QSGMaterialShader* BlobMaterial::createShader(QSGRendererInterface::RenderMode mode) const {
    Q_UNUSED(mode);
    return new BlobMaterialShader(m_replaceUnderneath);
}

BlobMaterialShader::BlobMaterialShader(bool replaceUnderneath)
    : m_replaceUnderneath(replaceUnderneath) {
    setShaderFileName(VertexStage, u":/shaders/blob.vert.qsb"_s);
    setShaderFileName(FragmentStage, u":/shaders/blob.frag.qsb"_s);
    if (m_replaceUnderneath)
        setFlag(UpdatesGraphicsPipelineState);
}

bool BlobMaterialShader::updateGraphicsPipelineState(
    RenderState& state, GraphicsPipelineState* ps, QSGMaterial* newMaterial, QSGMaterial* oldMaterial) {
    Q_UNUSED(newMaterial);
    Q_UNUSED(oldMaterial);
    if (!m_replaceUnderneath)
        return false;

    // Replace underneath pixels (such as FocusGlowLayer) by SDF coverage c while keeping the blob's alpha equal to
    // qt_Opacity: RGB_out = color.rgb * qt_Opacity * c + dst.rgb * (1 - c), A_out = qt_Opacity * c + dst.a * (1 - c)
    ps->blendEnable = true;
    ps->separateBlendFactors = true;
    ps->srcColor = GraphicsPipelineState::One;
    ps->dstColor = GraphicsPipelineState::OneMinusSrcAlpha;
    ps->srcAlpha = GraphicsPipelineState::ConstantAlpha;
    ps->dstAlpha = GraphicsPipelineState::OneMinusSrcAlpha;
    ps->opColor = GraphicsPipelineState::BlendOp::Add;
    ps->opAlpha = GraphicsPipelineState::BlendOp::Add;
    ps->blendConstant = QColor::fromRgbF(0.0f, 0.0f, 0.0f, state.opacity());
    return true;
}

bool BlobMaterialShader::updateUniformData(RenderState& state, QSGMaterial* newMaterial, QSGMaterial* oldMaterial) {
    auto* mat = static_cast<BlobMaterial*>(newMaterial);
    QByteArray* buf = state.uniformData();
    Q_ASSERT(buf->size() >= 1440);

    bool changed = false;
    if (state.isMatrixDirty()) {
        const QMatrix4x4 m = state.combinedMatrix();
        memcpy(buf->data(), m.constData(), 64);
        changed = true;
    }
    if (state.isOpacityDirty()) {
        const float opacity = state.opacity();
        memcpy(buf->data() + 64, &opacity, 4);
        changed = true;
    }

    const int count = qMin(mat->m_rectCount, k_maxRects);
    const auto payloadSize = 92 + static_cast<size_t>(count) * 80;
    std::array<char, 1440 - 68> payload{};

    // Padded rect (offset 0 in payload -> 68 in buf)
    memcpy(payload.data() + 0, &mat->m_paddedX, 4);
    memcpy(payload.data() + 4, &mat->m_paddedY, 4);
    memcpy(payload.data() + 8, &mat->m_paddedW, 4);
    memcpy(payload.data() + 12, &mat->m_paddedH, 4);

    // Smooth factor, rectCount, myIndex
    memcpy(payload.data() + 16, &mat->m_smoothFactor, 4);
    memcpy(payload.data() + 20, &count, 4);
    memcpy(payload.data() + 24, &mat->m_myIndex, 4);

    // Color as vec4 (offset 28 -> 96 in buf, 16 bytes); alpha carries the replaceUnderneath flag
    const float color[4] = {
        mat->m_color.redF(),
        mat->m_color.greenF(),
        mat->m_color.blueF(),
        mat->m_replaceUnderneath ? 1.0f : 0.0f,
    };
    memcpy(payload.data() + 28, color, 16);

    // Has inverted, inverted radius, dpr, kFrame
    memcpy(payload.data() + 44, &mat->m_hasInverted, 4);
    memcpy(payload.data() + 48, &mat->m_invertedRadius, 4);
    const float dpr = state.devicePixelRatio();
    memcpy(payload.data() + 52, &dpr, 4);
    memcpy(payload.data() + 56, &mat->m_kFrame, 4);

    // Inverted outer & inner (offsets 60, 76 -> 128, 144 in buf)
    memcpy(payload.data() + 60, mat->m_invertedOuter, 16);
    memcpy(payload.data() + 76, mat->m_invertedInner, 16);

    // Rect data (offset 92 -> 160 in buf, each rect = 5 vec4s = 80 bytes)
    for (int i = 0; i < count; ++i) {
        const auto& r = mat->m_rects[i];
        const int base = 92 + i * 80;
        // Pack excludeMask into props.x via bit-cast (read in shader with floatBitsToInt)
        float maskAsFloat;
        memcpy(&maskAsFloat, &r.excludeMask, sizeof(float));
        const float d0[4] = { r.cx, r.cy, r.hw, r.hh };
        const float d1[4] = { maskAsFloat, r.xProx, r.yProx, r.minEig };
        const float d3[4] = { r.screenHalfX, r.screenHalfY, r.hasSink, 0.0f };
        memcpy(payload.data() + base, d0, 16);
        memcpy(payload.data() + base + 16, d1, 16);
        memcpy(payload.data() + base + 32, r.invDeform, 16);
        memcpy(payload.data() + base + 48, d3, 16);
        memcpy(payload.data() + base + 64, r.radius, 16);
    }

    if (!oldMaterial || memcmp(buf->constData() + 68, payload.data(), payloadSize) != 0) {
        memcpy(buf->data() + 68, payload.data(), payloadSize);
        changed = true;
    }

    return changed;
}

} // namespace caelestia::shell::blobs
