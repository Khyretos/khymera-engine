// Colour-blind-safe colour pairs (khy/ColourSafe.h).
#include "khy/ColourSafe.h"

#include <algorithm>
#include <cmath>

namespace khy::colour {

namespace {

float toLinear(float c) { return c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f); }
float toSrgb(float c) {
    c = std::clamp(c, 0.0f, 1.0f);
    return c <= 0.0031308f ? c * 12.92f : 1.055f * std::pow(c, 1.0f / 2.4f) - 0.055f;
}

// Rows of the 3 x 3 matrix, linear RGB in, linear RGB out.
struct Matrix {
    float m[3][3];
};

const Matrix& matrixOf(Vision v) {
    static const Matrix protan = { { { 0.152286f, 1.052583f, -0.204868f }, { 0.114503f, 0.786281f, 0.099216f }, { -0.003882f, -0.048116f, 1.051998f } } };
    static const Matrix deutan = { { { 0.367322f, 0.860646f, -0.227968f }, { 0.280085f, 0.672501f, 0.047413f }, { -0.011820f, 0.042940f, 0.968881f } } };
    static const Matrix tritan = { { { 1.255528f, -0.076749f, -0.178779f }, { -0.078411f, 0.930809f, 0.147602f }, { 0.004733f, 0.691367f, 0.303900f } } };
    return v == Vision::Protanopia ? protan : v == Vision::Deuteranopia ? deutan : tritan;
}

} // namespace

glm::vec3 simulate(glm::vec3 srgb, Vision vision) {
    if (vision == Vision::Normal) return srgb;
    const glm::vec3 lin{ toLinear(srgb.r), toLinear(srgb.g), toLinear(srgb.b) };
    const Matrix& m = matrixOf(vision);
    glm::vec3 out;
    for (int i = 0; i < 3; ++i) out[i] = toSrgb(m.m[i][0] * lin.x + m.m[i][1] * lin.y + m.m[i][2] * lin.z);
    return out;
}

float luminance(glm::vec3 srgb) { return 0.2126f * toLinear(srgb.r) + 0.7152f * toLinear(srgb.g) + 0.0722f * toLinear(srgb.b); }

float contrast(glm::vec3 a, glm::vec3 b, Vision vision) {
    const float la = luminance(simulate(a, vision)), lb = luminance(simulate(b, vision));
    return (std::max(la, lb) + 0.05f) / (std::min(la, lb) + 0.05f);
}

float worstContrast(glm::vec3 a, glm::vec3 b) {
    float worst = contrast(a, b, Vision::Normal);
    for (Vision v : { Vision::Protanopia, Vision::Deuteranopia, Vision::Tritanopia }) worst = std::min(worst, contrast(a, b, v));
    return worst;
}

} // namespace khy::colour
