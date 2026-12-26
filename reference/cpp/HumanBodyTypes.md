# khy/HumanBodyTypes.h

The body types of the character creator (docs/HUMANS.md "Body type"): the build sliders each one sets (decr|incr sliders run -1..1, the rest 0..1). Every build slider a body type leaves out goes back to its default. MakeHuman's own body-shape targets (bodyshapes-elvs-*) carry most of a silhouette; the measurements and muscles sharpen it. A woman's body type is then fitted to the proportion targets of bodyTargets(), measured on the finished body (BodyMeasure.h), so the sliders cannot add up to hips far wider than the shoulders.

- `struct BodyType`: The body types of the character creator (docs/HUMANS.md "Body type"): the build sliders each one sets (decr|incr sliders run -1..1, the rest 0..1). Every build slider a body type leaves out goes back to its default. MakeHuman's own body-shape targets (bodyshapes-elvs-*) carry most of a silhouette; the measurements and muscles sharpen it. A woman's body type is then fitted to the proportion targets of bodyTargets(), measured on the finished body (BodyMeasure.h), so the sliders cannot add up to hips far wider than the shoulders.
- `const std::vector<BodyType>& bodyTypes()`: Average first, then the rest.
- `bool isBuildSlider(const HumanModifier& m)`: The sliders a body type owns (put back to default before one is applied).
- `[[nodiscard]] std::optional<BodyTargets> bodyTargets(std::string_view bodyType)`: What a woman's body of this type is held to; none for types without proportion targets (and for every man for now).
- `[[nodiscard]] bool applyBodyType(Human& human, std::string_view bodyType)`: Sets the build sliders for the body type, cut for the human's gender, then fits the proportions when the type has targets. False when the name is no body type.
- `void fitBodyType(Human& human, std::string_view bodyType)`: Holds an already shaped woman to the type's targets (a random person built from a scaled body type). Does nothing for a man or a type with no targets.
