# khy/EngineError.h

Where a fault most likely originates — used to frame the Emergency Log differently depending on the answer ("check your script" vs. "this is worth reporting upstream"). Unknown is the honest default for a plain std::exception the engine had no chance to classify — see EngineError below for how a module (or, once it exists, the Lua binding layer) can be specific instead.

- `enum class ErrorSource : uint8_t`: Where a fault most likely originates — used to frame the Emergency Log differently depending on the answer ("check your script" vs. "this is worth reporting upstream"). Unknown is the honest default for a plain std::exception the engine had no chance to classify — see EngineError below for how a module (or, once it exists, the Lua binding layer) can be specific instead.
- `class EngineError : public std::exception`: Concretely, the difference this makes: a raw exception might say something like `basic_string::at: __n (which is 5) >= this->size() (which is 3)` — precise, and meaningless to someone who wrote a script and has never heard of `basic_string::at`. The same failure, reported through EngineError, can say "line 14: tried to read ingredient #5, but this recipe only has 3" — the technical message is still there (what() returns it, and it's shown as a secondary detail in the Emergency Log), but the thing put in front of the person is the part they can actually act on.
- `const std::string& friendlyMessage() const`: The message for people.
- `ErrorSource source() const`: Where the fault came from.
- `const std::string& file() const`: The file.
- `int line() const`: The line.
- `bool hasLocation() const`: True when it knows where.
