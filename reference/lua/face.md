# face

Faces - expressions, lip sync from text or a voice's loudness, and blinking.

Facial animation on a skinned model's blend shapes (khy/FaceRig.h, docs/FACIAL_ANIMATION.md).
Ask for an expression ("happy", "angry"), a mouth shape ("aa") or a line of speech and the
face eases there: emotions in about a quarter of a second, mouths and blinks faster. Blend
shape names are recognised in the common rigs (ARKit, VRM, VRoid, Oculus visemes). It blinks
by itself. Works on models a script spawned.


## face.autoBlink(inst, on)

Turns the automatic blinking on or off (on by default).

Off for a stare, or a face asleep.
- `inst` (InstanceId): The model
- `on` (boolean): Blinks by itself

## face.blink(inst)

Blinks once now.

Besides the automatic blinking.
- `inst` (InstanceId): The model

## face.clear(inst)

Puts the face back to neutral.

Every expression, morph and mouth shape eases back to 0.
- `inst` (InstanceId): The model

## face.expression(inst, name, weight?) -> ok

Eases the face to an expression ("happy", 0..1); false when the model can't do it.

Several expressions mix; set one to 0 to let it go.
- `inst` (InstanceId): The model
- `name` (string): From face.expressions
- `weight` (number, optional): 0..1 (default 1)
- returns `ok` (boolean): The model can do it

```lua
face.expression(hero, "happy", 0.8)
```

## face.expressions(inst) -> names

What this model's face can do ({"happy", "blink", "aa", ...}).

The expressions and mouth shapes its blend shapes allow.
- `inst` (InstanceId): A model this script spawned
- returns `names` (string[]): Expression names

## face.level(inst, level)

The mouth follows a voice's loudness, 0..1 (call it every frame while it talks).

For voice chat or audio with no text.
- `inst` (InstanceId): The model
- `level` (number): 0 silent, 1 loud

## face.morph(inst, name, weight) -> ok

Sets one blend shape directly (any spelling of its name), 0..1; false if there is none.

For shapes no expression covers.
- `inst` (InstanceId): The model
- `name` (string): A blend shape
- `weight` (number): 0..1
- returns `ok` (boolean): The model has it

## face.morphs(inst) -> names

The model's blend shapes by their own names ({"smile", "jawOpen", ...}).

For face.morph.
- `inst` (InstanceId): A model this script spawned
- returns `names` (string[]): Blend shape names

## face.say(inst, text, seconds)

Moves the mouth through the vowels of a text for some seconds (lip sync without audio).

Use the line's audio length for the seconds.
- `inst` (InstanceId): The model
- `text` (string): What is said
- `seconds` (number): How long

```lua
face.say(hero, "Welcome to the village!", 2.4)
```
