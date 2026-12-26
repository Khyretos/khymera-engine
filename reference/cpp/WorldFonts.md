# khy/WorldFonts.h

The fonts that let the game UI show every language (docs/LOCALIZATION.md "Fonts"): Thai and the Indic scripts ship with every game (small Noto fonts in assets/fonts), Chinese, Japanese and Korean come from one Noto Sans CJK collection fetched at configure time (19 MB, not in the repository) or, when it is missing, from the fonts the system has. The UI loads them as fallback faces, so any text node can mix scripts.

- `struct WorldFont`: The fonts that let the game UI show every language (docs/LOCALIZATION.md "Fonts"): Thai and the Indic scripts ship with every game (small Noto fonts in assets/fonts), Chinese, Japanese and Korean come from one Noto Sans CJK collection fetched at configure time (19 MB, not in the repository) or, when it is missing, from the fonts the system has. The UI loads them as fallback faces, so any text node can mix scripts.
- `enum class CjkRegion : uint8_t`: Which face of a CJK collection suits a language: Han characters are drawn differently in Japan, Korea, mainland China, Taiwan and Hong Kong. "ja" and anything else -> JP, "ko" -> KR, "zh" / "zh-CN" / "zh-Hans" -> SC, "zh-TW" / "zh-Hant" -> TC, "zh-HK" / "zh-MO" -> HK.
- `CjkRegion cjkRegionFor(const std::string& language)`: as listed above
- `int notoCjkFaceIndex(CjkRegion region)`: The face index of that region in NotoSansCJK-Regular.ttc (JP 0, KR 1, SC 2, TC 3, HK 4).
- `const std::vector<std::string>& shippedScripts()`: The scripts shipped as their own font files, in load order.
- `std::vector<WorldFont> worldFonts(const std::string& language, const std::string& fontsDir = "", bool systemFonts = true)`: The fallback fonts to load for `language`, in order: the shipped scripts found in `fontsDir`, then the CJK face for the language (shipped, or the system's when `systemFonts` is on and the shipped one is missing).
- `WorldFont systemCjkFont(CjkRegion region)`: The system's CJK font for a region, if the platform has a known one: Windows (Microsoft YaHei, JhengHei, Yu Gothic, Malgun Gothic), Linux (Noto Sans CJK from the distribution), Android, macOS. Empty path if none.
