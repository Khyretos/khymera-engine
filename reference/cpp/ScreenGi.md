# khy/ScreenGi.h

Screen-space global illumination (ENG-F01): the light a surface gets from what is around it on screen (a red wall tints the floor beside it) and how much of the sky it still sees (contact shadows, ambient occlusion), from the depth and light of a finished frame.

- `struct ScreenGiSettings`: No noise and no blending of frames (docs/RENDERING_PRINCIPLES.md): the slice directions and sample distances are the same for every pixel and every frame. This is the CPU copy and the tests' reference; the shader (engine/shaders/screen_gi.comp) does the same per pixel.
- `struct ScreenGiView`: A finished frame as the method sees it: a perspective camera looking down -z (view space: x right, y up), each pixel's distance along -z and the light leaving it towards the camera (scene light, before tone mapping).
- `std::function<float(int x, int y)> depth`: metres along -z; <= 0 = nothing there (sky)
- `std::function<glm::vec3(int x, int y)> light`: what the pixel shows
- `struct ScreenGiResult`: The result for a point: the light from the surroundings.
- `uint32_t screenGiSectors(float t0, float t1)`: The 32 sectors a slice covers from t0 to t1 (each 0..1 across the hemisphere, cosine-weighted: equal t steps have equal weight).
- `float screenGiSector(float a, float n)`: Where an angle `a` (radians from the view vector, towards the slice's side) falls across the hemisphere around the projected normal `n`.
- `glm::vec3 screenGiViewPos(const ScreenGiView& view, float x, float y, float depth)`: View-space position of pixel (x, y) at `depth` (the pixel centre).
- `ScreenGiResult screenGi(const ScreenGiView& view, int x, int y, const glm::vec3& normal, const ScreenGiSettings& settings = {})`: The method at one pixel with view-space normal `normal`.
