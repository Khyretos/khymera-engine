# vpad

The on-screen controller (stick, buttons, look drag) on a computer with a keyboard and mouse.

The touch controls (docs/TOUCH.md) normally show only once a finger touches the screen. vpad.show(true) shows them whatever the player uses, so the controller can be tried or streamed with the mouse; false lets the engine follow the player's device again. Needs a khy::VirtualInputModule.

## vpad.show(on?) -> shown

Shows or hides the on-screen controller; returns whether it is forced on.

Leaving the argument out only reads.
- `on` (boolean, optional): Force the touch controls on (true) or follow the device (false)
- returns `shown` (boolean): Forced on now

## vpad.shown() -> shown

Whether the on-screen controller is forced on.

True after vpad.show(true).
- returns `shown` (boolean): Forced on now
