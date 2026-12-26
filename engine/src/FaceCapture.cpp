#include "khy/FaceCapture.h"
#include "khy/JsonRead.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <sstream>
#include <utility>

namespace khy {

namespace {

// XrFaceParameterIndicesANDROID 0..67, without XR_FACE_PARAMETER_INDICES_ and _ANDROID, in camelCase.
constexpr std::array<const char*, kFaceShapes> kNames = {
    "browLowererL", "browLowererR", "cheekPuffL", "cheekPuffR", "cheekRaiserL", "cheekRaiserR", "cheekSuckL", "cheekSuckR",
    "chinRaiserB", "chinRaiserT", "dimplerL", "dimplerR", "eyesClosedL", "eyesClosedR", "eyesLookDownL", "eyesLookDownR",
    "eyesLookLeftL", "eyesLookLeftR", "eyesLookRightL", "eyesLookRightR", "eyesLookUpL", "eyesLookUpR", "innerBrowRaiserL",
    "innerBrowRaiserR", "jawDrop", "jawSidewaysLeft", "jawSidewaysRight", "jawThrust", "lidTightenerL", "lidTightenerR",
    "lipCornerDepressorL", "lipCornerDepressorR", "lipCornerPullerL", "lipCornerPullerR", "lipFunnelerLB", "lipFunnelerLT",
    "lipFunnelerRB", "lipFunnelerRT", "lipPressorL", "lipPressorR", "lipPuckerL", "lipPuckerR", "lipStretcherL", "lipStretcherR",
    "lipSuckLB", "lipSuckLT", "lipSuckRB", "lipSuckRT", "lipTightenerL", "lipTightenerR", "lipsToward", "lowerLipDepressorL",
    "lowerLipDepressorR", "mouthLeft", "mouthRight", "noseWrinklerL", "noseWrinklerR", "outerBrowRaiserL", "outerBrowRaiserR",
    "upperLidRaiserL", "upperLidRaiserR", "upperLipRaiserL", "upperLipRaiserR", "tongueOut", "tongueLeft", "tongueRight",
    "tongueUp", "tongueDown",
};

// Lower case without '_', '-', '.' and spaces (FaceRig's rule): "Fcl_EYE_Close_L" = "fcleyeclosel".
std::string squash(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (const char c : s)
        if (c != '_' && c != '-' && c != ' ' && c != '.') out.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
    return out;
}

// Apple ARKit's 52 (MediaPipe's names) -> the OpenXR shapes each stands for. ARKit "Left" is taken as the face's own
// left, as OpenXR's L [theory: FaceRetarget::mirror fixes a take that comes out mirrored]. An eye looking "in" (to the
// nose) looks towards the other side: the left eye's In is a look to the right.
struct ArkitShape {
    const char* name;
    std::vector<const char*> to;
};
const std::vector<ArkitShape>& arkitShapes() {
    static const std::vector<ArkitShape> k = {
        { "browDownLeft", { "browLowererL" } },
        { "browDownRight", { "browLowererR" } },
        { "browInnerUp", { "innerBrowRaiserL", "innerBrowRaiserR" } },
        { "browOuterUpLeft", { "outerBrowRaiserL" } },
        { "browOuterUpRight", { "outerBrowRaiserR" } },
        { "cheekPuff", { "cheekPuffL", "cheekPuffR" } },
        { "cheekSquintLeft", { "cheekRaiserL" } },
        { "cheekSquintRight", { "cheekRaiserR" } },
        { "eyeBlinkLeft", { "eyesClosedL" } },
        { "eyeBlinkRight", { "eyesClosedR" } },
        { "eyeLookDownLeft", { "eyesLookDownL" } },
        { "eyeLookDownRight", { "eyesLookDownR" } },
        { "eyeLookInLeft", { "eyesLookRightL" } },
        { "eyeLookInRight", { "eyesLookLeftR" } },
        { "eyeLookOutLeft", { "eyesLookLeftL" } },
        { "eyeLookOutRight", { "eyesLookRightR" } },
        { "eyeLookUpLeft", { "eyesLookUpL" } },
        { "eyeLookUpRight", { "eyesLookUpR" } },
        { "eyeSquintLeft", { "lidTightenerL" } },
        { "eyeSquintRight", { "lidTightenerR" } },
        { "eyeWideLeft", { "upperLidRaiserL" } },
        { "eyeWideRight", { "upperLidRaiserR" } },
        { "jawForward", { "jawThrust" } },
        { "jawLeft", { "jawSidewaysLeft" } },
        { "jawOpen", { "jawDrop" } },
        { "jawRight", { "jawSidewaysRight" } },
        { "mouthClose", { "lipsToward" } },
        { "mouthDimpleLeft", { "dimplerL" } },
        { "mouthDimpleRight", { "dimplerR" } },
        { "mouthFrownLeft", { "lipCornerDepressorL" } },
        { "mouthFrownRight", { "lipCornerDepressorR" } },
        { "mouthFunnel", { "lipFunnelerLB", "lipFunnelerLT", "lipFunnelerRB", "lipFunnelerRT" } },
        { "mouthLeft", { "mouthLeft" } },
        { "mouthLowerDownLeft", { "lowerLipDepressorL" } },
        { "mouthLowerDownRight", { "lowerLipDepressorR" } },
        { "mouthPressLeft", { "lipPressorL" } },
        { "mouthPressRight", { "lipPressorR" } },
        { "mouthPucker", { "lipPuckerL", "lipPuckerR" } },
        { "mouthRight", { "mouthRight" } },
        { "mouthRollLower", { "lipSuckLB", "lipSuckRB" } },
        { "mouthRollUpper", { "lipSuckLT", "lipSuckRT" } },
        { "mouthShrugLower", { "chinRaiserB" } },
        { "mouthShrugUpper", { "chinRaiserT" } },
        { "mouthSmileLeft", { "lipCornerPullerL" } },
        { "mouthSmileRight", { "lipCornerPullerR" } },
        { "mouthStretchLeft", { "lipStretcherL" } },
        { "mouthStretchRight", { "lipStretcherR" } },
        { "mouthUpperUpLeft", { "upperLipRaiserL" } },
        { "mouthUpperUpRight", { "upperLipRaiserR" } },
        { "noseSneerLeft", { "noseWrinklerL" } },
        { "noseSneerRight", { "noseWrinklerR" } },
        { "tongueOut", { "tongueOut" } },
    };
    return k;
}

// Names other rigs give an OpenXR shape when they have neither its own nor an ARKit one, best first, with the share
// of the shape that moves them (VRoid's Fcl_*, VRM 0.x/1.0 presets, Oculus/ReadyPlayerMe visemes).
const std::map<std::string, std::vector<std::pair<const char*, float>>>& otherNames() {
    static const std::map<std::string, std::vector<std::pair<const char*, float>>> k = {
        { "eyesClosedL", { { "Fcl_EYE_Close_L", 1.0f }, { "blinkLeft", 1.0f }, { "blink_l", 1.0f }, { "Fcl_EYE_Close", 0.5f }, { "blink", 0.5f } } },
        { "eyesClosedR", { { "Fcl_EYE_Close_R", 1.0f }, { "blinkRight", 1.0f }, { "blink_r", 1.0f }, { "Fcl_EYE_Close", 0.5f }, { "blink", 0.5f } } },
        { "jawDrop", { { "Fcl_MTH_A", 1.0f }, { "aa", 1.0f }, { "viseme_aa", 1.0f }, { "mouthOpen", 1.0f } } },
        { "lipPuckerL", { { "Fcl_MTH_U", 0.5f }, { "ou", 0.5f }, { "viseme_U", 0.5f } } },
        { "lipPuckerR", { { "Fcl_MTH_U", 0.5f }, { "ou", 0.5f }, { "viseme_U", 0.5f } } },
        { "lipStretcherL", { { "Fcl_MTH_I", 0.5f }, { "ih", 0.5f }, { "viseme_I", 0.5f } } },
        { "lipStretcherR", { { "Fcl_MTH_I", 0.5f }, { "ih", 0.5f }, { "viseme_I", 0.5f } } },
        { "lipFunnelerLB", { { "Fcl_MTH_O", 0.25f }, { "oh", 0.25f }, { "viseme_O", 0.25f } } },
        { "lipFunnelerLT", { { "Fcl_MTH_O", 0.25f }, { "oh", 0.25f }, { "viseme_O", 0.25f } } },
        { "lipFunnelerRB", { { "Fcl_MTH_O", 0.25f }, { "oh", 0.25f }, { "viseme_O", 0.25f } } },
        { "lipFunnelerRT", { { "Fcl_MTH_O", 0.25f }, { "oh", 0.25f }, { "viseme_O", 0.25f } } },
        // A smile is the mouth's corners going up, its lips where they were: VRoid's Fun (it lifts the lower lip a
        // little). Its Joy opens the mouth wider than A does (1.64 of A's drop on the sample's lower lip, measured), so
        // a closed-lip smile came out wide open (G893 round 3, BUILD on b6f744455 at 11.4 s). An open smile still
        // opens: jawDrop drives A.
        { "lipCornerPullerL", { { "Fcl_MTH_Fun", 0.5f }, { "mouthSmile", 0.5f }, { "smile", 0.5f }, { "Fcl_MTH_Joy", 0.5f } } },
        { "lipCornerPullerR", { { "Fcl_MTH_Fun", 0.5f }, { "mouthSmile", 0.5f }, { "smile", 0.5f }, { "Fcl_MTH_Joy", 0.5f } } },
        { "lipCornerDepressorL", { { "Fcl_MTH_Sorrow", 0.5f }, { "mouthFrown", 0.5f } } },
        { "lipCornerDepressorR", { { "Fcl_MTH_Sorrow", 0.5f }, { "mouthFrown", 0.5f } } },
        { "browLowererL", { { "Fcl_BRW_Angry", 0.5f }, { "browDown", 0.5f } } },
        { "browLowererR", { { "Fcl_BRW_Angry", 0.5f }, { "browDown", 0.5f } } },
        { "innerBrowRaiserL", { { "Fcl_BRW_Sorrow", 0.5f } } },
        { "innerBrowRaiserR", { { "Fcl_BRW_Sorrow", 0.5f } } },
        { "outerBrowRaiserL", { { "Fcl_BRW_Surprised", 0.5f }, { "browUp", 0.5f } } },
        { "outerBrowRaiserR", { { "Fcl_BRW_Surprised", 0.5f }, { "browUp", 0.5f } } },
        { "upperLidRaiserL", { { "Fcl_EYE_Surprised", 0.5f } } },
        { "upperLidRaiserR", { { "Fcl_EYE_Surprised", 0.5f } } },
    };
    return k;
}

// The other side's name: an L/R ending (or LB/LT/RB/RT) and the words Left/Right swapped.
std::string mirrorName(std::string n) {
    const size_t len = n.size();
    auto swapChar = [](char& c) { c = c == 'L' ? 'R' : (c == 'R' ? 'L' : c); };
    if (len >= 2 && (n[len - 2] == 'L' || n[len - 2] == 'R') && (n[len - 1] == 'B' || n[len - 1] == 'T')) swapChar(n[len - 2]);
    else if (len >= 2 && (n[len - 1] == 'L' || n[len - 1] == 'R') && std::islower(static_cast<unsigned char>(n[len - 2]))) swapChar(n[len - 1]);
    const size_t l = n.find("Left"), r = n.find("Right");
    if (l != std::string::npos) n.replace(l, 4, "Right");
    else if (r != std::string::npos) n.replace(r, 5, "Left");
    return n;
}

std::string trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
    return s.substr(a, b - a);
}

std::vector<std::string> splitCommas(const std::string& line) {
    std::vector<std::string> out;
    std::string cell;
    std::istringstream in(line);
    while (std::getline(in, cell, ',')) out.push_back(trim(cell));
    return out;
}

// MediaPipe's blink score from a real face (G893 round 3, BUILD on b6f744455): a shut eye scored 0.76-0.86, an open
// one stays under about 0.2, so a blink drove the lids only part way and the irises showed. The score is spread
// over 0..1 between those: under kBlinkOpen counts as open, over kBlinkShut as shut, eased between.
constexpr float kBlinkOpen = 0.2f, kBlinkShut = 0.65f;
float mediapipeBlinkReach(float v) {
    const float t = std::clamp((v - kBlinkOpen) / (kBlinkShut - kBlinkOpen), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

// "# khy face take 1, rate 30, source mediapipe": the rate and source after the first comma.
void readFirstLine(const std::string& line, float& rate, std::string& source) {
    for (const std::string& cell : splitCommas(line)) {
        if (cell.rfind("rate ", 0) == 0) {
            const float r = std::strtof(cell.c_str() + 5, nullptr);
            if (r > 0.0f) rate = r;
        } else if (cell.rfind("source ", 0) == 0) {
            source = trim(cell.substr(7));
        }
    }
}

// Lines of a CSV text: the first ('#') line, the header and the number rows (blank and other '#' lines skipped).
struct Csv {
    std::string first;
    std::vector<std::string> header;
    std::vector<std::vector<float>> rows;
};
Csv parseCsv(const std::string& text) {
    Csv csv;
    std::istringstream in(text);
    std::string line;
    bool firstSeen = false;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        const std::string t = trim(line);
        if (t.empty()) continue;
        if (t[0] == '#') {
            if (!firstSeen) csv.first = t;
            firstSeen = true;
            continue;
        }
        firstSeen = true;
        if (csv.header.empty()) {
            csv.header = splitCommas(t);
            continue;
        }
        std::vector<float> row;
        for (const std::string& cell : splitCommas(t)) row.push_back(cell.empty() ? 0.0f : std::strtof(cell.c_str(), nullptr));
        row.resize(csv.header.size(), 0.0f);
        csv.rows.push_back(std::move(row));
    }
    return csv;
}

// Rows sampled at `rate` from their `time` column (linear between rows), or the rows as they are without one.
std::vector<std::vector<float>> resample(const std::vector<std::vector<float>>& rows, int timeColumn, float& rate) {
    if (timeColumn < 0 || rows.size() < 2) return rows;
    const size_t tc = size_t(timeColumn);
    const float t0 = rows.front()[tc], t1 = rows.back()[tc];
    if (!(t1 > t0)) return rows;
    if (!(rate > 0.0f)) rate = std::clamp(std::round(float(rows.size() - 1) / (t1 - t0)), 1.0f, 240.0f);
    // Already one row per frame at this rate (a file this code wrote): kept exactly, so a save after a load is the same text.
    bool steady = true;
    for (size_t f = 0; f < rows.size() && steady; ++f) steady = std::fabs(rows[f][tc] - t0 - float(f) / rate) < 0.25f / rate;
    if (steady) return rows;
    const size_t n = size_t(std::floor((t1 - t0) * rate + 1e-3f)) + 1;
    std::vector<std::vector<float>> out(n);
    size_t k = 0;
    for (size_t f = 0; f < n; ++f) {
        const float t = t0 + float(f) / rate;
        while (k + 2 < rows.size() && rows[k + 1][tc] <= t) ++k;
        const std::vector<float>& a = rows[k];
        const std::vector<float>& b = rows[std::min(k + 1, rows.size() - 1)];
        const float span = b[tc] - a[tc];
        const float u = span > 1e-9f ? std::clamp((t - a[tc]) / span, 0.0f, 1.0f) : 0.0f;
        out[f].resize(a.size());
        for (size_t c = 0; c < a.size(); ++c) out[f][c] = a[c] + (b[c] - a[c]) * u;
    }
    return out;
}

void appendNumber(std::string& out, float v) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%.4f", double(v));
    out += buf;
}

} // namespace

const std::array<const char*, kFaceShapes>& faceShapeNames() { return kNames; }

int faceShapeIndex(const std::string& name) {
    static const std::map<std::string, int> byName = [] {
        std::map<std::string, int> m;
        for (size_t i = 0; i < kFaceShapes; ++i) m[squash(kNames[i])] = int(i);
        return m;
    }();
    const auto it = byName.find(squash(name));
    return it == byName.end() ? -1 : it->second;
}

FaceRegion faceShapeRegion(size_t shape) {
    if (shape >= kFaceShapes) return FaceRegion::Lower;
    const std::string n = kNames[shape];
    const bool upper = n.rfind("browLowerer", 0) == 0 || n.rfind("eyes", 0) == 0 || n.rfind("innerBrowRaiser", 0) == 0 ||
                       n.rfind("lidTightener", 0) == 0 || n.rfind("outerBrowRaiser", 0) == 0;
    if (!upper) return FaceRegion::Lower;
    return n.back() == 'L' ? FaceRegion::UpperLeft : FaceRegion::UpperRight;
}

size_t faceShapeMirror(size_t shape) {
    static const std::array<size_t, kFaceShapes> mirrored = [] {
        std::array<size_t, kFaceShapes> m{};
        for (size_t i = 0; i < kFaceShapes; ++i) {
            const int j = faceShapeIndex(mirrorName(kNames[i]));
            m[i] = j >= 0 ? size_t(j) : i;
        }
        return m;
    }();
    return shape < kFaceShapes ? mirrored[shape] : shape;
}

bool addArkitShape(const std::string& arkitName, float weight, std::array<float, kFaceShapes>& openXr) {
    static const std::map<std::string, std::vector<size_t>> byName = [] {
        std::map<std::string, std::vector<size_t>> m;
        for (const ArkitShape& a : arkitShapes()) {
            std::vector<size_t>& to = m[squash(a.name)];
            for (const char* t : a.to) to.push_back(size_t(faceShapeIndex(t)));
        }
        m[squash("_neutral")]; // MediaPipe's first score: known, moves nothing
        return m;
    }();
    const auto it = byName.find(squash(arkitName));
    if (it == byName.end()) return false;
    for (const size_t i : it->second) openXr[i] = std::clamp(openXr[i] + weight, 0.0f, 1.0f);
    return true;
}

bool readFaceTake(const std::string& text, FaceTake& out, std::string* error) {
    out = FaceTake{};
    const Csv csv = parseCsv(text);
    float rate = 0.0f;
    readFirstLine(csv.first, rate, out.source);
    if (csv.header.empty() || csv.rows.empty()) {
        if (error) *error = "no frames: a take needs a header line of column names and one line per frame";
        return false;
    }
    // What each column is: time, an OpenXR shape, an ARKit name (a MediaPipe blink score of its own), a confidence,
    // or nothing. A take written back has OpenXR columns, so its blinks are not spread twice.
    enum class Kind { None, Time, OpenXr, Arkit, Blink, Conf };
    const bool mediapipe = squash(out.source) == "mediapipe";
    std::vector<Kind> kind(csv.header.size(), Kind::None);
    std::vector<int> index(csv.header.size(), -1);
    int timeColumn = -1;
    bool anyConf = false, anyShape = false;
    for (size_t c = 0; c < csv.header.size(); ++c) {
        const std::string h = squash(csv.header[c]);
        std::array<float, kFaceShapes> probe{};
        if (h == "time" || h == "t" || h == "seconds") {
            kind[c] = Kind::Time;
            timeColumn = int(c);
        } else if (h == "conflower" || h == "confupperl" || h == "confupperr") {
            kind[c] = Kind::Conf;
            index[c] = h == "conflower" ? 0 : (h == "confupperl" ? 1 : 2);
            anyConf = true;
        } else if (const int i = faceShapeIndex(csv.header[c]); i >= 0) {
            kind[c] = Kind::OpenXr;
            index[c] = i;
            anyShape = true;
        } else if (addArkitShape(csv.header[c], 0.0f, probe)) {
            kind[c] = mediapipe && (h == "eyeblinkleft" || h == "eyeblinkright") ? Kind::Blink : Kind::Arkit;
            anyShape = true;
        }
    }
    if (!anyShape) {
        if (error) *error = "no face shape columns: name them as OpenXR (jawDrop) or ARKit (jawOpen) shapes";
        return false;
    }
    if (rate <= 0.0f && timeColumn < 0) rate = 30.0f;
    const std::vector<std::vector<float>> rows = resample(csv.rows, timeColumn, rate);
    out.rate = rate > 0.0f ? rate : 30.0f;
    out.frames.resize(rows.size());
    if (anyConf) out.confidence.assign(rows.size(), { 1.0f, 1.0f, 1.0f });
    for (size_t f = 0; f < rows.size(); ++f) {
        std::array<float, kFaceShapes>& w = out.frames[f];
        w.fill(0.0f);
        for (size_t c = 0; c < rows[f].size() && c < kind.size(); ++c) {
            const float v = rows[f][c];
            if (kind[c] == Kind::OpenXr) w[size_t(index[c])] = std::clamp(w[size_t(index[c])] + v, 0.0f, 1.0f);
            else if (kind[c] == Kind::Arkit) addArkitShape(csv.header[c], std::clamp(v, 0.0f, 1.0f), w);
            else if (kind[c] == Kind::Blink) addArkitShape(csv.header[c], mediapipeBlinkReach(v), w);
            else if (kind[c] == Kind::Conf) out.confidence[f][size_t(index[c])] = std::clamp(v, 0.0f, 1.0f);
        }
    }
    return true;
}

std::string writeFaceTake(const FaceTake& take) {
    std::string out = "# khy face take 1, rate ";
    appendNumber(out, take.rate);
    if (!take.source.empty()) out += ", source " + take.source;
    out += "\ntime";
    for (const char* n : kNames) out += std::string(",") + n;
    const bool conf = take.confidence.size() == take.frames.size() && !take.frames.empty();
    if (conf) out += ",confLower,confUpperL,confUpperR";
    out += '\n';
    for (size_t f = 0; f < take.frames.size(); ++f) {
        appendNumber(out, float(f) / take.rate);
        for (const float v : take.frames[f]) {
            out += ',';
            appendNumber(out, v);
        }
        if (conf)
            for (const float v : take.confidence[f]) {
                out += ',';
                appendNumber(out, v);
            }
        out += '\n';
    }
    return out;
}

void holdUnconfidentFaceRegions(FaceTake& take, float cut) {
    if (take.confidence.size() != take.frames.size()) return;
    std::array<bool, 3> haveGood{};
    std::array<float, kFaceShapes> lastGood{};
    for (size_t f = 0; f < take.frames.size(); ++f) {
        for (size_t s = 0; s < kFaceShapes; ++s) {
            const size_t r = size_t(faceShapeRegion(s));
            if (take.confidence[f][r] >= cut) lastGood[s] = take.frames[f][s];
            else if (haveGood[r]) take.frames[f][s] = lastGood[s];
        }
        for (size_t r = 0; r < 3; ++r) haveGood[r] = haveGood[r] || take.confidence[f][r] >= cut;
    }
}

FaceRetarget guessFaceRetarget(const std::vector<std::string>& morphNames) {
    std::map<std::string, std::string> have; // squashed -> the model's own spelling (first one wins)
    for (const std::string& m : morphNames) have.emplace(squash(m), m);
    // VRoid prefixes its shapes with the mesh and material ("Face.M_F00_000_00_Fcl_EYE_Close_L"): the Fcl_ part is
    // the name, as FaceRig::bind reads it (G893: the sample's take found no shape before this).
    for (const std::string& m : morphNames) {
        const std::string k = squash(m);
        if (const size_t fcl = k.find("fcl"); fcl != std::string::npos && fcl > 0) have.emplace(k.substr(fcl), m);
    }
    auto find = [&](const std::string& n) -> const std::string* {
        const auto it = have.find(squash(n));
        return it == have.end() ? nullptr : &it->second;
    };
    // ARKit names by the OpenXR shapes they feed (and how many: a two-to-one shape takes half of each).
    std::map<std::string, std::pair<std::string, float>> arkitFor;
    for (const ArkitShape& a : arkitShapes())
        for (const char* t : a.to) arkitFor.emplace(t, std::make_pair(std::string(a.name), 1.0f / float(a.to.size())));
    FaceRetarget table;
    for (const char* shape : kNames) {
        if (const std::string* own = find(shape)) {
            table.rows.push_back({ shape, *own, 1.0f });
            continue;
        }
        if (const auto a = arkitFor.find(shape); a != arkitFor.end())
            if (const std::string* m = find(a->second.first)) {
                table.rows.push_back({ shape, *m, a->second.second });
                continue;
            }
        if (const auto o = otherNames().find(shape); o != otherNames().end())
            for (const auto& [name, share] : o->second)
                if (const std::string* m = find(name)) {
                    table.rows.push_back({ shape, *m, share });
                    break;
                }
    }
    return table;
}

std::vector<std::string> faceShapesUnmapped(const FaceRetarget& table) {
    std::array<bool, kFaceShapes> used{};
    for (const FaceRetarget::Row& r : table.rows)
        if (const int i = faceShapeIndex(r.from); i >= 0 && !r.to.empty()) used[size_t(i)] = true;
    std::vector<std::string> out;
    for (size_t i = 0; i < kFaceShapes; ++i)
        if (!used[i]) out.emplace_back(kNames[i]);
    return out;
}

std::vector<std::string> faceRetargetMorphs(const FaceRetarget& table) {
    std::vector<std::string> out;
    for (const FaceRetarget::Row& r : table.rows)
        if (!r.to.empty() && std::find(out.begin(), out.end(), r.to) == out.end()) out.push_back(r.to);
    return out;
}

std::vector<float> retargetFaceFrame(const std::array<float, kFaceShapes>& weights, const FaceRetarget& table, const std::vector<std::string>& morphs) {
    std::vector<float> out(morphs.size(), 0.0f);
    for (const FaceRetarget::Row& r : table.rows) {
        const int i = faceShapeIndex(r.from);
        if (i < 0) continue;
        const auto it = std::find(morphs.begin(), morphs.end(), r.to);
        if (it == morphs.end()) continue;
        const size_t from = table.mirror ? faceShapeMirror(size_t(i)) : size_t(i);
        out[size_t(it - morphs.begin())] += weights[from] * r.scale;
    }
    for (float& v : out) v = std::clamp(v, 0.0f, 1.0f);
    return out;
}

std::string writeFaceRetarget(const FaceRetarget& table) {
    nlohmann::json j;
    j["version"] = 1;
    j["mirror"] = table.mirror;
    j["smoothing"] = table.smoothing;
    nlohmann::json rows = nlohmann::json::array();
    for (const FaceRetarget::Row& r : table.rows) rows.push_back({ { "from", r.from }, { "to", r.to }, { "scale", r.scale } });
    j["rows"] = std::move(rows);
    return j.dump(2) + "\n";
}

bool readFaceRetarget(const std::string& text, FaceRetarget& out, std::string* error) try {
    const nlohmann::json j = nlohmann::json::parse(text, nullptr, false);
    if (j.is_discarded() || !j.is_object() || !j.contains("rows") || !j["rows"].is_array()) {
        if (error) *error = "not a face retarget table: wants an object with a \"rows\" array";
        return false;
    }
    FaceRetarget t;
    t.mirror = j.value("mirror", false);
    t.smoothing = std::max(j.value("smoothing", 0.04f), 0.0f);
    for (const nlohmann::json& r : j["rows"]) {
        if (!r.is_object()) continue;
        FaceRetarget::Row row;
        row.from = r.value("from", std::string());
        row.to = r.value("to", std::string());
        row.scale = r.value("scale", 1.0f);
        if (faceShapeIndex(row.from) < 0 || row.to.empty()) continue;
        row.from = kNames[size_t(faceShapeIndex(row.from))]; // the canonical spelling
        t.rows.push_back(std::move(row));
    }
    out = std::move(t);
    return true;
} catch (const std::exception& e) {
    return jsonread::refused(error, e);
}

namespace {

// The clip's bone frames: `model`'s rest pose at every frame.
void restFrames(const ModelData& model, size_t frames, ModelAnimation& clip) {
    std::vector<glm::mat4> rest(model.bones.size());
    for (size_t b = 0; b < model.bones.size(); ++b) rest[b] = model.bones[b].localRest;
    const size_t count = std::max<size_t>(frames, 1);
    clip.frames.clear();
    clip.frames.reserve(count);
    for (size_t i = 0; i < count; ++i) clip.frames.push_back(rest);
}

} // namespace

ModelAnimation faceClip(const FaceTake& take, const FaceRetarget& table, const ModelData& model, const std::string& name) {
    ModelAnimation clip;
    clip.name = name;
    clip.sampleRate = take.rate > 0.0f ? take.rate : 30.0f;
    clip.duration = take.frames.size() > 1 ? float(take.frames.size() - 1) / clip.sampleRate : 0.0f;
    clip.morphNames = faceRetargetMorphs(table);
    clip.morphFrames.reserve(take.frames.size());
    for (const std::array<float, kFaceShapes>& w : take.frames) clip.morphFrames.push_back(retargetFaceFrame(w, table, clip.morphNames));
    // Smoothing forwards then backwards: the jitter goes and nothing lags (the whole take is known). A blink lasts a
    // tenth of a second or so: smoothed like the rest, a blink peaking at 0.86 for 2 frames came out at 0.57-0.69
    // (worked through by hand for G893 round 3), so the morphs the eyes' closing drives are smoothed a quarter as long.
    if (table.smoothing > 0.0f && clip.morphFrames.size() > 2) {
        for (size_t k = 0; k < clip.morphNames.size(); ++k) {
            bool blink = false;
            for (const FaceRetarget::Row& r : table.rows)
                if (r.to == clip.morphNames[k] && (r.from == "eyesClosedL" || r.from == "eyesClosedR")) blink = true;
            const float a = 1.0f - std::exp(-1.0f / (clip.sampleRate * table.smoothing * (blink ? 0.25f : 1.0f)));
            for (size_t f = 1; f < clip.morphFrames.size(); ++f) clip.morphFrames[f][k] += (clip.morphFrames[f - 1][k] - clip.morphFrames[f][k]) * (1.0f - a);
            for (size_t f = clip.morphFrames.size() - 1; f-- > 0;) clip.morphFrames[f][k] += (clip.morphFrames[f + 1][k] - clip.morphFrames[f][k]) * (1.0f - a);
        }
    }
    restFrames(model, clip.morphFrames.size(), clip);
    return clip;
}

std::string writeFaceClip(const ModelAnimation& clip) {
    std::string out = "# khy face clip 1, rate ";
    appendNumber(out, clip.sampleRate);
    out += "\ntime";
    for (const std::string& n : clip.morphNames) out += "," + n;
    out += '\n';
    for (size_t f = 0; f < clip.morphFrames.size(); ++f) {
        appendNumber(out, float(f) / clip.sampleRate);
        for (const float v : clip.morphFrames[f]) {
            out += ',';
            appendNumber(out, v);
        }
        out += '\n';
    }
    return out;
}

bool readFaceClip(const std::string& text, const ModelData& model, const std::string& name, ModelAnimation& out, std::string* error) {
    const Csv csv = parseCsv(text);
    if (csv.first.rfind("# khy face clip", 0) != 0 || csv.header.size() < 2 || csv.rows.empty()) {
        if (error) *error = "not a face clip: wants a first line '# khy face clip 1, rate N', a header and frames";
        return false;
    }
    float rate = 0.0f;
    std::string source;
    readFirstLine(csv.first, rate, source);
    int timeColumn = -1;
    for (size_t c = 0; c < csv.header.size(); ++c)
        if (squash(csv.header[c]) == "time") timeColumn = int(c);
    const std::vector<std::vector<float>> rows = resample(csv.rows, timeColumn, rate);
    ModelAnimation clip;
    clip.name = name;
    clip.sampleRate = rate > 0.0f ? rate : 30.0f;
    clip.duration = rows.size() > 1 ? float(rows.size() - 1) / clip.sampleRate : 0.0f;
    for (size_t c = 0; c < csv.header.size(); ++c)
        if (int(c) != timeColumn) clip.morphNames.push_back(csv.header[c]);
    clip.morphFrames.reserve(rows.size());
    for (const std::vector<float>& r : rows) {
        std::vector<float> w;
        w.reserve(clip.morphNames.size());
        for (size_t c = 0; c < r.size(); ++c)
            if (int(c) != timeColumn) w.push_back(std::clamp(r[c], 0.0f, 1.0f));
        clip.morphFrames.push_back(std::move(w));
    }
    restFrames(model, clip.morphFrames.size(), clip);
    out = std::move(clip);
    return true;
}

} // namespace khy
