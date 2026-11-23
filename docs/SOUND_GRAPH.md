# Sound graph (task 158-38)

A sound built from nodes, rendered offline to a mono `SoundBuffer`, played through the AudioMixer, saved as
`sounds/<name>.sound.json` in the game's folder. Same graph, same sound, every time (noise is seeded).

```json
{ "name": "pluck", "duration": 0.6,
  "nodes": [
    { "id": "tone",  "type": "osc", "wave": "triangle", "freq": 330, "amp": 0.6 },
    { "id": "shape", "type": "env", "attack": 0.005, "decay": 0.3, "sustain": 0, "hold": 0, "release": 0.1 },
    { "id": "amp",   "type": "gain", "in": "tone", "gain": { "from": "shape" } },
    { "id": "out",   "type": "output", "in": "amp", "gain": 0.8 } ] }
```

- A number setting may instead be `{ "from": "node" }`: that node moves it (an envelope swells a gain, sweeps a pitch or a filter).
- Nodes: `const`, `osc` (sine/square/saw/triangle), `noise` (white/pink/brown, `seed`), `env` (attack, decay, sustain, hold,
  release), `scale` (mul, add), `gain`, `mix` (`in` is a list), `filter` (lowpass/highpass/bandpass, cutoff, q), `delay`
  (time, feedback, mix), `distort` (drive), and one `output` (soft limit at the end).
- `kke::sound::check(json)` names the first problem (unknown node or setting, a link to nothing, a loop, no output, a value out
  of range); `render(json, rate, seconds, &error)` returns an empty buffer and the reason when the graph is wrong;
  `nodeTypes()` lists every node with its settings and tips (the editor builds its widgets from it); `newGraph(name)` is a plucked tone.
- Sources: biquad filter coefficients from Robert Bristow-Johnson's "Audio EQ Cookbook" (public domain text); pink noise from Paul
  Kellet's "economy" filter (musicdsp.org, public domain); ADSR, delay-with-feedback and tanh distortion are textbook DSP.

## In the editor
Graph or Procedural view, tab **Sound Graph** (palette: "Sound Graph"). Pick a saved sound or press New (name beside it).
The nodes are drawn as boxes on a canvas (a title, an `in` row, one row per setting): drag a box to move it (its place is kept in
the file as `x` and `y`), right-drag moves the view, click a green output dot then a blue input dot to link them, right-click an
input dot to take its link away (a setting goes back to a number). A box you click is the picked node: its settings are on the right
(a slider; `link` lets another node move it; `number` takes the link away), Add a node, Remove node, Undo/Redo, **Play** renders and
plays it, the wave shows its loudness, **Save** writes the file.
A wrong edit is refused with the reason in red; nothing changes.
Picture script: `KKE_EDITOR_SOUND=/tmp/pluck.sound.json KKE_EDITOR_SOUND_STEP=new,add:filter,pick:filter,set:filter.cutoff=1200,set:tone.wave=square,link:shape>filter.cutoff,move:filter=190,150,save` (quote the value: `>` is a shell redirection).

Not done: a live spectrum, sample-based nodes, a
game call that plays a `.sound.json` by name.
