---
id: performance/the-device-keeps-what-a-frame-still-draws
title: "A dropped buffer waits until no frame draws with it, whoever dropped it"
area: performance
kind: fix
status: queued
date: 2026-12-22
tasks: [rule]
tags: [vulkan, buffers, crash, renderer]
what: "A second dent in a car, a change of clothes and a new hair colour threw buffers and bind groups away while the frame before could still be drawing with them: a frame of garbage or a driver error."
why: "Textures and pipelines waited for the frames in flight, buffers and bind groups were freed on the spot. Every owner had to remember to retire them first, and twenty places did it their own way or not at all."
how: "Dropping an rhi::Buffer or giving back a bind group now puts it on the device's deferred list, like textures. Emptying that list repeats until nothing is left, as what goes may hold buffers itself. After a frame that was given up the next one waits for every slot."
purpose: "Swapping what is drawn is safe at any moment, in every game."
proof: [tests/test_vulkan_layers.cpp]
source: engine/src/backends/render/vulkan/VulkanGpuDevice.cpp
---

## How to check it

`khy_tests --gtest_filter='VulkanBuffers.*'`. On a PC with the validation layers: dent a car twice in one spot, change clothes in
the character creator and change the hair colour in `jiggle_demo`; the log ends with `validation summary: 0 error(s)`.

## The lesson

A rule that every caller has to remember is kept by most of them. Where the thing itself can keep the rule, put it there: one
place to get right, and the next caller is safe without knowing.
