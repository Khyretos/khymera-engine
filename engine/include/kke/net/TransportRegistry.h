#pragma once

// Transports by name, so a game or a plug-in picks the network library without touching the engine: NetModule::setTransport("enet")
// (the default), "websocket", or the name of one you registered. See docs/BACKENDS.md "Write a transport".

#include "kke/net/Transport.h"

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace kke::net {

using TransportFactory = std::function<std::unique_ptr<ITransport>()>;

// Adds (or replaces) a transport. Call it before the network starts (a module's init is fine).
void registerTransport(const std::string& name, TransportFactory factory);
// A new transport of that name; null when no such transport is built in or registered.
std::unique_ptr<ITransport> makeTransport(const std::string& name);
// The names that can be made, built-in ones first.
std::vector<std::string> transportNames();

} // namespace kke::net
