# khy/BackendPtr.h

A render backend object that an engine class owns (Application, ModelModule). It is deleted in the backend's own source file (backends/render/vulkan/<Class>Vulkan.cpp), so the class's header and its portable source need only the type's name, never its backend header.

- `struct BackendDelete`: A render backend object that an engine class owns (Application, ModelModule). It is deleted in the backend's own source file (backends/render/vulkan/<Class>Vulkan.cpp), so the class's header and its portable source need only the type's name, never its backend header.
