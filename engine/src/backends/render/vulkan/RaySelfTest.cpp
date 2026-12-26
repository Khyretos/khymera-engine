#include "RayScene.h"

#include "SubmitNow.h"
#include "PipelineCache.h"
#include "ShaderUtils.h"
#include "VulkanCheck.h"
#include "VulkanDevice.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

// khy::rayQuerySelfTest (ENG-F02): rays through a small khy::RayScene on the
// GPU (engine/shaders/ray_selftest.comp), checked against the same rays on the CPU.
// KHY_RAY_SELFTEST=1 runs it at start; CI runs it on lavapipe.

namespace khy {

namespace {

// The nearest hit of a ray with a triangle list, on the CPU (Moller-Trumbore).
float hitTriangles(const std::vector<glm::vec3>& p, const std::vector<uint32_t>& idx, const glm::vec3& o, const glm::vec3& d, float tMax) {
    float best = -1.0f;
    for (size_t i = 0; i + 2 < idx.size(); i += 3) {
        const glm::vec3 a = p[idx[i]], e1 = p[idx[i + 1]] - a, e2 = p[idx[i + 2]] - a;
        const glm::vec3 h = glm::cross(d, e2);
        const float det = glm::dot(e1, h);
        if (std::abs(det) < 1e-9f) continue;
        const glm::vec3 s = o - a;
        const float u = glm::dot(s, h) / det;
        if (u < 0.0f || u > 1.0f) continue;
        const glm::vec3 q = glm::cross(s, e1);
        const float v = glm::dot(d, q) / det;
        if (v < 0.0f || u + v > 1.0f) continue;
        const float t = glm::dot(e2, q) / det;
        if (t > 0.0f && t < tMax && (best < 0.0f || t < best)) best = t;
    }
    return best;
}

} // namespace

bool rayQuerySelfTest(VulkanDevice& device, std::string* report) {
    auto say = [&](const std::string& s) {
        if (report) *report = s;
    };
    if (!device.rayQuery()) {
        say("no ray query on this device");
        return false;
    }
    // Two boxes (one turned 45 degrees) and a floor, each instance with its own number.
    struct Shape { std::vector<glm::vec3> p; std::vector<uint32_t> idx; };
    std::vector<Shape> shapes(4);
    for (int i = 0; i < 8; ++i) shapes[0].p.push_back(glm::vec3(i & 1 ? 0.5f : -0.5f, i & 2 ? 0.5f : -0.5f, i & 4 ? 0.5f : -0.5f));
    shapes[0].idx = { 0, 2, 1, 1, 2, 3, 4, 5, 6, 5, 7, 6, 0, 1, 4, 1, 5, 4, 2, 6, 3, 3, 6, 7, 0, 4, 2, 2, 4, 6, 1, 3, 5, 3, 7, 5 };
    shapes[1].p = { { -10, 0, -10 }, { 10, 0, -10 }, { -10, 0, 10 }, { 10, 0, 10 } };
    shapes[1].idx = { 0, 2, 1, 1, 2, 3 };
    // A triangle whose vertices move after it is built (a skinned part): refit, it must be met where it moved to.
    shapes[2].p = { { 5, -1, -6 }, { 7, -1, -6 }, { 6, 1, -6 } };
    shapes[2].idx = { 0, 1, 2 };
    // A mesh whose corner numbers change after it is built (a wall that lost a piece): first its left triangle, then only its
    // right one, the rest of its room empty. Built again, a ray must meet the right one and pass where the left one was.
    shapes[3].p = { { -7, -1, -6 }, { -5, -1, -6 }, { -6, 1, -6 }, { -10, -1, -6 }, { -8, -1, -6 }, { -9, 1, -6 } };
    shapes[3].idx = { 3, 4, 5, 0, 0, 0 };
    struct Inst { int shape; glm::mat4 t; uint32_t custom; };
    const std::vector<Inst> insts = {
        { 0, glm::translate(glm::mat4(1.0f), glm::vec3(0, 0, -5)), 7 },
        { 0, glm::rotate(glm::translate(glm::mat4(1.0f), glm::vec3(3, 0, -5)), glm::radians(45.0f), glm::vec3(0, 1, 0)), 9 },
        { 1, glm::translate(glm::mat4(1.0f), glm::vec3(0, -1, 0)), 3 },
        { 2, glm::mat4(1.0f), 11 },
        { 3, glm::mat4(1.0f), 13 },
    };
    struct Ray { glm::vec3 o, d; float tMax; };
    const std::vector<Ray> rays = {
        { { 0, 0, 0 }, { 0, 0, -1 }, 100.0f },                          // box 7's front face
        { { 3, 0, 0 }, { 0, 0, -1 }, 100.0f },                          // box 9's corner
        { { 0, 0, 0 }, glm::normalize(glm::vec3(0, -1, -1)), 100.0f },  // the floor
        { { 0, 5, 0 }, { 0, 1, 0 }, 100.0f },                           // the sky: a miss
        { { 0, 0, 0 }, { 0, 0, -1 }, 2.0f },                            // too short to reach anything
        { { 0, 0, -10 }, { 0, 0, 1 }, 100.0f },                         // box 7 from behind
        { { 6, 0, 0 }, { 0, 0, -1 }, 100.0f },                          // the moved triangle: at z = -6 now, not -3
        { { -9, 0, 0 }, { 0, 0, -1 }, 100.0f },                         // the mesh with other corner numbers: what it has now
        { { -6, 0, 0 }, { 0, 0, -1 }, 100.0f },                         // and nothing where its first triangle was
    };
    try {
        RayScene scene(device, RayScene::Mode::Hardware); // this test is of ray query, even when the game draws with software rays
        std::vector<RayScene::Geometry> geo;
        geo.reserve(static_cast<size_t>(2));
        for (size_t s = 0; s < 2; ++s) geo.push_back(scene.addTriangles(shapes[s].p, shapes[s].idx));
        // The moving triangle: vec4 vertices (16-byte stride) in host memory, built at z = -3, then moved.
        const VkBufferUsageFlags input = VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT | VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR;
        Buffer moving(device, 3 * sizeof(glm::vec4), input, BufferMemory::Upload);
        Buffer movingIdx(device, 3 * sizeof(uint32_t), input, BufferMemory::Upload);
        std::vector<glm::vec4> before, after;
        for (const glm::vec3& p : shapes[2].p) {
            before.push_back(glm::vec4(p.x, p.y, -3.0f, 1.0f));
            after.push_back(glm::vec4(p, 1.0f));
        }
        moving.upload(before.data(), before.size() * sizeof(glm::vec4));
        movingIdx.upload(shapes[2].idx.data(), shapes[2].idx.size() * sizeof(uint32_t));
        geo.push_back(scene.addDynamic(moving.deviceAddress(), sizeof(glm::vec4), 3, movingIdx.deviceAddress(), 3));
        std::vector<glm::vec4> wall;
        wall.reserve(shapes[3].p.size());
        for (const glm::vec3& p : shapes[3].p) wall.push_back(glm::vec4(p, 1.0f));
        const std::vector<uint32_t> wallBefore = { 0, 1, 2, 0, 0, 0 };
        Buffer wallCorners(device, wall.size() * sizeof(glm::vec4), input, BufferMemory::Upload);
        Buffer wallIdx(device, wallBefore.size() * sizeof(uint32_t), input, BufferMemory::Upload);
        wallCorners.upload(wall.data(), wall.size() * sizeof(glm::vec4));
        wallIdx.upload(wallBefore.data(), wallBefore.size() * sizeof(uint32_t));
        geo.push_back(scene.addDynamic(wallCorners.deviceAddress(), sizeof(glm::vec4), static_cast<uint32_t>(wall.size()), wallIdx.deviceAddress(),
                                       static_cast<uint32_t>(wallBefore.size())));
        submitNow(device, [&](VkCommandBuffer cmd) { scene.build(cmd, 1); }); // built where it was (with the next build())
        moving.upload(after.data(), after.size() * sizeof(glm::vec4));
        wallIdx.upload(shapes[3].idx.data(), shapes[3].idx.size() * sizeof(uint32_t));
        for (const Inst& i : insts) scene.add(geo[static_cast<size_t>(i.shape)], i.t, i.custom);

        std::vector<glm::vec4> rayData;
        for (const Ray& r : rays) {
            rayData.push_back(glm::vec4(r.o, r.tMax));
            rayData.push_back(glm::vec4(r.d, 0.0f));
        }
        Buffer rayBuffer = Buffer::createDeviceLocal(device, rayData.data(), rayData.size() * sizeof(glm::vec4), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
        Buffer hitBuffer(device, rays.size() * sizeof(glm::vec4), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, BufferMemory::Readback);

        VkDevice dev = device.device();
        std::array<VkDescriptorSetLayoutBinding, 3> b{};
        b[0] = { 0, VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr };
        b[1] = { 1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr };
        b[2] = { 2, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr };
        VkDescriptorSetLayoutCreateInfo li{};
        li.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
        li.bindingCount = static_cast<uint32_t>(b.size());
        li.pBindings = b.data();
        VkDescriptorSetLayout setLayout;
        VK_CHECK(vkCreateDescriptorSetLayout(dev, &li, nullptr, &setLayout));
        VkPushConstantRange range{ VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(uint32_t) };
        VkPipelineLayoutCreateInfo pl{};
        pl.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
        pl.setLayoutCount = 1;
        pl.pSetLayouts = &setLayout;
        pl.pushConstantRangeCount = 1;
        pl.pPushConstantRanges = &range;
        VkPipelineLayout layout;
        VK_CHECK(vkCreatePipelineLayout(dev, &pl, nullptr, &layout));
        VkShaderModule comp = loadShaderModule(device, "shaders/ray_selftest.comp.spv");
        VkComputePipelineCreateInfo cp{};
        cp.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
        cp.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        cp.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
        cp.stage.module = comp;
        cp.stage.pName = "main";
        cp.layout = layout;
        VkPipeline pipeline;
        VK_CHECK(pipelinecache::createCompute(dev, &cp, &pipeline));
        vkDestroyShaderModule(dev, comp, nullptr);
        const std::array<VkDescriptorPoolSize, 2> sizes{ { { VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR, 1 }, { VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 2 } } };
        VkDescriptorPoolCreateInfo pi{};
        pi.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
        pi.maxSets = 1;
        pi.poolSizeCount = static_cast<uint32_t>(sizes.size());
        pi.pPoolSizes = sizes.data();
        VkDescriptorPool pool;
        VK_CHECK(vkCreateDescriptorPool(dev, &pi, nullptr, &pool));
        VkDescriptorSetAllocateInfo ai{};
        ai.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
        ai.descriptorPool = pool;
        ai.descriptorSetCount = 1;
        ai.pSetLayouts = &setLayout;
        VkDescriptorSet set;
        VK_CHECK(vkAllocateDescriptorSets(dev, &ai, &set));

        submitNow(device, [&](VkCommandBuffer cmd) {
            scene.refit(cmd, geo[2], moving.deviceAddress());
            scene.refit(cmd, geo[3], wallCorners.deviceAddress(), true);
            scene.build(cmd, 0);
            const auto tlas = scene.topLevel(0);
            VkWriteDescriptorSetAccelerationStructureKHR asw{};
            asw.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET_ACCELERATION_STRUCTURE_KHR;
            asw.accelerationStructureCount = 1;
            asw.pAccelerationStructures = &tlas;
            VkDescriptorBufferInfo rb{ rayBuffer.handle(), 0, VK_WHOLE_SIZE }, hb{ hitBuffer.handle(), 0, VK_WHOLE_SIZE };
            std::array<VkWriteDescriptorSet, 3> w{};
            for (uint32_t i = 0; i < 3; ++i) {
                w[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
                w[i].dstSet = set;
                w[i].dstBinding = i;
                w[i].descriptorCount = 1;
                w[i].descriptorType = i == 0 ? VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR : VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
            }
            w[0].pNext = &asw;
            w[1].pBufferInfo = &rb;
            w[2].pBufferInfo = &hb;
            vkUpdateDescriptorSets(dev, static_cast<uint32_t>(w.size()), w.data(), 0, nullptr);
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, pipeline);
            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, layout, 0, 1, &set, 0, nullptr);
            const uint32_t count = static_cast<uint32_t>(rays.size());
            vkCmdPushConstants(cmd, layout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(count), &count);
            vkCmdDispatch(cmd, (count + 63) / 64, 1, 1);
            VkMemoryBarrier mb{};
            mb.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
            mb.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
            mb.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
            vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &mb, 0, nullptr, 0, nullptr);
        });
        std::vector<glm::vec4> hits(rays.size());
        hitBuffer.download(hits.data(), hits.size() * sizeof(glm::vec4));
        vkDestroyPipeline(dev, pipeline, nullptr);
        vkDestroyPipelineLayout(dev, layout, nullptr);
        vkDestroyDescriptorPool(dev, pool, nullptr);
        vkDestroyDescriptorSetLayout(dev, setLayout, nullptr);

        // The same rays on the CPU, through each instance's inverse transform.
        int good = 0;
        std::string bad;
        for (size_t r = 0; r < rays.size(); ++r) {
            float best = -1.0f;
            uint32_t custom = 0;
            for (const Inst& i : insts) {
                const glm::mat4 inv = glm::inverse(i.t);
                const glm::vec3 o = glm::vec3(inv * glm::vec4(rays[r].o, 1.0f)), d = glm::vec3(inv * glm::vec4(rays[r].d, 0.0f));
                const Shape& s = shapes[static_cast<size_t>(i.shape)];
                const float t = hitTriangles(s.p, s.idx, o, d, rays[r].tMax);
                if (t > 0.0f && (best < 0.0f || t < best)) {
                    best = t;
                    custom = i.custom;
                }
            }
            const bool ok = best < 0.0f ? hits[r].x < 0.0f
                                        : std::abs(hits[r].x - best) < 1e-3f * std::max(1.0f, best) &&
                                              static_cast<uint32_t>(std::lround(hits[r].y)) == custom;
            if (ok) {
                ++good;
            } else {
                char buf[128];
                std::snprintf(buf, sizeof(buf), " ray %zu: GPU t %.3f #%u, expected t %.3f #%u;", r, static_cast<double>(hits[r].x),
                              static_cast<unsigned>(std::lround(hits[r].y)), static_cast<double>(best), custom);
                bad += buf;
            }
        }
        char buf[96];
        std::snprintf(buf, sizeof(buf), "%d of %zu rays as expected", good, rays.size());
        say(std::string(buf) + bad);
        return good == static_cast<int>(rays.size());
    } catch (const std::exception& e) {
        say(e.what());
        return false;
    }
}

namespace {

// Whether a ray hits any triangle of a list (t in (0, tMax)), on the CPU.
bool blockedByTriangles(const std::vector<glm::vec3>& p, const std::vector<uint32_t>& idx, const glm::vec3& o, const glm::vec3& d, float tMax) {
    const float t = hitTriangles(p, idx, o, d, tMax);
    return t > 0.0f && t < tMax;
}

} // namespace

bool softwareRaySelfTest(VulkanDevice& device, std::string* report) {
    auto say = [&](const std::string& s) {
        if (report) *report = s;
    };
    if (!device.bufferAddresses()) {
        say("no buffer device addresses on this device");
        return false;
    }
    // A floor, 60 boxes of every size and turn (some scaled), and a skinned sheet of 32 triangles that moves after it is built.
    std::vector<glm::vec3> box;
    box.reserve(8);
    for (int i = 0; i < 8; ++i) box.push_back(glm::vec3(i & 1 ? 0.5f : -0.5f, i & 2 ? 0.5f : -0.5f, i & 4 ? 0.5f : -0.5f));
    const std::vector<uint32_t> boxIdx = { 0, 2, 1, 1, 2, 3, 4, 5, 6, 5, 7, 6, 0, 1, 4, 1, 5, 4, 2, 6, 3, 3, 6, 7, 0, 4, 2, 2, 4, 6, 1, 3, 5, 3, 7, 5 };
    const std::vector<glm::vec3> floorP = { { -40, 0, -40 }, { 40, 0, -40 }, { -40, 0, 40 }, { 40, 0, 40 } };
    const std::vector<uint32_t> floorIdx = { 0, 2, 1, 1, 2, 3 };
    std::vector<glm::vec3> sheetBefore, sheetAfter;
    std::vector<uint32_t> sheetIdx;
    for (int z = 0; z <= 4; ++z)
        for (int x = 0; x <= 4; ++x) {
            sheetBefore.push_back(glm::vec3(static_cast<float>(x) * 1.5f - 3.0f, 0.0f, static_cast<float>(z) * 1.5f - 3.0f));
            sheetAfter.push_back(glm::vec3(static_cast<float>(x) * 1.5f - 3.0f, 0.6f * std::sin(static_cast<float>(x) * 1.3f + static_cast<float>(z)), static_cast<float>(z) * 1.5f - 3.0f) + glm::vec3(4.0f, 1.0f, -2.0f));
        }
    for (int z = 0; z < 4; ++z)
        for (int x = 0; x < 4; ++x) {
            const uint32_t a = static_cast<uint32_t>(z * 5 + x);
            sheetIdx.insert(sheetIdx.end(), { a, a + 5, a + 1, a + 1, a + 5, a + 6 });
        }
    struct Inst { int shape; glm::mat4 t; };
    std::vector<Inst> insts = { { 1, glm::translate(glm::mat4(1.0f), glm::vec3(0, -1, 0)) }, { 2, glm::translate(glm::mat4(1.0f), glm::vec3(0, 3, 0)) } };
    uint32_t seed = 12345u;
    auto rnd = [&](float lo, float hi) {
        seed = seed * 1664525u + 1013904223u;
        return lo + (hi - lo) * static_cast<float>(seed >> 8) / 16777216.0f;
    };
    for (int i = 0; i < 60; ++i) {
        glm::mat4 t = glm::translate(glm::mat4(1.0f), glm::vec3(rnd(-25, 25), rnd(0, 6), rnd(-25, 25)));
        t = glm::rotate(t, rnd(0, 6.28f), glm::normalize(glm::vec3(rnd(-1, 1), 1.0f, rnd(-1, 1))));
        t = glm::scale(t, glm::vec3(rnd(0.3f, 4.0f), rnd(0.3f, 3.0f), rnd(0.3f, 4.0f)));
        insts.push_back({ 0, t });
    }
    const glm::vec3 sun = glm::normalize(glm::vec3(0.35f, 1.0f, 0.25f));
    // Points on the floor and in the air among the boxes, each asked: is the sun blocked within 200 m?
    std::vector<glm::vec4> points;
    points.reserve(4000);
    for (int i = 0; i < 4000; ++i) points.push_back(glm::vec4(rnd(-30, 30), i % 2 ? -0.98f : rnd(-0.9f, 5.0f), rnd(-30, 30), 200.0f));
    try {
        RayScene scene(device, RayScene::Mode::Software);
        std::vector<RayScene::Geometry> geo = { scene.addTriangles(box, boxIdx), scene.addTriangles(floorP, floorIdx) };
        const VkBufferUsageFlags input = VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
        Buffer moving(device, sheetBefore.size() * sizeof(glm::vec4), input, BufferMemory::Upload);
        Buffer movingIdx(device, sheetIdx.size() * sizeof(uint32_t), input, BufferMemory::Upload);
        std::vector<glm::vec4> v4;
        v4.reserve(sheetBefore.size());
        for (const glm::vec3& p : sheetBefore) v4.push_back(glm::vec4(p, 1.0f));
        moving.upload(v4.data(), v4.size() * sizeof(glm::vec4));
        movingIdx.upload(sheetIdx.data(), sheetIdx.size() * sizeof(uint32_t));
        geo.push_back(scene.addDynamic(moving.deviceAddress(), sizeof(glm::vec4), static_cast<uint32_t>(sheetBefore.size()),
                                       movingIdx.deviceAddress(), static_cast<uint32_t>(sheetIdx.size())));
        // It moves (as a skinned mesh does) and is refitted, not rebuilt: rays must meet it where it is now.
        v4.clear();
        for (const glm::vec3& p : sheetAfter) v4.push_back(glm::vec4(p, 1.0f));
        moving.upload(v4.data(), v4.size() * sizeof(glm::vec4));
        scene.setBounds(geo[2], glm::vec3(-4, -2, -6), glm::vec3(10, 3, 4));
        for (const Inst& i : insts) scene.add(geo[static_cast<size_t>(i.shape)], i.t, 0);
        scene.setSunGrid(sun, glm::vec3(0.0f), 60.0f);

        Buffer pointBuffer = Buffer::createDeviceLocal(device, points.data(), points.size() * sizeof(glm::vec4), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
        Buffer resultBuffer(device, points.size() * sizeof(uint32_t), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, BufferMemory::Readback);
        VkDevice dev = device.device();
        std::array<VkDescriptorSetLayoutBinding, 8> b{};
        for (uint32_t i = 0; i < 8; ++i) b[i] = { i, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr };
        VkDescriptorSetLayoutCreateInfo li{};
        li.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
        li.bindingCount = static_cast<uint32_t>(b.size());
        li.pBindings = b.data();
        VkDescriptorSetLayout setLayout;
        VK_CHECK(vkCreateDescriptorSetLayout(dev, &li, nullptr, &setLayout));
        VkPushConstantRange range{ VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(uint32_t) };
        VkPipelineLayoutCreateInfo pl{};
        pl.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
        pl.setLayoutCount = 1;
        pl.pSetLayouts = &setLayout;
        pl.pushConstantRangeCount = 1;
        pl.pPushConstantRanges = &range;
        VkPipelineLayout layout;
        VK_CHECK(vkCreatePipelineLayout(dev, &pl, nullptr, &layout));
        VkShaderModule comp = loadShaderModule(device, "shaders/sw_selftest.comp.spv");
        VkComputePipelineCreateInfo cp{};
        cp.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
        cp.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        cp.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
        cp.stage.module = comp;
        cp.stage.pName = "main";
        cp.layout = layout;
        VkPipeline pipeline;
        VK_CHECK(pipelinecache::createCompute(dev, &cp, &pipeline));
        vkDestroyShaderModule(dev, comp, nullptr);
        const VkDescriptorPoolSize size{ VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 8 };
        VkDescriptorPoolCreateInfo pi{};
        pi.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
        pi.maxSets = 1;
        pi.poolSizeCount = 1;
        pi.pPoolSizes = &size;
        VkDescriptorPool pool;
        VK_CHECK(vkCreateDescriptorPool(dev, &pi, nullptr, &pool));
        VkDescriptorSetAllocateInfo ai{};
        ai.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
        ai.descriptorPool = pool;
        ai.descriptorSetCount = 1;
        ai.pSetLayouts = &setLayout;
        VkDescriptorSet set;
        VK_CHECK(vkAllocateDescriptorSets(dev, &ai, &set));

        // Built once outside (the first build packs, which waits for the GPU), then refitted and traced in one go.
        submitNow(device, [&](VkCommandBuffer cmd) { scene.build(cmd, 0); });
        scene.refit(VK_NULL_HANDLE, geo[2], moving.deviceAddress());
        submitNow(device, [&](VkCommandBuffer cmd) {
            scene.build(cmd, 0);
            const RayScene::SoftwareBuffers sb = scene.softwareBuffers(0);
            const std::array<VkBuffer, 8> buffers{ sb.nodes, sb.tris, sb.dynNodes, sb.dynPrims, sb.instances, sb.grid, pointBuffer.handle(),
                                                   resultBuffer.handle() };
            std::array<VkDescriptorBufferInfo, 8> infos{};
            std::array<VkWriteDescriptorSet, 8> w{};
            for (uint32_t i = 0; i < 8; ++i) {
                infos[i] = { buffers[i], 0, VK_WHOLE_SIZE };
                w[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
                w[i].dstSet = set;
                w[i].dstBinding = i;
                w[i].descriptorCount = 1;
                w[i].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
                w[i].pBufferInfo = &infos[i];
            }
            vkUpdateDescriptorSets(dev, static_cast<uint32_t>(w.size()), w.data(), 0, nullptr);
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, pipeline);
            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, layout, 0, 1, &set, 0, nullptr);
            const uint32_t count = static_cast<uint32_t>(points.size());
            vkCmdPushConstants(cmd, layout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(count), &count);
            vkCmdDispatch(cmd, (count + 63) / 64, 1, 1);
            VkMemoryBarrier mb{};
            mb.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
            mb.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
            mb.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
            vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &mb, 0, nullptr, 0, nullptr);
        });
        std::vector<uint32_t> blocked(points.size());
        resultBuffer.download(blocked.data(), blocked.size() * sizeof(uint32_t));
        vkDestroyPipeline(dev, pipeline, nullptr);
        vkDestroyDescriptorPool(dev, pool, nullptr);
        vkDestroyPipelineLayout(dev, layout, nullptr);
        vkDestroyDescriptorSetLayout(dev, setLayout, nullptr);

        // Every triangle on the CPU, in world space; the sheet where it moved to.
        const std::vector<glm::vec3>* shapes[3] = { &box, &floorP, &sheetAfter };
        const std::vector<uint32_t>* shapeIdx[3] = { &boxIdx, &floorIdx, &sheetIdx };
        int agree = 0, disagree = 0, shaded = 0, bySheet = 0;
        std::string bad;
        for (size_t i = 0; i < points.size(); ++i) {
            const glm::vec3 p(points[i]);
            bool want = false;
            for (const Inst& in : insts) {
                const glm::mat4 inv = glm::inverse(in.t);
                const glm::vec3 o = glm::vec3(inv * glm::vec4(p, 1.0f)), d = glm::vec3(inv * glm::vec4(sun, 0.0f));
                if (blockedByTriangles(*shapes[in.shape], *shapeIdx[in.shape], o, d, points[i].w)) {
                    want = true;
                    bySheet += in.shape == 2;
                    break;
                }
            }
            shaded += want;
            if (want == (blocked[i] != 0)) {
                ++agree;
            } else if (++disagree <= 4) {
                char buf[128];
                std::snprintf(buf, sizeof(buf), " point (%.2f %.2f %.2f): GPU %s, expected %s;", static_cast<double>(p.x), static_cast<double>(p.y),
                              static_cast<double>(p.z), blocked[i] ? "shadow" : "sun", want ? "shadow" : "sun");
                bad += buf;
            }
        }
        char buf[160];
        std::snprintf(buf, sizeof(buf), "%d of %zu points as every triangle says (%d in shadow, %d of them under the moved skinned sheet)", agree,
                      points.size(), shaded, bySheet);
        say(std::string(buf) + bad);
        // A ray that grazes an edge may round either way: allow one in a thousand.
        return disagree * 1000 <= static_cast<int>(points.size()) && shaded > 100 && bySheet > 5;
    } catch (const std::exception& e) {
        say(e.what());
        return false;
    }
}

} // namespace khy
