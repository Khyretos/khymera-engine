---
id: platforms/web-export-asyncify-and-webgl
title: Putting a desktop engine in a browser (Emscripten, WebGL2)
area: platforms
kind: technique
status: merged
date: 2026-11-01
tasks: [P5]
tags: [web, emscripten, asyncify, webgl]
what: The starter game built for the browser with Asyncify and WebGL2.
why: One engine for desktop and web.
how: See the body.
source: thread lesson file lessons/web-export-asyncify-and-webgl.md
---

## The lesson as written by its thread

Tested 2026-11-01 on khymera-engine starter_game (commit fa792193), Emscripten 6.0.13, headless Chromium.

### 1. Keep the `while` loop: Asyncify only the frames on the stack

A browser draws only when your code returns. Instead of rewriting the main loop into a
callback, wait for the next frame inside the loop:

```cpp
EM_ASYNC_JS(void, wait_frame, (), { await new Promise(r => requestAnimationFrame(r)); });
bool Window::pollEvents(...) { wait_frame(); /* SDL_PollEvent as before */ }
```

Link with `-sASYNCIFY -sASYNCIFY_ONLY=@list.json`, where the list holds only the functions on the
stack at the wait: `["main", "khy::Application::run()", "khy::Window::pollEvents*"]`. The rest of
the program is not rewritten, so it runs at full speed. The link warns about any name in the list
that doesn't exist, which is useful.

The trap: with `-fexceptions`, calls inside a function whose locals have destructors go through
`invoke_*` JavaScript wrappers. `ASYNCIFY_IGNORE_INDIRECT` then breaks the chain. Use an ONLY list
(emcc adds `invoke_*` to the async imports by itself), not IGNORE_INDIRECT. WebAssembly's own
exceptions (`-fwasm-exceptions`) can't be used with Asyncify yet.

### 2. WebGL2 is GLES 3.0 with stricter rules

Two things desktop GL and GLES accept but WebGL refuses:

- **Feedback loops.** If a texture is attached to the framebuffer you draw into, and that texture
  is still bound on any unit a sampler in the program points at, the draw fails. This holds even
  when the shader never reads that sampler. Fix: track what each unit holds, and take the target's
  own texture off the units when a target begins.
- **A buffer's kind is fixed at its first bind.** A buffer first bound to COPY_WRITE or ARRAY can
  never become an index buffer. Make index buffers on GL_ELEMENT_ARRAY_BUFFER, with VAO 0 bound so
  the bind doesn't change a vertex array.

### 3. Threads need headers

`-pthread` means SharedArrayBuffer, which browsers give only with COOP `same-origin` plus COEP
`require-corp`. Use a local server that sends them, itch.io's SharedArrayBuffer box, or a small
service worker that adds them and reloads once.

### Check yourself

Why is a frame time from headless Chromium in a cloud container meaningless? (SwiftShader draws
WebGL on the CPU: about 575 ms a frame here. Measure on a real GPU, and time the game's own work
per frame, not only the interval between frames, which vsync caps.)

From the thread lesson file lessons/web-export-asyncify-and-webgl.md.
