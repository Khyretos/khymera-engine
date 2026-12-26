# view

Camera views of the cookbook player

Camera modes and effects of the cookbook game. A game table, not the engine.

## view.mode(name?) -> name

Switches the camera view or says which one is on.

Views: first, third, orbit, topdown, iso, side, fixed, cinematic. With a name it switches; without, it only answers. An unknown name is an error.

- `name` (string, optional): The camera name
- returns `name` (string): The camera now on

## view.path(keys, loop?)

Flies the camera along keyframes ({pos, target, time}); at least two.

Starts the cinematic camera. Each key is {pos = Vec, target = Vec, time = seconds}; time defaults to the key's index.

- `keys` (table): A list of {pos, target, time}
- `loop` (boolean, optional): Start again at the end

## view.shake(amount?)

Shakes the camera.

A short screen shake that fades away.

- `amount` (number, optional): Strength
