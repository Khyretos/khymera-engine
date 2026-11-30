// Does each web demo start on a phone and take a finger?  node phone.js ID...  (Playwright container, localhost:8080).
// Chromium as a Pixel 7 held sideways (touch, a phone's user agent; software graphics, so no word on speed or on a real
// phone's memory). One line of JSON per demo; screenshots of the start, after a tap on Play and after a thumb drag.
// PLAY_TAP="x,y": where Play is, as shares of the screen (default the main menu's first entry; two places below
// it are tried too).
const fs = require("fs");
const pw = require(process.env.PWCORE);
const find = (prefix, tail) => `/ms-playwright/${fs.readdirSync("/ms-playwright").find((n) => n.startsWith(prefix + "-"))}/${tail}`;

(async () => {
  const browser = await pw.chromium.launch({ executablePath: find("chromium", "chrome-linux64/chrome"),
    args: ["--use-angle=swiftshader", "--enable-unsafe-swiftshader", "--ignore-gpu-blocklist", "--no-sandbox"] });
  fs.mkdirSync("/out/phone", { recursive: true });
  const [tx, ty] = (process.env.PLAY_TAP || "0.12,0.32").split(",").map(Number);
  for (const id of process.argv.slice(2)) {
    const context = await browser.newContext({ ...pw.devices["Pixel 7 landscape"], deviceScaleFactor: 1 });
    const page = await context.newPage();
    const lines = [], dead = [];
    let menuLeft = null;   // a demo with a main menu: did a finger get past it?
    page.on("console", (m) => lines.push(m.text()));
    page.on("pageerror", (e) => dead.push("pageerror " + e.message.slice(0, 200)));
    page.on("crash", () => dead.push("page crashed"));
    const size = page.viewportSize();
    const t0 = Date.now();
    let state = "loading", freeze;
    const frozen = new Promise((_, reject) => { freeze = setTimeout(() => reject(new Error("the page stopped answering (frozen)")), 600000); });
    // A busy machine draws slowly in software: a picture that takes too long is missed, not a failed demo.
    const shot = (name) => page.screenshot({ path: `/out/phone/${id}${name}.png`, timeout: 90000 }).catch(() => lines.push("no picture (too slow): " + name));
    const frames = () => page.evaluate(() => (window.Module && Module.khyFrames && Module.khyFrames.work.length) || 0);
    try {
      await Promise.race([frozen, (async () => {
        await page.goto(`http://localhost:8080/play/game/all/${id}/index.html`);
        while (Date.now() - t0 < 150000) {
          state = await page.evaluate(() => {
            const o = document.getElementById("overlay"), err = (document.getElementById("error") || {}).textContent;
            if (err) return "error: " + err;
            return o && o.classList.contains("hidden") ? "running" : "loading: " + (document.getElementById("status") || {}).textContent;
          });
          if (!state.startsWith("loading") || dead.length) break;
          await page.waitForTimeout(500);
        }
        const startedMs = Date.now() - t0;
        let ran = 0;
        if (state === "running" && !dead.length) {
          await page.waitForTimeout(20000);
          await shot("");
          // A longer title puts Play lower: tap downwards until the menu is gone.
          const menu = () => lines.some((l) => l.includes("menu shown")), played = () => lines.some((l) => l.includes("menu hidden"));
          // Twice at the first place: some games ask "which game?" after Play.
          for (const y of [ty, ty, ty + 0.03, ty + 0.09]) {
            await page.touchscreen.tap(size.width * tx, size.height * y);
            await page.waitForTimeout(4000);
            if (!menu() || played()) break;
          }
          if (menu()) menuLeft = played();
          // No main menu: a local-play lobby waits for a tap on the first player's card, bottom left.
          else await page.touchscreen.tap(size.width * 0.14, size.height * 0.86);
          await page.waitForTimeout(15000);
          await shot("-play");
          // A thumb pushed up on the left of the screen and held, as on a stick.
          const cdp = await context.newCDPSession(page);
          const at = (x, y) => [{ x: size.width * x, y: size.height * y }];
          await cdp.send("Input.dispatchTouchEvent", { type: "touchStart", touchPoints: at(0.14, 0.72) });
          for (let i = 1; i <= 5; i++) await cdp.send("Input.dispatchTouchEvent", { type: "touchMove", touchPoints: at(0.14, 0.72 - 0.03 * i) });
          await page.waitForTimeout(5000);
          await shot("-stick");
          await cdp.send("Input.dispatchTouchEvent", { type: "touchEnd", touchPoints: [] });
          const err = await page.evaluate(() => (document.getElementById("error") || {}).textContent);
          if (err) state = "error: " + err;
          ran = await frames();
        } else await shot("");
        const bad = lines.filter((l) => /\[(error|critical)\]|abort|RuntimeError|out of memory/i.test(l));
        const touch = (lines.find((l) => l.includes("touch controls:")) || "").replace(/.*touch controls: /, "");
        const leftOut = (lines.find((l) => l.includes("GL tier: left out")) || "").replace(/.*left out /, "");
        console.log(JSON.stringify({ id, state: state.slice(0, 200), startedMs, frames: ran, leftOut, touch: touch.slice(0, 200),
          menuLeft, dead: dead.slice(0, 2), errors: [...new Set(bad)].slice(0, 5).map((l) => l.slice(0, 260)) }));
      })()]);
    } catch (e) {
      console.log(JSON.stringify({ id, state: "test failed: " + e.message.split("\n")[0], dead }));
    }
    clearTimeout(freeze);
    fs.writeFileSync(`/out/phone/${id}.console.txt`, lines.join("\n"));
    await context.close().catch(() => {});
  }
  await browser.close();
})();
