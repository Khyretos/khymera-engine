#pragma once
// Learned from Sellán, Luong, Mattos Da Silva, Ramakrishnan, Yang and Jacobson, "Breaking Good: Fracture Modes for
// Realtime Destruction" (ACM TOG 42(1), 2023; arXiv 2111.05249), written anew (their code: libigl/gpytoolbox; idea
// only, nothing copied). What is the same: the fracture modes of an object are its lowest-energy ways of coming apart,
// found once ahead of time (§3: the discontinuity energy, an l2,1 norm over the faces between cells, minimised by
// iterated convexification, Brandt and Hildebrandt 2017, started from the Laplacian's eigenvectors, §3.2), using only
// per-cell motions (§3.7, "Efficient precomputation"); a hit is smeared over the object by a Gaussian (§3.3, eq. 19)
// and projected onto the modes (eq. 20), and the pieces whose projected motions differ break apart. What is ours:
// the cells are the object's own pieces (RigidFracture::chunks) and the faces its bonds; the modes are scalar (one
// value per piece, not a 3D motion), which keeps the faults and drops the direction; the l1 problem is solved by
// reweighted least squares and conjugate gradients instead of a conic solver; each mode is weighted by how
// readily it breaks (the area it cuts against the size of the part it cuts off), so a body gives first where it is
// weak; the projection wears down the bonds across the faults (RigidFracture::damage) instead of cutting the mesh.

#include <glm/glm.hpp>

#include <cstdint>
#include <vector>

namespace khy {

struct RigidFracture;

// How to work out an object's fracture modes.
struct FractureModeOptions {
    int count = 12;            // how many modes (Sellán et al. use 10 to 40)
    int iterations = 40;       // per mode: rounds of convexification (each one reweighting)
    float tolerance = 1e-3f;   // a mode is done when it changes less than this between rounds
};

/// Works out the lowest-energy ways the object comes apart along its bonds and stores them in fracture.modes (one
/// value per piece and mode; mass-orthogonal, none of them a plain shift of the whole object; each scaled by how
/// readily it breaks, 1 for the softest). An object with fewer
/// than three pieces gets none. Done once, when the object is made (it takes about a second for 300 pieces).
void computeFractureModes(RigidFracture& fracture, const FractureModeOptions& options = {});

/// A hit at `point` (object space), smeared over the pieces within about `radius` (a Gaussian) and projected onto
/// the modes: one value per piece. Pieces whose values differ come apart (fractureModeJumps). Empty without modes.
std::vector<float> projectFractureImpact(const RigidFracture& fracture, const glm::vec3& point, float radius);

/// For each bond: how much the projected hit pulls its two pieces apart, 0..1 (1 = the bond that comes apart most).
/// The bonds near 1 lie on the object's natural faults for this hit. Empty without modes.
std::vector<float> fractureModeJumps(const RigidFracture& fracture, const glm::vec3& point, float radius);

} // namespace khy
