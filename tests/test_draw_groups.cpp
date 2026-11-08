#include "kke/DrawGroups.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <map>
#include <memory>
#include <random>
#include <tuple>
#include <vector>

namespace {

struct Item {
    uint64_t model = 0;
    uint64_t texture = 0;
    bool overlay = true;
    bool accepted = true;
    bool inView = true; // its bounds (width 1 in view, 2 out of it)
    int lod = 0;
    int id = 0;
    kke::DrawSlot drawSlot;
    kke::DrawGroupKey key() const { return { model, texture, overlay }; }
};

using Batches = std::map<std::tuple<uint64_t, uint64_t, bool, int>, std::vector<int>>;

// What ModelModule::buildBatches did before the groups were kept: every live
// item sorted into a fresh map by model, texture, overlay and level, runs of 2+ kept.
Batches reference(const std::vector<std::unique_ptr<Item>>& items, int lods) {
    Batches all, out;
    for (const auto& it : items)
        if (it && it->accepted && it->inView) all[{ it->model, it->texture, it->overlay, std::clamp(it->lod, 0, lods - 1) }].push_back(it->id);
    for (auto& [k, v] : all)
        if (v.size() >= 2) {
            std::sort(v.begin(), v.end());
            out[k] = v;
        }
    return out;
}

Batches collected(const kke::DrawGroups<Item>& g, int lods, std::vector<std::vector<Item*>>& scratch) {
    Batches out;
    g.collect(
        lods, [](const glm::vec3& lo, const glm::vec3& hi, uint8_t) { return hi.x - lo.x == 1.0f; },
        [](Item& i, const kke::DrawGroupKey& k) {
            EXPECT_TRUE(k == i.key()); // every member sits under its own key
            EXPECT_TRUE(i.inView) << "accept asked for one whose bounds are out of view";
            return i.accepted;
        },
        [](const Item& i) { return i.lod; },
        [&](const kke::DrawGroupKey& k, int lod, const std::vector<Item*>& list) {
            auto& v = out[{ k.model, k.texture, k.overlay, lod }];
            EXPECT_TRUE(v.empty()) << "a group and level emitted twice";
            for (const Item* i : list) v.push_back(i->id);
            std::sort(v.begin(), v.end());
        },
        scratch);
    return out;
}

} // namespace

// Random adds, removes, re-textures and overlay switches, checked after every
// step against the per-frame map the engine used to build.
TEST(DrawGroups, KeptGroupsBatchLikeAFreshMap) {
    std::mt19937 rng(7);
    const int lods = 4;
    std::vector<std::unique_ptr<Item>> items;
    kke::DrawGroups<Item> groups;
    std::vector<std::vector<Item*>> scratch;
    int nextId = 1;
    for (int step = 0; step < 4000; ++step) {
        const int op = static_cast<int>(rng() % 10);
        if (op < 4 || items.empty()) {
            auto it = std::make_unique<Item>();
            it->model = rng() % 12;
            it->texture = rng() % 4 == 0 ? 100 + rng() % 3 : 0;
            it->overlay = rng() % 5 != 0;
            it->id = nextId++;
            groups.insert(it.get(), it->key(), glm::vec3(float(it->id)), glm::vec3(float(it->id) + 1.0f));
            items.push_back(std::move(it));
        } else {
            auto& it = items[rng() % items.size()];
            if (!it) continue;
            if (op < 6) {
                groups.erase(it.get());
                EXPECT_EQ(it->drawSlot.group, -1);
                it.reset();
            } else if (op < 7) {
                it->texture = rng() % 2 ? 0 : 100 + rng() % 3;
                groups.rekey(it.get(), it->key());
            } else if (op < 8) {
                it->overlay = !it->overlay;
                groups.rekey(it.get(), it->key());
            } else if (op < 9) {
                it->inView = rng() % 3 != 0; // moved in or out of view
                groups.setBounds(it.get(), glm::vec3(float(it->id)), glm::vec3(float(it->id) + (it->inView ? 1.0f : 2.0f)));
            } else {
                it->accepted = rng() % 3 != 0; // hidden this pass
                it->lod = static_cast<int>(rng() % 6) - 1; // out of range clamps
            }
        }
        if (step % 50 == 0 || step > 3900) {
            ASSERT_EQ(collected(groups, lods, scratch), reference(items, lods)) << "step " << step;
        }
    }
    // Every slot points back at its item, and the bounds stayed with their items.
    for (const auto& g : groups.groups())
        for (size_t i = 0; i < g.members.size(); ++i) {
            EXPECT_EQ(g.members[i]->drawSlot.index, i);
            EXPECT_EQ(g.lo[i].x, float(g.members[i]->id));
        }
    groups.clear();
    for (const auto& it : items) {
        if (it) {
            EXPECT_EQ(it->drawSlot.group, -1);
        }
    }
    EXPECT_TRUE(collected(groups, lods, scratch).empty());
}

TEST(DrawGroups, EraseOfAnUngroupedItemDoesNothing) {
    kke::DrawGroups<Item> groups;
    Item a, b, loose;
    a.id = 1;
    b.id = 2;
    groups.insert(&a, a.key(), glm::vec3(0.0f), glm::vec3(1.0f));
    groups.insert(&b, b.key(), glm::vec3(0.0f), glm::vec3(1.0f));
    groups.erase(&loose);
    groups.erase(&a);
    groups.erase(&a); // twice
    ASSERT_EQ(groups.groups().size(), 1u);
    ASSERT_EQ(groups.groups()[0].members.size(), 1u);
    EXPECT_EQ(groups.groups()[0].members[0], &b);
    EXPECT_EQ(b.drawSlot.index, 0u);
}

// A model unloaded (ModelModule::unload): its emptied groups go, the others are renumbered with
// their members' slots and keys still finding them.
TEST(DrawGroups, DropEmptyRenumbersTheRest) {
    kke::DrawGroups<Item> groups;
    Item a, b, c, d;
    a.model = 1;
    b.model = 2;
    c.model = 3;
    d.model = 3;
    for (Item* it : { &a, &b, &c, &d }) groups.insert(it, it->key(), glm::vec3(0.0f), glm::vec3(1.0f));
    ASSERT_EQ(groups.groups().size(), 3u);
    groups.erase(&a);
    groups.erase(&b);
    EXPECT_FALSE(groups.dropEmpty([](const auto& g) { return g.key.model == 9; })); // none of model 9
    EXPECT_TRUE(groups.dropEmpty([](const auto& g) { return g.key.model == 1; }));
    ASSERT_EQ(groups.groups().size(), 2u);
    EXPECT_EQ(groups.groups()[0].key.model, 2u); // empty, but not picked: kept
    EXPECT_EQ(groups.groups()[1].key.model, 3u);
    EXPECT_EQ(c.drawSlot.group, 1);
    EXPECT_EQ(d.drawSlot.group, 1);
    // A new copy of model 3 joins its group, one of model 1 makes a new one.
    Item e, f;
    e.model = 3;
    f.model = 1;
    groups.insert(&e, e.key(), glm::vec3(0.0f), glm::vec3(1.0f));
    groups.insert(&f, f.key(), glm::vec3(0.0f), glm::vec3(1.0f));
    EXPECT_EQ(e.drawSlot.group, 1);
    EXPECT_EQ(groups.groups()[1].members.size(), 3u);
    EXPECT_EQ(f.drawSlot.group, 2);
    // A group with members is never dropped.
    EXPECT_FALSE(groups.dropEmpty([](const auto& g) { return g.key.model == 3; }));
}
