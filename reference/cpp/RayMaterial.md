# khy/RayMaterial.h

How a ray hit looks (one per instance; the instance's custom index is its place in the table the shader reads, std430, 48 bytes): its colour, and in classic ray tracing where its vertices are, so the hit gets its real normal (and vertex colour) instead of a stand-in's flat look.

- `struct RayMaterial`: How a ray hit looks (one per instance; the instance's custom index is its place in the table the shader reads, std430, 48 bytes): its colour, and in classic ray tracing where its vertices are, so the hit gets its real normal (and vertex colour) instead of a stand-in's flat look.
