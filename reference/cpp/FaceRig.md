# khy/FaceRig.h

Credit: original for the lip-sync rule (the jaw follows loudness, a new vowel about every 110 ms; task 60: no source found in the code, docs or notes, so written here). The expression names follow Apple ARKit's blend shapes, VRM 1.0 (MIT) and the Oculus visemes: names only, no code.

- `class FaceRig`: Expressions: neutral happy angry sad surprised relaxed blink blinkLeft blinkRight Mouth shapes (visemes): aa ih ou ee oh, and sil (closed)
- `void bind(const std::vector<std::string>& morphNames)`: Which morph targets the model has (morphNames(model)). Call again if it changes.
- `bool bound() const`: bind was given morph names
- `bool setExpression(const std::string& name, float weight)`: Expression by name, 0..1; it eases to the weight (emotions in about a quarter of a second, mouth shapes and blinks faster). False for a name the model cannot do.
- `bool canDo(const std::string& expression) const`: the model has the morphs for it
- `std::vector<std::string> expressions() const`: Every expression this model can do (the recipe resolved), in a fixed order.
- `bool setMorph(const std::string& name, float weight)`: Any one morph target directly (a name the model has, whatever its spelling), 0..1.
- `void clear()`: Everything back to neutral.
- `struct VisemeKey`: ---- Speech
- `static std::vector<VisemeKey> lipSyncFromText(const std::string& text, float seconds)`: A mouth movement for a line, from the vowels of its text spread over `seconds` (a, e, i, o, u and the vowels of other Latin languages open the mouth; m, b, p close it). Good enough to read as speech beside a subtitle; for exact sync supply the keys yourself.
- `void say(std::vector<VisemeKey> keys)`: Plays these mouth shapes (sorted by time) from now.
- `bool speaking() const`: a line from say() is playing
- `void stopSpeaking()`: Ends the line now: the mouth shapes ease back to closed and the voice level drops to 0.
- `void setSpeechLevel(float level)`: Or drive the mouth from the loudness of a voice, 0..1 (an AudioModule voice, a microphone): the jaw follows the level and the vowel shape changes while it talks.
- `void setAutoBlink(bool on)`: ---- Blinking
- `bool autoBlink() const`: it blinks by itself (on by default)
- `void setBlinkInterval(float from, float to)`: Seconds between blinks, from..to (a blink every 2 to 6 seconds by default).
- `void blink()`: Start a blink now.
- `void update(float dt)`: Moves the face forward by dt seconds.
- `const std::map<std::string, float>& weights() const`: The morph weights to apply now: only the targets that are not zero, 0..1.
- `unsigned version() const`: Bumps whenever weights() changes (so a caller can skip uploading an unchanged face).
