# khy/EngineSound.h

Credit: the engine model is Andy Farnell's (Farnell 2010, Designing Sound, MIT Press, "Practical 24: Motors Cars"; idea only, nothing copied). noise() is Marsaglia's xorshift32, shifts 13, 17, 5 (Marsaglia 2003, "Xorshift RNGs", Journal of Statistical Software 8(14), doi:10.18637/jss.v008.i14).

- `class EngineSound`: Feed it into an AudioStream played by a spatial voice to hear it from the car (games/racing/src/Sound.cpp, docs/AUDIO.md "Engines and tyres").
- `struct Params`: What the engine is: its cylinders, revs and the character of its sound.
- `static Params inline4()`: Presets for common engines.
- `static Params inline6()`: six in line: smooth
- `static Params v8()`: eight, with a lope
- `static Params v10()`: ten, revving high
- `void setParams(const Params& p)`: Sets the sound's settings.
- `const Params& params() const`: The sound's settings.
- `void set(float rpm, float throttle, float slide, float speed)`: rpm: the engine's revs; throttle 0..1; slide 0..1: how hard the tyres slide (0 = rolling, 1 = a full drift or lock-up); speed m/s (road rumble). Changes glide over the next render, no clicks.
- `void render(float* out, size_t count, int sampleRate)`: Writes `count` mono samples.
- `struct Biquad`: A band-pass or low-pass (Robert Bristow-Johnson's cookbook biquad).
- `void bandPass(float hz, float q, int sampleRate)`: Sets a band-pass filter.
- `void lowPass(float hz, float q, int sampleRate)`: Sets a low-pass filter.
- `float run(float x)`: Filters one sample.
