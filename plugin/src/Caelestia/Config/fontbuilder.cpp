#include "fontbuilder.hpp"

#include <qloggingcategory.h>

#include <algorithm>
#include <array>
#include <cmath>

namespace {

Q_LOGGING_CATEGORY(lcFontBuilder, "caelestia.fontbuilder", QtInfoMsg)

// Optical size is a font axis, so every distinct value gets its own FreeType face (another mapping of the whole font
// file, plus HarfBuzz tables), which Qt keeps for the session. Snapping to a few optical sizes lets nearby text sizes
// share one; neighbouring optical sizes look the same
float opticalSize(int pointSize) {
    static constexpr std::array k_stops = { 12.0f, 16.0f, 20.0f, 24.0f, 36.0f, 48.0f };
    const auto size = static_cast<float>(pointSize);
    return *std::ranges::min_element(k_stops, {}, [size](float stop) {
        return std::abs(stop - size);
    });
}

} // namespace

namespace caelestia::shell::config {

using Qt::StringLiterals::operator""_s;

FontBuilder::FontBuilder(QFont font)
    : m_font(std::move(font)) {}

FontBuilder FontBuilder::family(const QString& family) {
    m_font.setFamily(family);
    return *this;
}

FontBuilder FontBuilder::size(int pointSize) {
    if (pointSize <= 0)
        pointSize = 1;
    m_font.setPointSize(pointSize);
    m_font.setVariableAxis("opsz", opticalSize(pointSize));
    return *this;
}

FontBuilder FontBuilder::weight(QFont::Weight weight) {
    m_font.setWeight(weight);
    m_font.setVariableAxis("wght", weight);
    return *this;
}

FontBuilder FontBuilder::italic(bool on) {
    m_font.setItalic(on);
    return *this;
}

FontBuilder FontBuilder::stretch(int stretch) {
    m_font.setStretch(stretch);
    return *this;
}

FontBuilder FontBuilder::letterSpacing(qreal spacing, bool absolute) {
    m_font.setLetterSpacing(absolute ? QFont::AbsoluteSpacing : QFont::PercentageSpacing, spacing);
    return *this;
}

FontBuilder FontBuilder::capitalisation(QFont::Capitalization cap) {
    m_font.setCapitalization(cap);
    return *this;
}

FontBuilder FontBuilder::vaxis(const QString& tag, float value) {
    if (auto t = QFont::Tag::fromString(tag))
        m_font.setVariableAxis(*t, value);
    else
        qCWarning(lcFontBuilder) << "Unable to convert tag" << tag << "to QFont::Tag";
    return *this;
}

FontBuilder FontBuilder::vaxes(const QVariantMap& axes) {
    for (auto it = axes.constBegin(); it != axes.constEnd(); ++it) {
        if (it.value().canConvert<float>()) {
            if (auto tag = QFont::Tag::fromString(it.key()))
                m_font.setVariableAxis(*tag, it.value().toFloat());
            else
                qCWarning(lcFontBuilder) << "Unable to convert tag" << it.key() << "to QFont::Tag";
        } else {
            qCWarning(lcFontBuilder) << "Unable to convert value" << it.value() << "to float";
        }
    }
    return *this;
}

QFont FontBuilder::build() const {
    // Icons can inherit axes from adjacent text. Material Symbols Rounded has
    // no slant axis and clamps optical sizes below 20 to the same outlines.
    QFont font = m_font;
    if (font.family() == u"Material Symbols Rounded"_s) {
        font.unsetVariableAxis("slnt");
        if (font.isVariableAxisSet("opsz") && font.variableAxisValue("opsz") < 20)
            font.setVariableAxis("opsz", 20);
    }
    return font;
}

FontBuilder FontBuilder::fill(float value) {
    return vaxis(u"FILL"_s, value);
}

FontBuilder FontBuilder::grade(float value) {
    return vaxis(u"GRAD"_s, value);
}

FontBuilder FontBuilder::width(float value) {
    return vaxis(u"wdth"_s, value);
}

FontBuilder FontBuilder::scale(qreal factor) {
    return size(static_cast<int>(m_font.pointSize() * factor));
}

} // namespace caelestia::shell::config
