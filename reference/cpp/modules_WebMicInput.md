# khy/modules/WebMicInput.h

The microphone in a browser (web builds only; docs/WEB.md "Voice chat"). miniaudio's Web Audio capture runs a ScriptProcessorNode on the page's main thread, the same trouble WebAudioOutput.h describes for sound out.

- `class WebMicInput`: The microphone in a browser (web builds only).
- `[[nodiscard]] bool start(int sampleRate, std::string* error = nullptr)`: From the main thread. False when the page has no getUserMedia or AudioWorklet (http:// pages other than localhost have no microphone).
- `void stop()`: 
- `void drain(const std::function<void(const float* samples, size_t count)>& take)`: Hands every sample that arrived since the last call to `take`.
- `std::string state() const`: "asking", "on", "refused: <why>"
- `uint32_t overruns() const`: times the ring filled before the game read it
