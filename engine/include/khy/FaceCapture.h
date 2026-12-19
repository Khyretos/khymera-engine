#pragma once

#include "khy/ModelAsset.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace khy {

// G893 face capture (docs/FACIAL_ANIMATION.md "Face capture"): a recorded face, as blend shape weights per frame,
// moved onto a character's own blend shapes through a table, and baked into a clip that plays like any other.
// A capture tool (tools/face/capture_face.py: MediaPipe Face Landmarker or Google GNM, run on a PC) writes a take
// file; the engine only reads takes. Pure logic: no GPU, no camera.

// The 68 face shapes of OpenXR's XR_ANDROID_face_tracking, in the spec's order (XrFaceParameterIndicesANDROID).
constexpr size_t kFaceShapes = 68;

// Their names here: the spec's without its prefix, in camelCase ("browLowererL" .. "tongueDown").
const std::array<const char*, kFaceShapes>& faceShapeNames();

// The index of an OpenXR shape by name (case, '_', '-', '.' and spaces ignored), or -1.
int faceShapeIndex(const std::string& name);

// The spec's three confidence regions: the lower face, and the upper face (eyes, brows) left and right.
enum class FaceRegion : uint8_t { Lower, UpperLeft, UpperRight };

// Which region a shape is in.
FaceRegion faceShapeRegion(size_t shape);

// The shape that is the same movement on the other side of the face ("eyesClosedL" <-> "eyesClosedR"); itself for a
// middle one (jawDrop). Used by FaceRetarget::mirror.
size_t faceShapeMirror(size_t shape);

// Adds an Apple ARKit (or MediaPipe) blend shape's weight to the OpenXR weights it stands for ("jawOpen" -> jawDrop,
// "browInnerUp" -> both innerBrowRaisers). False for a name that is not one of the 52 (or "_neutral", which adds
// nothing but is known).
bool addArkitShape(const std::string& arkitName, float weight, std::array<float, kFaceShapes>& openXr);

// One recorded face: the 68 OpenXR weights per frame, 0..1.
struct FaceTake {
    // Frames per second of `frames` (a take is resampled to a steady rate when read).
    float rate = 30.0f;
    // frames[f][shape], 0..1.
    std::vector<std::array<float, kFaceShapes>> frames;
    // Per frame the three regions' confidence (FaceRegion order), 0..1; empty when the tool gave none.
    std::vector<std::array<float, 3>> confidence;
    // The tool that recorded it ("mediapipe", "gnm"), from the file's first line.
    std::string source;
    // Seconds from the first frame to the last.
    float duration() const { return frames.size() > 1 ? float(frames.size() - 1) / rate : 0.0f; }
};

// Reads a take from CSV text (the *.face.csv format, docs/FACIAL_ANIMATION.md): a first line "# khy face take 1,
// rate 30, source mediapipe", then a header of column names and one line per frame. Columns go by name: OpenXR
// names, ARKit/MediaPipe names (converted with addArkitShape), "time" (seconds; frames are resampled to `rate`),
// confLower/confUpperL/confUpperR; any other column is ignored. False (with `error`) on text that has no frames.
bool readFaceTake(const std::string& csv, FaceTake& out, std::string* error = nullptr);

// The take as CSV in the same format (OpenXR columns, then the three confidences when it has them).
std::string writeFaceTake(const FaceTake& take);

// Holds a region's weights at their last confident frame while its confidence is under `cut` (the spec suggests
// 0.3). A take without confidences is left as it is.
void holdUnconfidentFaceRegions(FaceTake& take, float cut = 0.3f);

// How a take's 68 shapes move a character's own blend shapes: each row adds weight(from) x scale to the morph
// `to`, the sum clamped to 0..1. Several rows may feed one morph and one shape may feed several.
struct FaceRetarget {
    // One shape's share of one of the character's morphs.
    struct Row {
        std::string from; // an OpenXR shape (faceShapeNames)
        std::string to;   // one of the character's morph names, exactly as the model has it
        float scale = 1.0f;
    };
    // The table, in the order the editor lists it.
    std::vector<Row> rows;
    // Swap left and right (a take recorded as a mirror image).
    bool mirror = false;
    // Seconds: a low-pass on each morph's weight (capture jitters); 0 = none.
    float smoothing = 0.04f;
};

// A table guessed from the character's morph names, best first for each OpenXR shape: the OpenXR name itself, its
// ARKit name (a two-to-one ARKit shape takes half of each side), then VRoid / VRM / viseme names (Fcl_EYE_Close_L,
// blinkLeft, aa ...). Names match ignoring case, '_', '-', '.' and spaces. Shapes it can't place get no row
// (faceShapesUnmapped).
FaceRetarget guessFaceRetarget(const std::vector<std::string>& morphNames);

// The OpenXR shapes no row of `table` takes from (what the character can't show).
std::vector<std::string> faceShapesUnmapped(const FaceRetarget& table);

// One frame's morph weights by name from 68 OpenXR weights (no smoothing): the names in `morphs` order.
std::vector<float> retargetFaceFrame(const std::array<float, kFaceShapes>& weights, const FaceRetarget& table, const std::vector<std::string>& morphs);

// The morphs a table writes, each once, in the order its rows first name them.
std::vector<std::string> faceRetargetMorphs(const FaceRetarget& table);

// The table as JSON ({"version": 1, "mirror", "smoothing", "rows": [{"from", "to", "scale"}]}) and back. Reading
// keeps rows whose shape is known; false (with `error`) on text that is not such a table.
std::string writeFaceRetarget(const FaceRetarget& table);
// Reads a table written by writeFaceRetarget (or by hand in that shape).
bool readFaceRetarget(const std::string& json, FaceRetarget& out, std::string* error = nullptr);

// Bakes a take onto a character: a clip named `name` whose morphFrames are the retargeted weights (smoothed by the
// table) and whose bone frames are `model`'s rest pose, so it plays through ModelModule like a glTF weights clip.
// Play it on a layer above the body's (a face layer) to keep the body moving; its morph weights add to the others'.
ModelAnimation faceClip(const FaceTake& take, const FaceRetarget& table, const ModelData& model, const std::string& name);

// A baked clip as CSV ("# khy face clip 1, rate 30", then "time" and the clip's morph names) and back: what the
// editor's "Save clip" writes. readFaceClip gives the clip `model`'s rest-pose bone frames.
std::string writeFaceClip(const ModelAnimation& clip);
// Reads writeFaceClip's text into a clip for `model` (named `name`); false (with `error`) when it is not a face clip.
bool readFaceClip(const std::string& csv, const ModelData& model, const std::string& name, ModelAnimation& out, std::string* error = nullptr);

} // namespace khy
