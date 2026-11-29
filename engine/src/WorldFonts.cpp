#include "khy/WorldFonts.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <system_error>

namespace khy {

namespace {

std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    std::replace(s.begin(), s.end(), '_', '-');
    return s;
}

bool isFile(const std::string& path) {
    std::error_code ec;
    return std::filesystem::is_regular_file(path, ec);
}

} // namespace

CjkRegion cjkRegionFor(const std::string& language) {
    const std::string l = lower(language);
    if (l == "ko" || l.rfind("ko-", 0) == 0) return CjkRegion::Korean;
    if (l == "zh" || l.rfind("zh-", 0) == 0) {
        if (l.find("hk") != std::string::npos || l.find("mo") != std::string::npos) return CjkRegion::HongKong;
        if (l.find("tw") != std::string::npos || l.find("hant") != std::string::npos) return CjkRegion::TraditionalChinese;
        return CjkRegion::SimplifiedChinese;
    }
    return CjkRegion::Japanese;
}

int notoCjkFaceIndex(CjkRegion region) {
    switch (region) {
    case CjkRegion::Japanese: return 0;
    case CjkRegion::Korean: return 1;
    case CjkRegion::SimplifiedChinese: return 2;
    case CjkRegion::TraditionalChinese: return 3;
    case CjkRegion::HongKong: return 4;
    }
    return 0;
}

const std::vector<std::string>& shippedScripts() {
    static const std::vector<std::string> scripts{ "Thai",     "Devanagari", "Bengali",   "Gurmukhi", "Gujarati", "Oriya",
                                                   "Tamil",    "Telugu",     "Kannada",   "Malayalam", "Sinhala" };
    return scripts;
}

WorldFont systemCjkFont(CjkRegion region) {
    std::vector<WorldFont> candidates;
#if defined(_WIN32)
    std::string fonts = "C:\\Windows\\Fonts";
    if (const char* windir = std::getenv("WINDIR"); windir && *windir) fonts = std::string(windir) + "\\Fonts";
    switch (region) {
    case CjkRegion::SimplifiedChinese: candidates = { { fonts + "\\msyh.ttc", 0, "CJK", true }, { fonts + "\\simsun.ttc", 0, "CJK", true } }; break;
    case CjkRegion::TraditionalChinese:
    case CjkRegion::HongKong: candidates = { { fonts + "\\msjh.ttc", 0, "CJK", true }, { fonts + "\\mingliub.ttc", 0, "CJK", true } }; break;
    case CjkRegion::Korean: candidates = { { fonts + "\\malgun.ttf", 0, "CJK", true }, { fonts + "\\gulim.ttc", 0, "CJK", true } }; break;
    case CjkRegion::Japanese: candidates = { { fonts + "\\YuGothR.ttc", 0, "CJK", true }, { fonts + "\\meiryo.ttc", 0, "CJK", true }, { fonts + "\\msgothic.ttc", 0, "CJK", true } }; break;
    }
#elif defined(__ANDROID__)
    const int face = notoCjkFaceIndex(region);
    candidates = { { "/system/fonts/NotoSansCJK-Regular.ttc", face, "CJK", true } };
#elif defined(__APPLE__)
    switch (region) {
    case CjkRegion::Japanese: candidates = { { "/System/Library/Fonts/ヒラギノ角ゴシック W3.ttc", 0, "CJK", true } }; break;
    case CjkRegion::Korean: candidates = { { "/System/Library/Fonts/AppleSDGothicNeo.ttc", 0, "CJK", true } }; break;
    default: candidates = { { "/System/Library/Fonts/PingFang.ttc", 0, "CJK", true } }; break;
    }
#else
    // Debian/Ubuntu (fonts-noto-cjk), Arch (noto-fonts-cjk), Fedora (google-noto-sans-cjk-ttc-fonts).
    const int face = notoCjkFaceIndex(region);
    for (const char* p : { "/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc", "/usr/share/fonts/noto-cjk/NotoSansCJK-Regular.ttc",
                           "/usr/share/fonts/google-noto-cjk/NotoSansCJK-Regular.ttc", "/usr/share/fonts/google-noto-sans-cjk-fonts/NotoSansCJK-Regular.ttc",
                           "/usr/share/fonts/OTF/NotoSansCJK-Regular.ttc" })
        candidates.push_back({ p, face, "CJK", true });
#endif
    for (WorldFont& f : candidates)
        if (isFile(f.path)) {
            f.script = "CJK";
            f.system = true;
            return f;
        }
    return {};
}

std::vector<WorldFont> worldFonts(const std::string& language, const std::string& fontsDir, bool systemFonts) {
    std::vector<WorldFont> out;
    const std::filesystem::path dir(fontsDir);
    for (const std::string& script : shippedScripts()) {
        const std::string path = (dir / ("NotoSans" + script + "-Regular.ttf")).string();
        if (isFile(path)) out.push_back({ path, 0, script, false });
    }
    const CjkRegion region = cjkRegionFor(language);
    const std::string cjk = (dir / "NotoSansCJK-Regular.ttc").string();
    if (isFile(cjk)) out.push_back({ cjk, notoCjkFaceIndex(region), "CJK", false });
    else if (systemFonts)
        if (WorldFont f = systemCjkFont(region); !f.path.empty()) out.push_back(f);
    return out;
}

} // namespace khy
