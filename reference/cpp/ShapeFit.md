# khy/ShapeFit.h

Credit: A. Ganeshan, M. Gadelha, T. Groueix, Z. Chen, S. Chaudhuri, V. Kim, W. Yifan, D. Ritchie (2025), "Residual Primitive Fitting of 3D Shapes with SuperFrusta" (and its supplementary): the primitive (a rounded cross-section that tapers along an axis, with a dilation) and the "fit one, take it away, fit what is left" loop. The rounded-rectangle distance is the usual 2D rounded box (Inigo Quilez, "2D distance functions", 2018; idea only, written here). Learned and reimplemented, not copied: this is a plain voxel search, with no learned part (task 183).

- `struct Frustum`: One convex part: a cross-section (a rectangle with rounded corners) that shrinks along its own z axis, grown outward by a dilation.
- `[[nodiscard]] float sdf(const glm::vec3& p) const`: Distance from a point (in the mesh's space) to the part's surface: negative inside, positive outside. Exact for the straight and the rounded forms; under a taper it is a close estimate (the paper's exact slice form is not used).
- `struct Options`: What fit() is asked for.
- `struct Result`: What fit() found: the parts and how well they stand in for the mesh.
- `[[nodiscard]] Result fit(const std::vector<glm::vec3>& positions, const std::vector<uint32_t>& indices, const Options& options = {})`: Fits parts to a closed triangle mesh (three indices a triangle). Same input, same parts, on every machine.
- `struct Collider`: What a part is best given to the physics world as.
- `enum class Kind : uint8_t`: Which physics shape fits the part.
- `[[nodiscard]] Collider collider(const Frustum& part)`: The physics shape that stands in for a part: a box when it is straight and square, a sphere or capsule when it is round, else hull points (always for a hull part).
- `[[nodiscard]] std::vector<glm::vec3> hullPoints(const Frustum& part)`: The corners of a part as points in the mesh's space: what a physics hull is built from (a box gives its 8 corners, a round part rings of points).
- `[[nodiscard]] std::vector<std::vector<glm::vec3>> outline(const Frustum& part, int rings = 3)`: The part's outline for a wireframe: `rings` cross-sections from one end to the other, each a closed loop of points in the mesh's space. A hull part gives its edges instead, each a loop of two points.
- `[[nodiscard]] Frustum hullPart(const std::vector<glm::vec3>& points)`: One exact hull part from a convex set of points (kept to 64 at most; duplicates merged): points, planes and its box. Empty points when they are flat or fewer than four.
- `[[nodiscard]] Result fitModel(const khy::ModelData& model, const Options& options = {})`: fit() over a loaded model: all its meshes together, in the model's own space.
- `[[nodiscard]] float volume(const Frustum& part)`: The part's volume in cubic metres, counted on a fine grid.
- `class FitCache`: Fits kept on disk between starts (G376, Chaos Buddies' start: props.lua fitted five Synty props on every start, 0.1 to 0.7 s each). An append-only file of records (key, then the result); a key names the model file's name, size and contents and the options, so an edited model or other options fit again, and a copy in another place (an install) does not. kVersion goes in every key: bump it when fit() changes. A file that does not read (another format, a torn last record from two games writing) is read up to there.
- `[[nodiscard]] static std::string keyFor(const std::string& modelFile, const Options& options)`: The key for a model file and options; empty when the file is not there (nothing is kept then).
- `[[nodiscard]] bool find(const std::string& key, Result& out)`: A fit kept for this key, read from the file the first time.
- `void keep(const std::string& key, const Result& result)`: Keeps a fit: in memory, and appended to the file.
- `[[nodiscard]] const std::string& file() const`: The cache file's path.
- `bool readShipped(const std::string& file)`: G813 (Kontact NET-7, "same shapes everywhere"): the fits a packaged game ships, made on the PC that packs it (tools/packaging/ship_shapes.py: <game>/shapes/shape-fits.bin, this file's format). They are found like kept ones (no fitting at start, on the phone too) and never written to the cache file. Their number (shapesNumber) becomes this run's shippedShapesNumber(), which NetModule compares at join. False when there is no such file.
- `[[nodiscard]] uint32_t shippedNumber() const`: The number of the shipped fits read (0: none).
- `[[nodiscard]] uint32_t shapesNumber(const std::string& fitFile)`: A number for a fit file's shapes (G813): the same for the same parts whatever the order of its records, different when a part moved a tenth of a millimetre or more (positions and sizes counted in 0.1 mm, turns in 1/10000). The coverage and other figures are left out: only what collides counts. 0: no file, another format or no fits. tools/packaging/ship_shapes.py prints the same number for a file.
- `[[nodiscard]] uint32_t shapesNumber(const std::map<std::string, Result>& fits)`: The same for fits in memory (by key).
- `[[nodiscard]] uint32_t shippedShapesNumber()`: This run's shipped shapes: the number of the last FitCache::readShipped that found a file (0: none). NetModule sends it at join and compares it with the host's (NetConfig::shapes, docs/NETWORKING.md "Same shapes everywhere").
