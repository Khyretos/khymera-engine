#pragma once
// Credit: the colour-vision-deficiency matrices (protanopia, deuteranopia, tritanopia, severity 1.0, applied
// to linear RGB) are published in Machado, Oliveira and Fernandes, "A Physiologically-based Model for
// Simulation of Color Vision Deficiency", IEEE TVCG 15(6), 2009, building on Vienot, Brettel and Mollon,
// "Digital video colourmaps for checking the legibility of displays by dichromats", Color Research and
// Application 24(4), 1999. The contrast ratio is the WCAG 2.1 definition (W3C, relative luminance of sRGB).
// The numbers are theirs; the code is written anew.

#include <glm/glm.hpp>

namespace kke::colour {

// How a person with a colour vision deficiency sees colours.
enum class Vision { Normal, Protanopia, Deuteranopia, Tritanopia };

// The colour (sRGB, 0..1) as that person sees it.
glm::vec3 simulate(glm::vec3 srgb, Vision vision);
// WCAG relative luminance of an sRGB colour: 0 black .. 1 white.
float luminance(glm::vec3 srgb);
// WCAG contrast ratio of two colours as seen by `vision`: 1 identical .. 21 black on white.
float contrast(glm::vec3 a, glm::vec3 b, Vision vision = Vision::Normal);
// The lowest contrast ratio of the pair over normal vision and the three deficiencies: the pair is told
// apart by brightness for everyone when this is high enough (3 is the WCAG minimum for graphics).
float worstContrast(glm::vec3 a, glm::vec3 b);

} // namespace kke::colour
