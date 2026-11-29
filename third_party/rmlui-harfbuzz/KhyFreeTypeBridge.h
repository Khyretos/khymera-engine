#pragma once
// KHY: what this font engine took from RmlUi's private Source/Core (FontEngineDefault/FontTypes.h and the
// face functions of FontEngineDefault/FreeTypeInterface.cpp, RmlUi 6.3, MIT), copied here so the engine
// builds against RmlUi's public headers only: RmlUi is a DLL on Windows, and its private functions are
// not exported from it. Renamed (KhyFreeType) so nothing clashes with the copies inside librmlui.

#include <RmlUi/Core/FontGlyph.h>
#include <RmlUi/Core/StyleTypes.h>
#include <RmlUi/Core/Types.h>

#include <cstdint>

namespace Rml {

using FontFaceHandleFreetype = uintptr_t;

struct FaceVariation {
	Style::FontWeight weight;
	uint16_t width;
	int named_instance_index;
};

inline bool operator<(const FaceVariation& a, const FaceVariation& b)
{
	if (a.weight == b.weight)
		return a.width < b.width;
	return a.weight < b.weight;
}

namespace KhyFreeType {
bool Initialise();
void Shutdown();
bool GetFaceVariations(Span<const byte> data, Vector<FaceVariation>& out_face_variations, int face_index);
FontFaceHandleFreetype LoadFace(Span<const byte> data, const String& source, int face_index, int named_style_index = 0);
bool ReleaseFace(FontFaceHandleFreetype face);
void GetFaceStyle(FontFaceHandleFreetype face, String* font_family, Style::FontStyle* style, Style::FontWeight* weight);
// From Source/Core/ComputeProperty.cpp: "'Noto Sans' [bold]", for log lines.
String GetFontFaceDescription(const String& font_family, Style::FontStyle style, Style::FontWeight weight);
} // namespace KhyFreeType

} // namespace Rml
