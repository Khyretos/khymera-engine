// Does each web demo start and keep running?  node smoke.js ID...  (Playwright container, localhost:8080).
// One line of JSON per demo, and a screenshot of it after a while of running.
const fs = require("fs");
const pw = require(process.env.PWCORE);
const find = (prefix, tail) => `/ms-playwright/${fs.readdirSync("/ms-playwright").find((n) => n.startsWith(prefix + "-"))}/${tail}`;

(async () => {
  const browser = await pw.firefox.launch({ executablePath: find("firefox", "firefox/firefox"), headless: !process.env.DISPLAY,
    firefoxUserPrefs: { "webgl.force-enabled": true } });
  fs.mkdirSync("/out/smoke", { recursive: true });
  for (const id of process.argv.slice(2)) {
    const context = await browser.newContext({ viewport: { width: 960, height: 540 } });
    const page = await context.newPage();
    const lines = [], dead = [];
    page.on("console", (m) => lines.push(m.text()));
    page.on("pageerror", (e) => dead.push("pageerror " + e.message));
    page.on("crash", () => dead.push("page crashed"));
    // A busy machine draws slowly in software: a picture that takes too long is missed, not a failed demo.
    const shot = (name) => page.screenshot({ path: `/out/smoke/${id}${name}.png`, timeout: 90000 }).catch(() => lines.push("no picture (too slow): " + name));
    const t0 = Date.now();
    let state = "loading";
    // A demo that freezes the page would block every question to it: give up on it after four minutes.
    let freeze;
    const frozen = new Promise((_, reject) => { freeze = setTimeout(() => reject(new Error("the page stopped answering (frozen)")), 480000); });
    try {
      await Promise.race([frozen, (async () => {
      await page.goto(`http://localhost:8080/play/game/all/${id}/index.html`);
      while (Date.now() - t0 < 120000) {
        state = await page.evaluate(() => {
          const o = document.getElementById("overlay"), err = (document.getElementById("error") || {}).textContent;
          if (err) return "error: " + err;
          return o && o.classList.contains("hidden") ? "running" : "loading: " + (document.getElementById("status") || {}).textContent;
        });
        if (!state.startsWith("loading") || dead.length) break;
        await page.waitForTimeout(500);
      }
      const started = Date.now() - t0;
      if (state === "running") {
        await page.waitForTimeout(25000);
        const s = await page.evaluate(() => {
          const e = (document.getElementById("error") || {}).textContent;
          return { error: e, frames: (Module.khyFrames && Module.khyFrames.work.length) || 0 };
        });
        if (s.error) state = "error: " + s.error;
        await shot("");
        await page.mouse.click(480, 400);
        await page.keyboard.down("Enter"); await page.waitForTimeout(400); await page.keyboard.up("Enter");
        await page.waitForTimeout(15000);
        await shot("-play");
        const bad = lines.filter((l) => /\[(error|critical)\]|abort|exception|RuntimeError|out of memory/i.test(l));
        const missing = lines.filter((l) => /\[warning\].*(not found|missing|can't read|cannot)/i.test(l));
        const leftOut = (lines.find((l) => l.includes("GL tier: left out")) || "").replace(/.*left out /, "");
        console.log(JSON.stringify({ id, leftOut, state: state.slice(0, 200), startedMs: started, frames: s.frames, dead: dead.slice(0, 2),
          errors: [...new Set(bad)].slice(0, 5).map((l) => l.slice(0, 260)), missing: missing.length, firstMissing: (missing[0] || "").slice(0, 220) }));
      } else {
        await shot("");
        console.log(JSON.stringify({ id, state: state.slice(0, 200), startedMs: started, frames: 0, dead: dead.slice(0, 2),
          errors: lines.filter((l) => /error|abort/i.test(l)).slice(0, 5).map((l) => l.slice(0, 260)) }));
      }
      })()]);
    } catch (e) {
      console.log(JSON.stringify({ id, state: "test failed: " + e.message.split("\n")[0], dead }));
    }
    clearTimeout(freeze);
    fs.writeFileSync(`/out/smoke/${id}.console.txt`, lines.join("\n"));
    await context.close().catch(() => {});
  }
  await browser.close();
})();
