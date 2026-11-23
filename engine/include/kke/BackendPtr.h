#pragma once

#include <memory>

namespace kke {

// A render backend object that an engine class owns (Application, ModelModule). It is
// deleted in the backend's own source file (backends/render/vulkan/<Class>Vulkan.cpp), so
// the class's header and its portable source need only the type's name, never its backend header.
template <class T>
struct BackendDelete {
    BackendDelete() = default;
    BackendDelete(std::default_delete<T>) {} // from std::make_unique
    void operator()(T* object) const;
};
template <class T>
using BackendPtr = std::unique_ptr<T, BackendDelete<T>>;

} // namespace kke
