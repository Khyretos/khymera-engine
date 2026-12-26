# khy/net/TransportRegistry.h

Transports by name, so a game or a plug-in picks the network library without touching the engine: NetModule::setTransport("enet") (the default), "websocket", or the name of one you registered. See docs/BACKENDS.md "Write a transport".

- `void registerTransport(const std::string& name, TransportFactory factory)`: Adds (or replaces) a transport. Call it before the network starts (a module's init is fine).
- `std::unique_ptr<ITransport> makeTransport(const std::string& name)`: A new transport of that name; null when no such transport is built in or registered.
- `std::vector<std::string> transportNames()`: The names that can be made, built-in ones first.
