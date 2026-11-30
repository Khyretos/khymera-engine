// A browser has no UDP: there RollbackOnline refuses every way in and says why (docs/WEB.md "Online play").
// Matches on one machine (RollbackLink over a LoopbackNetwork) work as on a PC. The desktop's is RollbackOnline.cpp.
#include "khy/net/RollbackOnline.h"

#include "khy/net/SecureTransport.h"

#include <utility>

namespace khy::net {

namespace {
constexpr const char* kNoUdp = "online matches need the desktop version: a browser has no UDP";
}

RollbackOnline::RollbackOnline(RollbackGame game, const RollbackOnlineConfig& config) : m_game(std::move(game)), m_config(config) {}

RollbackOnline::~RollbackOnline() = default;

bool RollbackOnline::host(const std::string&, std::string* error) {
    m_status = kNoUdp;
    if (error) *error = kNoUdp;
    return false;
}

bool RollbackOnline::join(const std::string&, const std::string& name, bool, std::string* error) { return host(name, error); }

bool RollbackOnline::findMatch(const std::string& name, int, std::string* error) { return host(name, error); }

void RollbackOnline::update(double) {}

void RollbackOnline::leave() { m_status.clear(); }

std::string RollbackOnline::joinCode() const { return {}; }

uint16_t RollbackOnline::port() const { return 0; }

} // namespace khy::net
