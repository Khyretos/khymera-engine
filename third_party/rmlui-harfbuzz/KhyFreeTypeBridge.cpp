// KHY: the face functions of RmlUi 6.3's Source/Core/FontEngineDefault/FreeTypeInterface.cpp (MIT,
// LICENSE.txt), unchanged but for the namespace (KhyFreeType) and the includes. See KhyFreeTypeBridge.h.
#include "KhyFreeTypeBridge.h"
#include <RmlUi/Core/Log.h>
#include <RmlUi/Core/StringUtilities.h>
#include <RmlUi/Core/TypeConverter.h>
#include <algorithm>
#include <ft2build.h>
#include <limits.h>
#include <string.h>
#include FT_FREETYPE_H
#include FT_MULTIPLE_MASTERS_H
#include FT_TRUETYPE_TABLES_H

namespace Rml {

static FT_Library ft_library = nullptr;

static int ConvertFixed16_16ToInt(int32_t fx)
{
	return fx / 0x10000;
}

bool KhyFreeType::Initialise()
{
	RMLUI_ASSERT(!ft_library);

	FT_Error result = FT_Init_FreeType(&ft_library);
	if (result != 0)
	{
		Log::Message(Log::LT_ERROR, "Failed to initialise FreeType, error %d.", result);
		Shutdown();
		return false;
	}

	return true;
}

void KhyFreeType::Shutdown()
{
	if (ft_library != nullptr)
	{
		FT_Done_FreeType(ft_library);
		ft_library = nullptr;
	}
}

bool KhyFreeType::GetFaceVariations(Span<const byte> data, Vector<FaceVariation>& out_face_variations, int face_index)
{
	RMLUI_ASSERT(ft_library);

	FT_Face face = nullptr;
	FT_Error error = FT_New_Memory_Face(ft_library, static_cast<const FT_Byte*>(data.data()), static_cast<FT_Long>(data.size()), face_index, &face);
	if (error)
		return false;

	FT_MM_Var* var = nullptr;
	error = FT_Get_MM_Var(face, &var);
	if (error)
		return true;

	unsigned int axis_index_weight = 0;
	unsigned int axis_index_width = 1;

	const unsigned int num_axis = var->num_axis;
	for (unsigned int i = 0; i < num_axis; i++)
	{
		switch (var->axis[i].tag)
		{
		case 0x77676874: // 'wght'
			axis_index_weight = i;
			break;
		case 0x77647468: // 'wdth'
			axis_index_width = i;
			break;
		}
	}

	if (num_axis > 0)
	{
		for (unsigned int i = 0; i < var->num_namedstyles; i++)
		{
			uint16_t weight = (axis_index_weight < num_axis ? (uint16_t)ConvertFixed16_16ToInt(var->namedstyle[i].coords[axis_index_weight]) : 0);
			uint16_t width = (axis_index_width < num_axis ? (uint16_t)ConvertFixed16_16ToInt(var->namedstyle[i].coords[axis_index_width]) : 0);
			int named_instance_index = (i + 1);

			out_face_variations.push_back(FaceVariation{weight == 0 ? Style::FontWeight::Normal : (Style::FontWeight)weight,
				width == 0 ? (uint16_t)100 : width, named_instance_index});
		}
	}

	std::sort(out_face_variations.begin(), out_face_variations.end());

#if FREETYPE_MAJOR >= 2 && FREETYPE_MINOR >= 9
	FT_Done_MM_Var(ft_library, var);
#endif

	FT_Done_Face(face);

	return true;
}

FontFaceHandleFreetype KhyFreeType::LoadFace(Span<const byte> data, const String& source, int face_index, int named_style_index)
{
	RMLUI_ASSERT(ft_library);

	FT_Face face = nullptr;
	FT_Error error = FT_New_Memory_Face(ft_library, static_cast<const FT_Byte*>(data.data()), static_cast<FT_Long>(data.size()),
		(named_style_index << 16) | face_index, &face);

	if (error)
	{
		Log::Message(Log::LT_ERROR, "FreeType error %d while loading face from %s.", error, source.c_str());
		return 0;
	}

	// Initialise the character mapping on the face.
	if (face->charmap == nullptr)
	{
		FT_Select_Charmap(face, FT_ENCODING_APPLE_ROMAN);
		if (face->charmap == nullptr)
		{
			Log::Message(Log::LT_ERROR, "Font face (from %s) does not contain a Unicode or Apple Roman character map.", source.c_str());
			FT_Done_Face(face);
			return 0;
		}
	}

	return (FontFaceHandleFreetype)face;
}

bool KhyFreeType::ReleaseFace(FontFaceHandleFreetype in_face)
{
	FT_Face face = (FT_Face)in_face;
	FT_Error error = FT_Done_Face(face);

	return (error == 0);
}

void KhyFreeType::GetFaceStyle(FontFaceHandleFreetype in_face, String* font_family, Style::FontStyle* style, Style::FontWeight* weight)
{
	FT_Face face = (FT_Face)in_face;

	if (font_family)
		*font_family = face->family_name;
	if (style)
		*style = face->style_flags & FT_STYLE_FLAG_ITALIC ? Style::FontStyle::Italic : Style::FontStyle::Normal;

	if (weight)
	{
		TT_OS2* font_table = (TT_OS2*)FT_Get_Sfnt_Table(face, FT_SFNT_OS2);
		if (font_table && font_table->usWeightClass != 0)
			*weight = (Style::FontWeight)font_table->usWeightClass;
		else
			*weight = (face->style_flags & FT_STYLE_FLAG_BOLD) == FT_STYLE_FLAG_BOLD ? Style::FontWeight::Bold : Style::FontWeight::Normal;
	}
}

String KhyFreeType::GetFontFaceDescription(const String& font_family, Style::FontStyle style, Style::FontWeight weight)
{
	String font_attributes;

	if (style == Style::FontStyle::Italic)
		font_attributes += "italic, ";
	if (weight == Style::FontWeight::Bold)
		font_attributes += "bold, ";
	else if (weight != Style::FontWeight::Auto && weight != Style::FontWeight::Normal)
		font_attributes += "weight=" + ToString((int)weight) + ", ";

	if (font_attributes.empty())
		font_attributes = "regular";
	else
		font_attributes.resize(font_attributes.size() - 2);

	return CreateString("'%s' [%s]", font_family.c_str(), font_attributes.c_str());
}

} // namespace Rml
