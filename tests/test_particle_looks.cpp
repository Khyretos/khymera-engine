// Row "mesh and textured-card particle kinds": layers that name a pack's model or picture.
// The loading and drawing as model copies is ScriptModule's (ScriptFxLooks.cpp, proved on the PC);
// these check the keys, the sim's looks and the fallback to the particle's own kind.
#include "khy/EffectFields.h"
#include "khy/ParticleLibrary.h"
#include "khy/ParticleSim.h"

#include <gtest/gtest.h>

#include <nlohmann/json.hpp>

#include <string>

namespace {

bool refusedFor(const char* layer, const char* word) {
    std::string error;
    const nlohmann::json j = nlohmann::json::parse(std::string(R"({ "f": { "layers": [ )") + layer + " ] } }");
    return !khy::ParticleLibrary::validate(j, &error) && error.find(word) != std::string::npos;
}

} // namespace

TEST(ParticleLooks, ModelAndTextureAreChecked) {
    EXPECT_TRUE(refusedFor(R"({ "kind": "smoke", "count": 3, "model": "SM_FX_Shard_01" })", "model")) << "a model tumbles as a flake";
    EXPECT_TRUE(refusedFor(R"({ "kind": "spark", "count": 3, "texture": "FX_Spark.png" })", "texture")) << "sparks are light";
    EXPECT_TRUE(refusedFor(R"({ "kind": "flake", "count": 3, "model": "" })", "model"));
    EXPECT_TRUE(refusedFor(R"({ "kind": "flake", "count": 3, "texture": 4 })", "texture"));
    EXPECT_TRUE(refusedFor(R"({ "kind": "flake", "count": 3, "model": "SM_FX_Shard_01", "gpu": true })", "model")) << "the CPU's only";
    EXPECT_TRUE(refusedFor(R"({ "kind": "smoke", "count": 3, "texture": "FX_Smoke_01.png", "gpu": true })", "texture"));
    std::string error;
    for (const char* good : { R"({ "kind": "flake", "count": 3, "model": "SM_FX_Shard_01" })",
                              R"({ "kind": "flake", "count": 3, "model": "SM_FX_Leaf_01", "texture": "Leaf_Autumn.png" })",
                              R"({ "kind": "smoke", "rate": 4, "duration": 2, "texture": "FX_Smoke_01.png" })",
                              R"({ "kind": "flake", "count": 3, "texture": "FX_Coin.png" })" }) {
        const nlohmann::json j = nlohmann::json::parse(std::string(R"({ "f": { "layers": [ )") + good + " ] } }");
        EXPECT_TRUE(khy::ParticleLibrary::validate(j, &error)) << good << ": " << error;
    }
}

TEST(ParticleLooks, EachLayerGetsOneLookAndItsParticlesCarryIt) {
    khy::ParticleSim sim(1000);
    khy::ParticleLibrary lib(sim);
    std::string error;
    ASSERT_TRUE(lib.add(nlohmann::json::parse(R"({
        "shards": { "layers": [ { "kind": "flake", "count": 5, "model": "SM_FX_Shard_01" } ] },
        "shards_too": { "layers": [ { "kind": "flake", "count": 5, "model": "SM_FX_Shard_01" } ] },
        "puffs": { "layers": [ { "kind": "smoke", "count": 4, "texture": "FX_Smoke_01.png" }, { "kind": "smoke", "count": 2 } ] }
    })"), &error)) << error;
    const uint16_t shard = lib.effect("shards")->layers[0].look;
    const uint16_t puff = lib.effect("puffs")->layers[0].look;
    EXPECT_NE(shard, 0);
    EXPECT_NE(puff, 0);
    EXPECT_NE(shard, puff);
    EXPECT_EQ(lib.effect("shards_too")->layers[0].look, shard) << "the same model is one look";
    EXPECT_EQ(lib.effect("puffs")->layers[1].look, 0) << "a layer with neither is drawn as its kind";
    ASSERT_NE(sim.look(shard), nullptr);
    EXPECT_EQ(sim.look(shard)->model, "SM_FX_Shard_01");
    EXPECT_EQ(sim.look(puff)->texture, "FX_Smoke_01.png");
    EXPECT_EQ(sim.look(0), nullptr);
    EXPECT_EQ(sim.look(999), nullptr);

    ASSERT_TRUE(lib.play("shards", {}));
    ASSERT_TRUE(lib.play("puffs", {}));
    lib.update(1.0f / 60.0f);
    int withShard = 0, withPuff = 0, plain = 0;
    for (const khy::ParticleSim::Particle& p : sim.particles()) {
        withShard += p.look == shard ? 1 : 0;
        withPuff += p.look == puff ? 1 : 0;
        plain += p.look == 0 ? 1 : 0;
    }
    EXPECT_EQ(withShard, 5);
    EXPECT_EQ(withPuff, 4);
    EXPECT_EQ(plain, 2);
}

// Until something that can load the art says it draws a look, its particles are drawn as their kind (a public
// build has no paid packs: the effect still shows, as flakes and puffs).
TEST(ParticleLooks, ALookIsDrawnAsItsKindUntilSomeoneDrawsIt) {
    khy::ParticleSim sim(100);
    const uint16_t a = sim.addLook({ "SM_FX_Shard_01", "" });
    EXPECT_EQ(sim.addLook({ "SM_FX_Shard_01", "" }), a);
    const uint16_t b = sim.addLook({ "SM_FX_Shard_01", "Shard_Blue.png" });
    EXPECT_NE(a, b) << "another picture on the same model is another look";
    EXPECT_FALSE(sim.lookDrawn(a));
    sim.setLookDrawn(a, true);
    EXPECT_TRUE(sim.lookDrawn(a));
    EXPECT_FALSE(sim.lookDrawn(b));
    sim.setLookDrawn(a, false);
    EXPECT_FALSE(sim.lookDrawn(a));
    sim.setLookDrawn(0, true);   // nothing
    sim.setLookDrawn(500, true); // nothing
    EXPECT_FALSE(sim.lookDrawn(0));
    EXPECT_EQ(sim.looks().size(), 2u);
}

TEST(ParticleLooks, WrittenBackAndEditable) {
    khy::ParticleSim sim(100);
    khy::ParticleLibrary lib(sim);
    std::string error;
    ASSERT_TRUE(lib.add(nlohmann::json::parse(R"({ "leafy": { "layers": [ { "kind": "flake", "count": 5, "model": "SM_FX_Leaf_01", "texture": "Leaf_Autumn.png" } ] } })"), &error)) << error;
    const nlohmann::json j = khy::ParticleLibrary::toJson(*lib.effect("leafy"));
    EXPECT_EQ(j["layers"][0]["model"], "SM_FX_Leaf_01");
    EXPECT_EQ(j["layers"][0]["texture"], "Leaf_Autumn.png");
    // The Effects panel: both keys are in its table, refused on the wrong kind with the engine's words.
    ASSERT_NE(khy::editor::effectField("model"), nullptr);
    ASSERT_NE(khy::editor::effectField("texture"), nullptr);
    nlohmann::json layer = khy::editor::newLayer("flake", false);
    EXPECT_EQ(khy::editor::setLayerField(layer, "model", "SM_FX_Shard_01"), "");
    EXPECT_EQ(khy::editor::clearLayerField(layer, "model"), "");
    nlohmann::json glow = khy::editor::newLayer("glow", false);
    EXPECT_NE(khy::editor::setLayerField(glow, "texture", "FX_Smoke_01.png"), "");
    EXPECT_FALSE(glow.contains("texture"));
}
