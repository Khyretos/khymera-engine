# cart

Carts you push in Kreative Destruction (the wheelbarrow)

A cart is one physics body (its tray, legs and wheel). Lying about it is a dynamic body; pushed, it is kinematic and
placed each step from the player's hands and the ground under its wheel (as engines move a pushed cart: Godot
AnimatableBody3D, Unity's kinematic Rigidbody). What comes to rest in its tray rides along with it, held where it lies
(a moving platform's load), until it is tipped: then it slides out over the wheel. Its wheel stops at an edge (a
ramp's deck over a skip), the player turns no faster than the cart while pushing, and the player's capsule passes
through the cart it pushes. A game table of the Kreative Destruction game (src/CartModule.h), not the engine; KD's
wheelbarrow.lua draws the model on it and takes the input.


## cart.clear()

Takes every cart out (a script reload makes them again).

Their bodies go too.

## cart.push(id, on) -> pushing

Takes the cart's handles (true) or lets go (false).

Pushed, it goes where the hands are: its grips handleUp m over the player's feet and handleAhead m ahead, turning
toward where the player faces at most turn degrees a second (cart.tune), its wheel on the ground. Let go, it falls
onto its legs with the speed it had.

- `id` (integer): The cart
- `on` (boolean): true takes it, false lets go
- returns `pushing` (boolean): Whether it is pushed now

## cart.remove(id)

Takes a cart out of the world.

Its body goes too.
- `id` (integer): The cart

## cart.spawn(pos, yaw?, shape?) -> id

Makes a cart standing at pos, turned yaw degrees; returns its id.

Its sizes (m, in its own space: z toward the wheel, y up) are CartModule::Shape's fields by name: tray (Vec: width,
thickness, length), side, wall, floorY (the floor's middle over the ground), trayAhead, wheelR, wheelAhead, legsX,
legsAt, gripX, gripY, gripAt (the handles' ends), density, friction, frontLean (how far the front side's top leans out ahead of its foot),
tipFriction (its friction while tipped, the shake that empties it). Fields left out keep the wheelbarrow's.

- `pos` (Vec): The ground under its origin
- `yaw` (number, optional): Degrees; 0 has the wheel toward +z
- `shape` (table, optional): Its sizes (see above)
- returns `id` (integer): The cart; nil when it could not be made

## cart.state(id) -> state

Where the cart is and how it lies.

For drawing a model on it and for tests: pos (the floor's middle), forward, up, right, wheel (the axle), spin (the wheel's turn in radians), pushing, speed (m/s), body, grips = {left, right}.
- `id` (integer): The cart
- returns `state` (table): {pos, forward, up, right, wheel, spin, pushing, speed, body, grips}; nil when there is no such cart

## cart.tip(id, k)

How far the pushed cart is tipped, 0 (grips at the waist) to 1 (grips at tipUp).

Raising the grips turns the tray over its wheel, so what lies in it slides out ahead.
- `id` (integer): The cart
- `k` (number): 0..1

## cart.tune(settings)

How pushed carts are held (handleUp, handleAhead, tipUp, tipReach in m; turn in deg/s).

Fields left out keep their value. Defaults 0.78, 0.52, 1.45, 0.6 and 110.
- `settings` (table): {handleUp, handleAhead, tipUp, tipReach, turn}
