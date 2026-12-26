# khy/RigidFracture.h

RigidFracture: an object pre-cut into rigid pieces held by breakable bonds (ENG-F34, docs/BREAKABLES.md "Without FEMFX").

- `struct RigidFracture`: The chunk-and-bond model of NVIDIA Blast (BSD-3), with no physics engine in it: the pieces of an object cut along a Voronoi diagram (khy/VoronoiFracture.h), which pieces touch (a bond, as strong as the area they share), how much damage each bond has taken, and which pieces still hold together. khy::RigidBreakables drives Jolt bodies with it: the pieces that hold together are one body, a hit damages the bonds near it, and the groups left over become bodies of their own, which collide with everything and can be broken again.
- `struct Chunk`: One piece: its hull, centre and volume.
- `struct Bond`: A bond between two pieces: its area and strength.
- `bool broken() const`: True when the bond has broken.
- `struct Material`: What pieces are made of, for structures (Chunk::material). Empty: every piece is the object's own material (RigidBreakables::Options).
- `uint32_t partOf(uint32_t chunk) const`: The part piece `chunk` came from, UINT32_MAX when it isn't a structure's.
- `size_t brokenCount() const`: How many bonds have broken.
- `void setStrength(float strength)`: Every bond's health set to `strength` (N s per m^2: the impulse a square metre of bond takes before it gives).
- `size_t damage(const glm::vec3& point, float impulse, float radius, const std::vector<uint32_t>& chunks = {})`: A hit: `impulse` (N s) at `point` (object space), spread over the bonds within `radius` metres of it, each taking impulse x falloff / its area; falloff is 1 within radius / 2 and goes down linearly to 0 at radius (Blast's min and max radius). Only bonds between `chunks` (a body's pieces; empty = all). Returns how many bonds broke now.
- `bool breakBond(uint32_t a, uint32_t b)`: Breaks one bond outright (a network client following its host).
- `std::vector<std::vector<uint32_t>> islands(const std::vector<uint32_t>& chunks) const`: `chunks` split into the groups that still hold together, each sorted, groups ordered by their first piece: the same on every machine.
- `glm::vec3 centreOf(const std::vector<uint32_t>& chunks) const`: Mass-weighted centre and total volume of some pieces.
- `float volumeOf(const std::vector<uint32_t>& chunks) const`: m^3
- `RigidFracture makeRigidFracture(const TetMeshData& mesh, const std::vector<uint32_t>& chunkOfTet, float strength, float shrink = 0.005f)`: From a tet mesh cut into pieces (khy::VoronoiCut: mesh + chunkOfTet). Hull points are pulled `shrink` metres towards each piece's centre, so neighbouring hulls don't overlap when they come apart. Bonds start at `strength` (see setStrength).
- `bool structureMaterial(const std::string& name, RigidFracture::Material& out)`: The materials structures are built from: any material in the shared library (khy/MaterialLibrary.h, task 220): "stone", "concrete", "brick", "wood", "steel", "glass", "aluminium", "kevlar", "adamantium" and the rest, plus what the game loads. Values are real ones bent for games: stone holds ~20 MPa pressed but only ~1 MPa pulled, steel holds 250 MPa every way and a hit never breaks it. False for a name it doesn't know.
- `bool structureMaterial(const MaterialInfo& material, RigidFracture::Material& out)`: The same from a material already found.
- `struct StructurePart`: A building made of boxes (docs/BREAKABLES.md "Weight and supports"): columns, slabs, beams, walls, a steel frame. Boxes are axis-aligned in object space and must touch face to face (not overlap); every two pieces of touching boxes are bonded where their faces meet. A box with `chunk` > 0 is cut into Voronoi pieces about that wide (a stone wall that chips), or, of a bending material (steel), into slices that long across its length (places it bends); otherwise it is one piece.
- `struct StructureOptions`: How to build a structure: cell size and bond strength.
- `RigidFracture makeStructure(const std::vector<StructurePart>& parts, std::vector<RigidFracture::Material> materials, const StructureOptions& options = {})`: Builds a structure of parts held together by bonds.
