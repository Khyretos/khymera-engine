// A hot module for tests/test_hot_module.cpp, built twice: KKE_HOT_STEP 1 (the first build) and 10 (the "edited and
// rebuilt" one). It counts by its step each update and keeps the count across a reload.
#include "kke/HotModule.h"

#include <nlohmann/json.hpp>

namespace {

class HotCounter : public kke::Module, public kke::HotReloadable {
public:
    const char* name() const override { return "HotCounter"; }
    void update(const kke::UpdateContext&) override { m_count += KKE_HOT_STEP; }
    uint64_t stateHash() const override { return uint64_t(m_count) * 1000u + uint64_t(KKE_HOT_STEP); }
    void shutdown() override { ++m_shutdowns; }
    nlohmann::json hotSave() const override { return { { "count", m_count } }; }
    void hotLoad(const nlohmann::json& state) override { m_count = state.value("count", 0); }

private:
    int m_count = 0;
    int m_shutdowns = 0;
};

} // namespace

KKE_HOT_MODULE(HotCounter)
