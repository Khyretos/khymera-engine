# khy/FrameRetireQueue.h

Holds GPU resources (vertex buffers of a removed object, say) until no command buffer can still be using them. Freeing a buffer the moment its owner goes away is wrong while frames are in flight: the last one or two submitted frames may still read it ("vkDestroyBuffer(): can't be called on VkBuffer ... currently in use by VkCommandBuffer").

- `class FrameRetireQueue`: Frame numbers are the renderer's count of recorded frames. A resource retired while frame N is the newest recorded one can be referenced by frames up to N, so it is released once frame N has completed on the GPU. Pure bookkeeping (no Vulkan), so it is unit-tested in tests/.
- `void retire(uint64_t newestRecordedFrame, std::shared_ptr<void> resource)`: Keeps `resource` until frame newestRecordedFrame has completed (see above).
- `size_t releaseCompleted(uint64_t completedFrame)`: Releases everything retired while frame <= completedFrame was the newest recorded one. Returns how many resources were released.
- `void releaseAll()`: Only once the device is idle. Whatever the released retire in turn goes too.
- `size_t pending() const`: How many resources wait to be freed.
