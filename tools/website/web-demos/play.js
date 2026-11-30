// Every Play button as a visitor presses it, in Chromium and Firefox, fresh each time: open the page, click Play, wait
// for the game inside the frame, and collect every CSP refusal and error. Then another site tries to frame a game.
// node play.js BASE (the preview's address or https://engine.example.org)
const fs = require("fs");
const http = require("http");
const pw = require(process.env.PWCORE);
const find = (prefix, tail) => `/ms-playwright/${fs.readdirSync("/ms-playwright").find((n) => n.startsWith(prefix + "-"))}/${tail}`;
const kinds = {
  chromium: () => pw.chromium.launch({ executablePath: find("chromium", "chrome-linux64/chrome"),
    args: ["--use-angle=swiftshader", "--enable-unsafe-swiftshader", "--ignore-gpu-blocklist", "--no-sandbox"] }),
  firefox: () => pw.firefox.launch({ executablePath: find("firefox", "firefox/firefox"), headless: !process.env.DISPLAY,
    firefoxUserPrefs: { "webgl.force-enabled": true } }),
};
// PAGES="/demos/a/,/demos/b/": those pages instead.
const PAGES = process.env.PAGES ? process.env.PAGES.split(",") : ["/play/", "/demos/template/", "/demos/physics-demo/", "/demos/ragdoll-demo/"];
// A refusal or a violation as the browsers word them; Firefox's note that it ignores X-Frame-Options because
// frame-ancestors says the same is not one.
const blocked = /refused to (frame|load|display|connect|execute)|violates the following|blocked the loading|content-security-policy.*blocked|cross-origin-embedder-policy.*block|net::ERR_BLOCKED/i;

(async () => {
  const base = process.argv[2];
  let failures = 0;
  const wanted = process.argv.slice(3).length ? process.argv.slice(3) : Object.keys(kinds);
  for (const name of wanted) {
    const browser = await kinds[name]();
    for (const path of PAGES) {
      const context = await browser.newContext({ viewport: { width: 1000, height: 700 } });
      const page = await context.newPage();
      const lines = [], csp = [];
      page.on("console", (m) => { lines.push(m.text()); if (blocked.test(m.text()) && !/permissions.policy|devicemotion|motion sensor/i.test(m.text())) csp.push(m.text()); });
      page.on("pageerror", (e) => csp.push("pageerror " + e.message));
      const packs = [];
      page.on("response", (r) => { if (r.url().includes("/p/") && r.url().endsWith(".bin")) packs.push(r.status()); });
      await page.addInitScript(() => document.addEventListener("securitypolicyviolation", (e) => console.error("CSP violates the following " + e.violatedDirective + " " + e.blockedURI)));
      const t0 = Date.now();
      let state = "loading", isolated = false;
      try {
        await page.goto(base + path, { waitUntil: "load" });
        await page.click("[data-start]");
        while (Date.now() - t0 < 150000) {
          const frame = page.frames().find((f) => f.url().includes("/play/game/"));
          if (frame) {
            const s = await frame.evaluate(() => {
              const o = document.getElementById("overlay"), e = (document.getElementById("error") || {}).textContent;
              return { state: e ? "error: " + e : (o && o.classList.contains("hidden") ? "running" : "loading"), isolated: crossOriginIsolated };
            }).catch((e) => ({ state: "frame not answering: " + e.message.split("\n")[0], isolated: false }));
            state = s.state; isolated = s.isolated;
            if (state === "running" || state.startsWith("error")) break;
          }
          if (csp.length) break;
          await page.waitForTimeout(500);
        }
        if (state === "running") await page.waitForTimeout(8000);
        await page.click("[data-close]").catch(() => {}); // the controls card away, so the picture shows the game
        await page.waitForTimeout(1500);
        // A busy machine draws slowly in software: a picture that takes too long is missed, not a failed page.
        await page.screenshot({ path: `/out/play-${name}${path.replace(/\//g, "-")}.png`, timeout: 90000 }).catch(() => console.log(`     no picture (too slow): ${path}`));
      } catch (e) { state = "failed: " + e.message.split("\n")[0]; }
      const ok = state === "running" && isolated && !csp.length && packs.length > 0 && packs.every((s) => s === 200);
      failures += ok ? 0 : 1;
      console.log(`${ok ? "OK  " : "FAIL"} ${name} ${path} ${state} isolated=${isolated} packs=${packs.join(",")} seconds=${Math.round((Date.now() - t0) / 1000)}`);
      for (const c of [...new Set(csp)].slice(0, 4)) console.log("     " + c.slice(0, 240));
      await context.close();
    }
    // Another site (another origin) frames a game: the browser must refuse it.
    const server = http.createServer((q, a) => { a.writeHead(200, { "Content-Type": "text/html" }); a.end(`<iframe id="f" src="${base}/play/game/all/physics-demo/index.html"></iframe>`); });
    await new Promise((r) => server.listen(9099, "localhost", r));
    const context = await browser.newContext();
    const page = await context.newPage();
    const said = [];
    page.on("console", (m) => said.push(m.text()));
    await page.goto("http://localhost:9099/");
    await page.waitForTimeout(6000);
    const frame = page.frames().find((f) => f !== page.mainFrame());
    // A refused frame may not answer at all: that counts as not shown.
    const shown = frame ? await Promise.race([frame.evaluate(() => !!document.getElementById("canvas")).catch(() => false),
      new Promise((r) => setTimeout(() => r(false), 10000))]) : false;
    failures += shown ? 1 : 0;
    console.log(`${shown ? "FAIL" : "OK  "} ${name} another site framing a game: ${shown ? "it was shown" : "refused"}`);
    for (const s of said.filter((t) => /frame|policy|refused|blocked/i.test(t)).slice(0, 2)) console.log("     " + s.slice(0, 200));
    server.closeAllConnections();
    server.close();
    await Promise.race([browser.close(), new Promise((r) => setTimeout(r, 15000))]);
  }
  console.log(`failures: ${failures}`);
  process.exit(failures ? 1 : 0);
})();
