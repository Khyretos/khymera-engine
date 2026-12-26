---
id: network/websocket-cross-play
title: Browser players in the same game over WebSocket
area: network
kind: technique
status: merged
date: 2026-11-02
tasks: [F59]
tags: [websocket, cross play, web, network]
what: A second transport (WebSocket) for browser players, same protocol.
why: Web and desktop players play together.
how: See the body.
source: thread lesson file lessons/websocket-cross-play.md
---

## The lesson as written by its thread

### 1. Why a second transport, not a second protocol
- Browsers have no UDP. ENet stays for PCs and phones; browsers get WebSocket. The game code above `ITransport` (NetServer, NetClient, SecureTransport, rollback) does not change at all.
- A host listens on both at once through `MultiTransport`: ENet on UDP 27960, WebSocket on TCP 27960. It maps each member's peer ids to one shared id space, so the game sees one list of players.
- Member 0 is the primary. If it can't open, hosting fails. If a later member can't open (the TCP port is taken), hosting still works and `warnings()` says why browsers can't join.

### 2. WebSocket in about 300 lines (RFC 6455)
- Handshake: `Sec-WebSocket-Accept = base64(sha1(key + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11"))`. Test it with the RFC's own example: `dGhlIHNhbXBsZSBub25jZQ==` gives `s3pPLMBiTxaQ9kYGzzhZRbK+xOo=`.
- Frames: 7-bit length, or 126 plus 16 bits, or 127 plus 64 bits. Clients mask what they send and servers never do. Reject a frame that breaks either rule.
- Control frames (ping, pong, close) are at most 125 bytes, never fragmented, and may arrive between the fragments of a message.
- Feed the reader bytes in any slices: one byte at a time, and cut inside the header. A TCP read can end anywhere.
- SHA-1 is only for the handshake: write it from FIPS 180-4, and test the 448-bit vector, because there the padding spills into a second block.

### 3. Making TCP behave like a game link
- One binary message per game message, and its first byte is the channel.
- TCP delivers "unreliable" messages too. When more than 64 KB is queued for a peer, drop unreliable sends, as UDP would lose them. Then a snapshot never waits behind old ones.
- Set `TCP_NODELAY`, and use `MSG_NOSIGNAL` (`SO_NOSIGPIPE` on macOS), or a closed peer kills the process with SIGPIPE.
- Ping every second with the send time in the payload, and take the round trip from the pong. After 10 s of silence the peer is gone.

### 4. The web build
- Use the browser's own WebSocket (`emscripten/websocket.h`), not Emscripten's POSIX socket emulation. Callbacks queue events under a mutex, and `poll()` hands them out.
- A page served over https may only open `wss://`. Pick the scheme from `location.protocol`.
- Keep `KHY_ENABLE_NET=1` on the web, and add `KHY_NET_UDP=0`. Guard only the call sites of ENet and the directory, and the members that own them (`std::unique_ptr<EnetTransport>` needs the destructor, so it is a link error).
- A macro used in a public header (`#if KHY_NET_UDP` in NetModule.h) must be defined in every configuration. Otherwise the class layout differs between files.

### 5. Testing it for real
- Real sockets on 127.0.0.1 in unit tests: both channels, round trip, hang up, a full host, nobody listening, a plain HTTP request (426), and `X-Forwarded-For` from a local proxy.
- A real Chromium with Playwright: a page on `about:blank` fails with `ERR_BLOCKED_BY_LOCAL_NETWORK_ACCESS_CHECKS`, because Chrome's Local Network Access blocks a public page from reaching loopback. Serve the page from `http://127.0.0.1` instead. Players on itch.io who join a LAN host get a permission prompt.
- To test end to end, compile the engine's client to WebAssembly (`tools/web_net_probe`). It joins a desktop `khy_server` and POSTs its result back to the script that serves it. That is simpler than driving the page.

Tested: `khy_tests --gtest_filter='WebSocket*'` passes 13 of 13, five times in a row. Chromium's handshake with khy_server works and agrees on the `khy1` subprotocol.

### 6. Findings worth remembering
- A browser can't measure round-trip time: the WebSocket API has no ping, and pongs are answered by the browser itself. Report rtt 0 in the web build, don't fake it.
- Check every platform branch of "secure random": the web build fell through to "no source", so the encryption handshake failed the moment the socket opened. `getentropy` (256 bytes per call at most) maps to `crypto.getRandomValues` under Emscripten.
- `pkill -f <pattern>` can match your own shell's command line. Run test servers as background tasks and stop them by id.

From the thread lesson file lessons/websocket-cross-play.md.
