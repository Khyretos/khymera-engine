---
id: performance/uploads-never-wait-for-the-gpu-queue
title: "Uploads never wait for the GPU queue: a fence per upload, staging kept until done"
area: performance
kind: fix
status: merged
date: 2026-11-16
tasks: [217b]
tags: [upload, staging buffer, fence, queue wait, vkQueueWaitIdle, streaming, stutter, device-local, texture upload, frame stall, sync validation]
what: "The crowd town streamed in behind the menu in 4-8 s where it builds in 0.3 s at once, and the menu ran at 21-24 fps meanwhile: every new device-local buffer (each mesh part, each level of detail) waited twice for the whole graphics queue (Buffer::createDeviceLocal, 522 waits in one start). In a running frame each wait costs what the GPU still has to draw."
why: "Kees: performance is key, no frame stalls. Streaming exists so the menu stays smooth while things load; uploads that drain the GPU every time undo it."
how: "kke::UploadQueue (engine/include/kke/UploadQueue.h), one per VulkanDevice: the copy goes in a command buffer of its own between two barriers and is submitted with a fence; the call returns at once. The opening barrier (all commands -> transfer) orders the copy after earlier work on the GPU, so memory VMA hands out again after a finished frame read it is safe and the sync validation layer sees it ordered (the reason for the old idle wait, commit 456bb344). The closing barrier (transfer write -> all commands, memory read/write) makes the data visible to everything submitted later. The staging buffer lives in the queue until its fence signals; Application frees finished ones once a frame. A buffer or texture freed before its copy ran waits for that one fence (its upload ticket), never for the queue. Buffer::createDeviceLocal and VulkanTexture's own upload both use it."
purpose: "Any upload while frames run: never vkQueueWaitIdle/vkDeviceWaitIdle for it; fence it, keep the source alive until the fence, order it with barriers."
settings: []
proof: [showcase/3d-gameplay/task217b/]
related: [performance/a-start-never-looks-frozen, performance/make-first-use-things-while-loading]
---

## Tests

tests/test_upload_queue.cpp: tickets count up, ticket 0 (no upload) is always done, a finished
fence finishes every upload before it, a late older fence never undoes a newer one. The log's
"GPU queue waits after the first frame" line no longer lists Buffer.cpp or rhi/VulkanDevice.cpp.
