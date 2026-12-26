# khy/WorldSigns.h

Credit: original (no outside source): signs that hang at a point, face the camera and fade with distance, drawn with the UI; no outside technique. Signs in the world (task 220): a title and a line of text that hang at a point in the scene, face the camera and fade out with distance, so a player can read what a thing is ("Brick: 1900 kg/m3. Crumbles brick by brick."). Drawn with the players' UI (RmlUi, UiModule) in every build, in the style of the world buttons' prompt.

- `class WorldSigns`: The signs of a scene: add them, change them, and draw them every frame.
- `struct Sign`: One sign: where it hangs, what it says, and how far away it can be read.
- `struct Placed`: A sign placed on the screen this frame.
- `uint32_t add(Sign sign)`: / Adds a sign; returns its id (never 0).
- `bool setText(uint32_t id, std::string title, std::string text)`: / Changes what a sign says. False for an unknown id.
- `bool move(uint32_t id, const glm::vec3& position)`: / Moves a sign. False for an unknown id.
- `bool remove(uint32_t id)`: / Removes a sign. False for an unknown id.
- `void clear()`: / Removes every sign.
- `const Sign* find(uint32_t id) const`: / The sign with this id, or null.
- `Sign* edit(uint32_t id)`: / The sign with this id to change in place (sign.set), or null.
- `size_t count() const`: / How many signs there are.
- `void setClearTop(float share)`: / A band at the top of the screen (a share of its height, 0..0.5) no sign shows in: a sign reaching into it fades / out, so a game's top HUD (scores, badges) stays readable (CB on the PC 7 Dec: "Red base" over the base badges). / 0 (the default): signs go anywhere.
- `float clearTop() const`: The share of the screen's top kept clear of signs (setClearTop).
- `void setCovered(bool covered)`: / A menu covers the game (the pause menu, settings: GameShellModule::coversGame): no sign is placed, so none / draws over the menu (KD phone n111: the foreman's name tag over the Pause menu). Signs come back when it closes.
- `bool covered() const`: / Whether a menu covers the game (setCovered): no sign is placed then.
- `void setClearSides(float left, float right)`: / Bands at the left and right edges of the screen (shares of its width, 0..0.4 each) signs keep out of: a sign by / an edge is pushed in past the band, whole, so a HUD column there stays readable (KD on the phone n109: the / foreman's name tag lay over the tool slots down the left edge). 0 (the default): only the edge itself.
- `float clearLeft() const`: / The left side band now (a share of the screen's width).
- `float clearRight() const`: / The right side band now (a share of the screen's width).
- `static float placeAcross(float x, float half, float margin, float room, float left, float right)`: / Where a sign's middle may go across `room` window points: `x` kept so its `half` width plus `margin` stays / inside, past the side bands (`left`, `right` shares of `room`); only on the screen when it doesn't fit between / them; `x` as it is when it is wider than the screen.
- `static float bandAlpha(float y, float height, float band)`: / How much of a sign shows against that band: 1 when its top (bottom `y` less `height`, window points) is under / the band's edge `band`, 0 once its bottom is in the band, between as it slides in.
- `void setClearBody(const glm::vec3& feet, float height, float radius)`: / A body the signs keep off (CB n109: "Build pad" drawn over the player in the low view): standing at `feet`, / `height` tall and `radius` round, seen from the camera; a sign over it fades by how much of it covers the body, / down to 15%. height <= 0: none. Set it every frame the body moves.
- `bool hasClearBody() const`: / True while a body is set (setClearBody with a height above 0).
- `static float bodyAlpha(const glm::vec2& signMin, const glm::vec2& signMax, const glm::vec2& bodyMin, const glm::vec2& bodyMax)`: / How much of a sign shows over that body: a sign's screen box (min, max) against the body's, 1 apart, 0.15 / when the body's box covers all of the sign, between by the covered share of the sign.
- `std::vector<Placed> layout(const Camera& camera, const glm::vec2& viewport) const`: / Where each readable sign lands on a `viewport` (window points) seen from `camera`, nearest last (so it draws on / top). Signs behind the camera, off the screen or out of reach are left out.
- `struct Owned`: / A placed sign and the set it belongs to.
- `static std::vector<Owned> layoutTogether(const std::vector<std::pair<const WorldSigns*, const Camera*>>& sets, const glm::vec2& viewport)`: / G904: the signs of several sets (a demo's, its scripts', ...) laid out together, each seen from its own camera, / in one depth order: farthest first, nearest last, at most kMaxShown (the nearest). Sets drawn on pages of their / own could not mix: a far row's signs from one set lay over the near big signs of another.
- `void show(UiModule& ui, const Camera& camera)`: / Places the signs on the players' UI for this frame. Every set shown shares one page (under the menus), so all / signs in the scene are in one depth order, nearest on top (G904). Call it every frame after the camera moved; / with no signs this set leaves the page (hidden when no set is left). At most kMaxShown signs show at once, the / nearest of all sets.
- `void hide()`: / Takes this set's signs off the page (a scene without signs, a cutscene). show() brings them back.
- `void closePage()`: / Leaves the page for good: call it in the owning module's shutdown(), while the UI still runs (list UiModule / in its dependencies so it shuts down first); the last set to leave closes the shared page. The signs stay; / show() makes a new page.
