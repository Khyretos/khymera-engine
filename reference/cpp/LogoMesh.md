# khy/LogoMesh.h

The Kreative Kompas logo as geometry: a pocket-watch compass (a ring cut into four arcs, a crown on top, a two-tone needle and two mirrored Ks meeting at the hub). The flat outlines come from assets/branding/kreative-kompas-logo.svg via tools/branding/make_logo_outlines.py (engine/src/LogoOutlines.inc). Units: the ring's outer radius is 1, the hub sits at the origin, +Y is up, the logo faces +Z. It spans roughly x in [-1, 1], y in [-1, 1.49].

- `struct Outline`: A flat outline: one simple polygon, counter-clockwise, not closed (the last point connects back to the first).
- `struct Piece`: One separately animated part of the logo.
- `std::vector<Piece> buildPieces()`: Every piece, back to front (draw order doesn't matter: all are opaque).
- `void extrude(const Outline& outline, float backZ, float frontZ, float bevel, const glm::vec3& color, std::vector<Vertex>& vertices, std::vector<uint32_t>& indices, float roof = 0.0f)`: Extrudes `outline` between z = backZ and z = frontZ with a 45 degree chamfer of `bevel` around the front face, appending to `out`. Neighbouring edges closer than 35 degrees share smoothed normals (arcs read as round), sharper corners stay crisp. `roof` > 0 instead raises the front towards x = 0 by that much (no bevel): one facet of the needle's ridge, for an outline lying on one side of the axis.
- `std::vector<uint32_t> triangulate(const std::vector<glm::vec2>& points)`: Ear-clipping triangulation of a simple counter-clockwise polygon; returns indices into `points`. Exposed for tests.
- `float signedArea(const std::vector<glm::vec2>& points)`: Signed area (> 0 for counter-clockwise).
