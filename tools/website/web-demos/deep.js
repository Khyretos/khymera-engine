// Does each web demo survive being played?  node deep.js ID...  (SMOKE=deep smoke.sh ID...)
// Past the start: through menus and lobbies with Enter, then walking, the usual action keys, shooting, other scenes and
// the pause menu, in Firefox. One JSON line per demo (dead: the first page error and the step it came at) and a
// picture near the end. It looks for crashes, not for whether the game is any good.
const fs = require("fs");
const pw = require(process.env.PWCORE);
const find = (prefix, tail) => `/ms-playwright/${fs.readdirSync("/ms-playwright").find((n) => n.startsWith(prefix + "-"))}/${tail}`;

// A lobby's Start is its last row (down stops there); in a menu the second Enter picks the first "which game?" row.
const STEPS = ["key:Enter", "wait:3", "key:Enter", "wait:3", "many:ArrowDown:20", "key:Enter", "wait:10", "click", "hold:KeyW:3", "hold:KeyA:2", "key:Space",
  "key:KeyE", "key:KeyF", "click", "key:KeyR", "key:KeyQ", "key:Digit2", "wait:5", "shot", "key:Tab", "wait:3", "key:Digit1",
  "key:KeyC", "key:KeyV", "key:KeyG", "click", "hold:KeyS:2", "hold:KeyD:2", "key:Escape", "wait:2", "key:Escape", "wait:2",
  "key:Enter", "wait:8"];

(async () => {
  const browser = await pw.firefox.launch({ executablePath: find("firefox", "firefox/firefox"), headless: !process.env.DISPLAY,
    firefoxUserPrefs: { "webgl.force-enabled": true } });
  fs.mkdirSync("/out/deep", { recursive: true });
  for (const id of process.argv.slice(2)) {
    const context = await browser.newContext({ viewport: { width: 960, height: 540 } });
    const page = await context.newPage();
    const lines = [], dead = [];
    page.on("console", (m) => lines.push(m.text()));
    page.on("pageerror", (e) => dead.push("pageerror " + String(e.message).slice(0, 300)));
    page.on("crash", () => dead.push("page crashed"));
    let state = "loading", step = "load", done = 0, freeze;
    const frozen = new Promise((_, reject) => { freeze = setTimeout(() => reject(new Error("the page stopped answering (frozen)")), 600000); });
    try {
      await Promise.race([frozen, (async () => {
        await page.goto(`http://localhost:8080/play/game/all/${id}/index.html`);
        const t0 = Date.now();
        while (Date.now() - t0 < 120000 && !dead.length) {
          state = await page.evaluate(() => {
            const o = document.getElementById("overlay"), err = (document.getElementById("error") || {}).textContent;
            if (err) return "error: " + err;
            return o && o.classList.contains("hidden") ? "running" : "loading";
          });
          if (state !== "loading") break;
          await page.waitForTimeout(500);
        }
        if (state !== "running") return;
        await page.waitForTimeout(15000);
        for (step of STEPS) {
          if (dead.length) break;
          const [what, a, b] = step.split(":");
          if (what === "wait") await page.waitForTimeout(+a * 1000);
          else if (what === "key") { await page.keyboard.down(a); await page.waitForTimeout(250); await page.keyboard.up(a); await page.waitForTimeout(700); }
          else if (what === "many") { for (let i = 0; i < +b; i++) { await page.keyboard.press(a, { delay: 80 }); await page.waitForTimeout(150); } }
          else if (what === "hold") { await page.keyboard.down(a); await page.waitForTimeout(+b * 1000); await page.keyboard.up(a); }
          else if (what === "click") { await page.mouse.move(480, 320); await page.mouse.down(); await page.waitForTimeout(300); await page.mouse.up(); await page.waitForTimeout(700); }
          else await page.screenshot({ path: `/out/deep/${id}.png`, timeout: 90000 }).catch(() => lines.push("no picture (too slow)"));
          done++;
        }
        const err = await page.evaluate(() => (document.getElementById("error") || {}).textContent);
        if (err) state = "error: " + err;
      })()]);
    } catch (e) {
      state = "test failed: " + e.message.split("\n")[0];
    }
    clearTimeout(freeze);
    const bad = lines.filter((l) => /\[(error|critical)\]|abort|RuntimeError|out of memory/i.test(l));
    console.log(JSON.stringify({ id, state: state.slice(0, 200), steps: `${done}/${STEPS.length}`, step: dead.length ? step : "",
      dead: dead.slice(0, 2), errors: [...new Set(bad)].slice(0, 5).map((l) => l.slice(0, 260)) }));
    fs.writeFileSync(`/out/deep/${id}.console.txt`, lines.join("\n"));
    await context.close().catch(() => {});
  }
  await browser.close();
})();
