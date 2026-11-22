#include "kke/net/TransportRegistry.h"

#include <map>
#include <mutex>
#include <utility>

#if KKE_ENABLE_NET
#include "kke/net/WebSocketTransport.h"
#endif
#if KKE_NET_UDP
#include "kke/net/EnetTransport.h"
#endif

namespace kke::net {

namespace {

struct Registry {
    std::mutex lock;
    std::vector<std::string> order;
    std::map<std::string, TransportFactory> factories;

    void add(const std::string& name, TransportFactory f) {
        if (!factories.count(name)) order.push_back(name);
        factories[name] = std::move(f);
    }
    Registry() {
#if KKE_NET_UDP
        add("enet", [] { return std::unique_ptr<ITransport>(std::make_unique<EnetTransport>()); });
#endif
#if KKE_ENABLE_NET
        add("websocket", [] { return std::unique_ptr<ITransport>(std::make_unique<WebSocketTransport>()); });
#endif
    }
};

Registry& registry() {
    static Registry r;
    return r;
}

} // namespace

void registerTransport(const std::string& name, TransportFactory factory) {
    Registry& r = registry();
    std::scoped_lock guard(r.lock);
    r.add(name, std::move(factory));
}

std::unique_ptr<ITransport> makeTransport(const std::string& name) {
    Registry& r = registry();
    TransportFactory f;
    {
        std::scoped_lock guard(r.lock);
        const auto it = r.factories.find(name);
        if (it == r.factories.end()) return nullptr;
        f = it->second;
    }
    return f();
}

std::vector<std::string> transportNames() {
    Registry& r = registry();
    std::scoped_lock guard(r.lock);
    return r.order;
}

} // namespace kke::net
