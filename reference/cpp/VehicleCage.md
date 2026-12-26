# khy/VehicleCage.h

A car body on a cage that bends like sheet metal (task 200, step 2; step 1 is khy/VehicleFlex.h). Kees 2026-11-15: "crashes do not dent like metal". Step 1 pressed each dent into the drawn body by itself; here the body rides on a coarse cage of tetrahedra filling it (khy::voxelizeToTets, 0.3 m cells), and a hit pushes the cage: the push spreads through the cage as it does through a car's shell (a door gives with its neighbours, the roof stays), the cage yields past a small strain and keeps what it was bent to, and the drawn body follows the cage (each corner glued to its tet, khy::TetEmbedding; normals turned by the tet's own turn).

- `struct VehicleCageOptions`: How a vehicle's cage is made and how it bends.
- `struct VehicleCage`: A body's cage: tetrahedra filling it, body space in metres, and which corners are held to the chassis.
- `size_t freeCorners() const`: the corners that bend
- `bool empty() const`: nothing to bend (no body)
- `VehicleCage buildVehicleCage(const ModelData& body, float scale, const VehicleCageOptions& options = {})`: The cage of `body` (its unskinned meshes, model space) at `scale` (the model drawn this many times its size, so the cage is in metres). Corners on no outer face of the volume are held, and so are those on its floor (the lowest cell layer): the chassis. Empty when the body has no triangles.
- `struct CagePush`: One free corner pushed by a hit (body space, metres).
- `std::vector<CagePush> cagePushes(const VehicleCage& cage, const std::vector<glm::vec3>& now, const glm::vec3& point, const glm::vec3& direction, float depth, float radius)`: What a hit `depth` m deep at `point` along `direction` over `radius` gives the cage's free corners where they are `now` (the cage's corners now; empty = as made): the full depth over the inner 40% of the radius, easing to nothing at it (khy::metalDentShape). Held corners get nothing.
- `class CageSolver`: Runs a cage: pushes go in, it bends and settles, the corners come out.
- `virtual const char* name() const = 0`: "femfx" or "springs"
- `virtual void push(const std::vector<CagePush>& pushes) = 0`: a hit's pushes (cagePushes)
- `virtual bool step(float dt, std::vector<glm::vec3>& now) = 0`: Runs `dt` seconds; `now` gets every corner (body space, m). True while it still moves (false once it stands: a caller need not draw the body again).
- `virtual void reset() = 0`: back as made (a repair)
- `std::unique_ptr<CageSolver> makeSpringCage(const VehicleCage& cage, const VehicleCageOptions& options = {})`: The springs: every tet edge a spring that stays stretched or squashed past its yield (position-based, Gauss-Seidel passes). Every build, every device.
- `std::unique_ptr<CageSolver> makeFemfxCage(const VehicleCage& cage, const VehicleCageOptions& options, std::string* why = nullptr)`: AMD FEMFX's plastic finite elements (a scene of its own, no gravity, held corners pinned). Null with `why` on a build without FEMFX or when FEMFX would not make it. src/backends/femfx/FemfxVehicleCage.cpp.
- `std::unique_ptr<CageSolver> makeCageSolver(const VehicleCage& cage, const VehicleCageOptions& options, const std::string& kind, std::string* why = nullptr)`: "femfx", "springs", or "" (FEMFX when this build has it, else the springs). A FEMFX cage that cannot be made falls back to the springs (`why` says why). Null only for an empty cage.
- `struct CageSkin`: A body (khy::DentedBody's triangle soup) glued to its cage.
- `size_t corners() const`: soup corners glued
- `CageSkin skinOnCage(const VehicleCage& cage, const DentedBody& body, float scale)`: Glues `body`'s rest soup (model space; the cage is in metres, `scale` times it) to the cage. Again after the soup was cut finer (khy::refineNear).
- `void moveSkin(const VehicleCage& cage, const CageSkin& skin, const std::vector<glm::vec3>& now, DentedBody& body)`: The body's corners and normals where the cage `now` puts them (body.positions and body.normals, model space). Skinned parts are left as they are.
