// EffectFields (task 158-37): the particle effect editor's table of layer settings and its checked edits.
#include "khy/EffectFields.h"

#include "khy/DataFile.h"
#include "khy/ParticleLibrary.h"

#include <gtest/gtest.h>

using namespace khy::editor;
using json = nlohmann::json;

TEST(EffectFields, EveryNewLayerKindValidates) {
    for (const char* kind : { "smoke", "spark", "glow", "flake", "ring" })
        for (bool stream : { false, true }) EXPECT_EQ(checkLayer(newLayer(kind, stream)), "") << kind << (stream ? " stream" : " burst");
}

TEST(EffectFields, EveryFieldIsAKeyTheEngineAccepts) {
    // The default value of each field, set on a fresh layer, is accepted (or refused only for a real reason, never "unknown").
    for (const EffectField& f : effectFields()) {
        json layer = newLayer("glow", true);
        const json v = layerFieldValue(layer, f);
        const std::string error = setLayerField(layer, f.key, v);
        EXPECT_EQ(error.find("unknown"), std::string::npos) << f.key << ": " << error;
        EXPECT_NE(f.tip, nullptr);
        EXPECT_NE(std::string(f.tip), "") << f.key;
        EXPECT_NE(std::string(f.label), "") << f.key;
    }
    EXPECT_NE(effectField("onDeath"), nullptr);
    EXPECT_EQ(effectField("nothing"), nullptr);
}

TEST(EffectFields, TheTableCoversEveryKeyOfTheBuiltInEffects) {
    json all;
    std::string error;
    ASSERT_TRUE(khy::datafile::parse(khy::ParticleLibrary::builtInYaml(), khy::datafile::Format::Yaml, all, &error)) << error;
    for (auto e = all.begin(); e != all.end(); ++e)
        for (const json& layer : e.value()["layers"])
            for (auto k = layer.begin(); k != layer.end(); ++k) EXPECT_NE(effectField(k.key()), nullptr) << e.key() << ": " << k.key() << " is not in the table";
}

TEST(EffectFields, EveryBuiltInLayerRoundTripsThroughOneEditAtATime) {
    json all;
    std::string error;
    ASSERT_TRUE(khy::datafile::parse(khy::ParticleLibrary::builtInYaml(), khy::datafile::Format::Yaml, all, &error)) << error;
    for (auto e = all.begin(); e != all.end(); ++e)
        for (const json& layer : e.value()["layers"]) {
            json rebuilt = newLayer("smoke", layer.contains("rate"));
            if (layer.contains("kind")) { // first: flame needs a glow
                EXPECT_EQ(setLayerField(rebuilt, "kind", layer["kind"]), "") << e.key();
            }
            for (auto k = layer.begin(); k != layer.end(); ++k) {
                if (k.key() == "kind" || k.key() == "gpu" || k.key() == "ribbon") continue; // gpu and ribbon last: they restrict the rest
                const std::string why = setLayerField(rebuilt, k.key(), k.value());
                EXPECT_EQ(why, "") << e.key() << "." << k.key();
            }
            for (const char* late : { "gpu", "ribbon" })
            {
                if (layer.contains(late)) {
                    EXPECT_EQ(setLayerField(rebuilt, late, layer[late]), "") << e.key() << "." << late;
                }
            }
        }
}

TEST(EffectFields, ABadValueIsRefusedWithTheEnginesReasonAndChangesNothing) {
    json layer = newLayer("smoke", true);
    const json before = layer;
    EXPECT_NE(setLayerField(layer, "follow", 2), "");
    EXPECT_NE(setLayerField(layer, "turbulenceSize", 0), "");
    EXPECT_NE(setLayerField(layer, "kind", "plasma"), "");
    EXPECT_NE(setLayerField(layer, "flame", 3), "");            // flame is for glow layers
    EXPECT_NE(setLayerField(layer, "nonsense", 1), "");
    EXPECT_NE(clearLayerField(layer, "rate"), "");              // a layer keeps its count or rate
    EXPECT_EQ(layer, before);
}

TEST(EffectFields, ClearingAKeyBringsTheFallbackBack) {
    json layer = newLayer("glow", true);
    ASSERT_EQ(setLayerField(layer, "drag", 3), "");
    EXPECT_EQ(layerFieldValue(layer, *effectField("drag")), 3);
    ASSERT_EQ(clearLayerField(layer, "drag"), "");
    EXPECT_EQ(layerFieldValue(layer, *effectField("drag")), 1.0f);
}

TEST(EffectFields, ASummaryReadsInWords) {
    EXPECT_EQ(layerSummary(newLayer("spark", false)), "spark, a burst of 20");
    EXPECT_EQ(layerSummary(newLayer("smoke", true)), "smoke, a stream of 10 a second");
}
