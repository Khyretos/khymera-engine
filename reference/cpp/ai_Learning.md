# khy/ai/Learning.h

Teaching by example (imitation learning, docs/AI.md "Teaching by example"). You show an animal what to do in a situation: an example is the numbers its considerations read at that moment (fear, food, alone, ...) plus the action you picked. After a few dozen examples, a small neural network (genann: one hidden layer, trained on the device in milliseconds) predicts which action you would pick. AiWorld adds that prediction to the utility scores, so the animal leans towards what it was taught. Its instincts stay: only actions that already make sense right now (score above 0) get the lean.

- `class LearnedPolicy`: Reproducible: the same examples and seed give the same network (the start weights and the shuffle come from a seeded generator, not rand()). Saved as JSON or YAML (khy/DataFile.h), examples included.
- `void setup(std::vector<std::string> features, std::vector<std::string> actions, int hidden = 8)`: What it sees (input names) and what it picks from (action names). Forgets any examples and training.
- `const std::vector<std::string>& features() const`: the input names, in order
- `const std::vector<std::string>& actions() const`: the action names, in order
- `bool addExample(const std::vector<float>& features, int action)`: ---- Examples `features` in features() order; `action` an index into actions(). The oldest go once there are maxExamples (a long session doesn't grow without end).
- `size_t exampleCount() const`: examples kept
- `void clearExamples()`: forgets them (training stays)
- `struct Result`: ---- Training
- `Result train(int epochs = 400, float learningRate = 0.5f, uint64_t seed = 1)`: Passes over the examples in a seeded shuffle; stops early once every example is right and the loss is small. False result (epochs 0) when there are no examples.
- `bool trained() const`: train() ran, or trained weights were loaded (forget() clears it)
- `void forget()`: back to untrained; examples kept
- `std::vector<float> predict(const std::vector<float>& features) const`: How much it would pick each action, summing to 1. Empty when not trained or `features` has the wrong size.
- `std::string best(const std::vector<float>& features) const`: actions()[the most likely], or "" when not trained.
- `nlohmann::json toJson() const`: ---- Saving (the examples too, so it can go on learning)
- `[[nodiscard]] bool fromJson(const nlohmann::json& j, std::string* error = nullptr)`: 
- `[[nodiscard]] bool save(const std::filesystem::path& file, std::string* error = nullptr) const`: .json or .yml by extension
- `[[nodiscard]] bool load(const std::filesystem::path& file, std::string* error = nullptr)`: 
