#pragma once

// Soft-body handles to the solver's types (task 221): khy/SoftScene.h's opaque SoftScene, SoftMesh and SoftBody are the solver's own
// objects seen through a different pointer type. Plain C++17 and no engine headers, so the soft-body tools and tests can include it.
#include "khy/SoftScene.h"

#if defined(KHY_ENABLE_FEMFX) && KHY_ENABLE_FEMFX

#include <AMD_FEMFX.h>

namespace khy {

inline AMD::FmScene* fm(SoftScene* s) { return reinterpret_cast<AMD::FmScene*>(s); }
inline const AMD::FmScene* fm(const SoftScene* s) { return reinterpret_cast<const AMD::FmScene*>(s); }
inline SoftScene* soft(AMD::FmScene* s) { return reinterpret_cast<SoftScene*>(s); }
inline AMD::FmTetMesh* fm(SoftMesh* m) { return reinterpret_cast<AMD::FmTetMesh*>(m); }
inline const AMD::FmTetMesh* fm(const SoftMesh* m) { return reinterpret_cast<const AMD::FmTetMesh*>(m); }
inline AMD::FmTetMesh& fm(SoftMesh& m) { return *fm(&m); }
inline SoftMesh* soft(AMD::FmTetMesh* m) { return reinterpret_cast<SoftMesh*>(m); }
inline SoftMesh& soft(AMD::FmTetMesh& m) { return *soft(&m); }
inline const SoftMesh* soft(const AMD::FmTetMesh* m) { return reinterpret_cast<const SoftMesh*>(m); }
inline AMD::FmRigidBody* fm(SoftBody* b) { return reinterpret_cast<AMD::FmRigidBody*>(b); }
inline SoftBody* soft(AMD::FmRigidBody* b) { return reinterpret_cast<SoftBody*>(b); }

} // namespace khy

#endif
