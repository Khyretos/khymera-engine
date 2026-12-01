// pads.js URL_OF_THE_SITE_ROOT ID [PAD...]: controllers and keys as browsers deliver them (docs/INPUT.md "Controllers
// in a browser"). Each emulated pad appears after the game has started, as a real one does after its first button
// press, is played button by button, and the engine's input log (?KHY_INPUT_LOG=1) must name what it saw. Then the
// demo's page: its Play button, a key without clicking the game, a pad with the focus beside the game. One JSON line
// per case; screenshots in /out/pads/. BROWSER=chromium or firefox (default).
const fs = require("fs");
const pw = require(process.env.PWCORE);
const find = (prefix, tail) => `/ms-playwright/${fs.readdirSync("/ms-playwright").find((n) => n.startsWith(prefix + "-"))}/${tail}`;
const chromium = process.env.BROWSER === "chromium";
const WINDOWS = "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/141.0 Safari/537.36";

// A standard pad's buttons by index (the Gamepad API's order), then what each must come out as.
const STANDARD = [["button", 0, "button a"], ["button", 1, "button b"], ["button", 2, "button x"], ["button", 3, "button y"],
  ["button", 4, "button leftshoulder"], ["button", 5, "button rightshoulder"], ["button", 6, "axis lefttrigger"],
  ["button", 7, "axis righttrigger"], ["button", 8, "button back"], ["button", 9, "button start"], ["button", 10, "button leftstick"],
  ["button", 11, "button rightstick"], ["button", 12, "button dpup"], ["button", 13, "button dpdown"], ["button", 14, "button dpleft"],
  ["button", 15, "button dpright"], ["button", 16, "button guide"], ["axis", 0, "axis leftx"], ["axis", 1, "axis lefty"],
  ["axis", 2, "axis rightx"], ["axis", 3, "axis righty"]];
const ANDROID_ORDER = [["button", 0, "button a"], ["button", 1, "button b"], ["button", 3, "button x"], ["button", 4, "button y"],
  ["button", 6, "button leftshoulder"], ["button", 7, "button rightshoulder"], ["button", 8, "axis lefttrigger"],
  ["button", 9, "axis righttrigger"], ["button", 10, "button back"], ["button", 11, "button start"], ["button", 13, "button leftstick"],
  ["button", 14, "button rightstick"], ["axis", 0, "axis leftx"], ["axis", 1, "axis lefty"], ["axis", 2, "axis rightx"]];
// Windows browsers give a raw pad's d-pad as axis 9: -1 up, then clockwise in sevenths; resting outside -1..1.
const HAT_AXIS = [["axis", 9, "button dpup", -1], ["axis", 9, "button dpright", -3 / 7], ["axis", 9, "button dpdown", 1 / 7], ["axis", 9, "button dpleft", 5 / 7]];

const PADS = {
  "xbox": { id: chromium ? "Xbox 360 Controller (XInput STANDARD GAMEPAD)" : "xinput", mapping: "standard", buttons: 17, axes: 4, play: STANDARD },
  "playstation": { id: chromium ? "DualSense Wireless Controller (STANDARD GAMEPAD Vendor: 054c Product: 0ce6)" : "054c-0ce6-DualSense Wireless Controller",
    mapping: "standard", buttons: 18, axes: 4, play: STANDARD },
  "8bitdo-xinput": { id: chromium ? "8BitDo Ultimate Controller (STANDARD GAMEPAD Vendor: 045e Product: 028e)" : "045e-028e-8BitDo Ultimate Controller",
    mapping: "standard", buttons: 17, axes: 4, play: STANDARD },
  "8bitdo-dinput-windows": { id: chromium ? "8Bitdo SN30 Pro (Vendor: 2dc8 Product: 6001)" : "2dc8-6001-8Bitdo SN30 Pro", mapping: "", buttons: 16, axes: 10,
    rest: { 9: 23 / 7 }, userAgent: WINDOWS, play: [...ANDROID_ORDER, ["axis", 5, "axis righty"], ...HAT_AXIS] },
  "8bitdo-dinput-linux": { id: chromium ? "8Bitdo SN30 Pro (Vendor: 2dc8 Product: 6001)" : "2dc8-6001-8Bitdo SN30 Pro", mapping: "", buttons: 15, axes: 8,
    play: [...ANDROID_ORDER, ["axis", 3, "axis righty"], ["axis", 6, "button dpleft", -1], ["axis", 6, "button dpright", 1],
      ["axis", 7, "button dpup", -1], ["axis", 7, "button dpdown", 1]] },
  "playstation-raw-windows": { id: chromium ? "Wireless Controller (Vendor: 054c Product: 09cc)" : "054c-09cc-Wireless Controller", mapping: "",
    buttons: 14, axes: 10, rest: { 9: 23 / 7 }, userAgent: WINDOWS,
    play: [["button", 0, "button x"], ["button", 1, "button a"], ["button", 2, "button b"], ["button", 3, "button y"], ["button", 9, "button start"],
      ["button", 13, "button touchpad"], ["axis", 2, "axis rightx"], ["axis", 5, "axis righty"], ...HAT_AXIS] },
};

// In the page, before anything else: navigator.getGamepads answers with the pad the test holds.
function fake() {
  const pads = [null, null, null, null];
  navigator.getGamepads = () => pads.slice();
  const send = (type, pad) => { const e = new Event(type); Object.defineProperty(e, "gamepad", { value: pad }); window.dispatchEvent(e); };
  const button = (v) => ({ pressed: v > 0.5, touched: v > 0, value: v });
  window.khyFake = {
    connect(d) {
      const pad = { id: d.id, index: 0, connected: true, mapping: d.mapping, timestamp: performance.now(), vibrationActuator: null,
        axes: Array.from({ length: d.axes }, (_, i) => (d.rest && d.rest[i] !== undefined ? d.rest[i] : 0)),
        buttons: Array.from({ length: d.buttons }, () => button(0)) };
      pads[0] = pad;
      send("gamepadconnected", pad);
    },
    set(kind, i, v) {
      const pad = pads[0];
      if (kind === "button") pad.buttons[i] = button(v); else pad.axes[i] = v;
      pad.timestamp = performance.now();
    },
    disconnect() { const pad = pads[0]; pad.connected = false; send("gamepaddisconnected", pad); pads[0] = null; },
  };
}

const launch = () => chromium
  ? pw.chromium.launch({ executablePath: find("chromium", "chrome-linux64/chrome"), headless: !process.env.DISPLAY,
      args: ["--use-angle=swiftshader", "--enable-unsafe-swiftshader", "--ignore-gpu-blocklist", "--no-sandbox"] })
  : pw.firefox.launch({ executablePath: find("firefox", "firefox/firefox"), headless: !process.env.DISPLAY, firefoxUserPrefs: { "webgl.force-enabled": true } });

const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
async function until(lines, from, test, ms) {
  for (const end = Date.now() + ms; Date.now() < end; await sleep(100)) if (lines.slice(from).some(test)) return true;
  return false;
}

(async () => {
  const [root, id, ...wanted] = process.argv.slice(2);
  fs.mkdirSync("/out/pads", { recursive: true });
  const browser = await launch();
  const tag = chromium ? "chromium" : "firefox";
  const game = id === "template" ? "/play/game/index.html" : `/play/game/all/${id}/index.html`;
  let failed = 0;
  for (const [name, d] of Object.entries(PADS)) {
    if (wanted.length && !wanted.includes(name)) continue;
    const context = await browser.newContext({ viewport: { width: 960, height: 540 }, ...(d.userAgent ? { userAgent: d.userAgent } : {}) });
    await context.addInitScript(fake);
    const page = await context.newPage();
    const lines = [], dead = [];
    page.on("console", (m) => lines.push(m.text()));
    page.on("pageerror", (e) => dead.push(String(e.message).slice(0, 200)));
    await page.goto(`${root}${game}?KHY_INPUT_LOG=1`);
    const up = await until(lines, 0, (l) => /\]\[Input\]|Audio ready|GL tier/.test(l), 150000);
    await sleep(8000);
    let from = lines.length;
    await page.evaluate((d) => window.khyFake.connect(d), d);
    const seen = await until(lines, from, (l) => /\[Input\].*connected /.test(l) && !/disconnected/.test(l), 20000);
    const missing = [], got = [];
    if (seen) {
      await sleep(1500);
      for (const [kind, i, want, value = 1] of d.play) {
        from = lines.length;
        await page.evaluate(([kind, i, v]) => window.khyFake.set(kind, i, v), [kind, i, value]);
        const down = want.startsWith("button") ? `input: pad ${want} down` : `input: pad ${want} ${value < 0 ? -1 : 1}`;
        if (await until(lines, from, (l) => l.includes(down), 8000)) got.push(want);
        else missing.push(`${kind} ${i} -> ${want} (saw: ${lines.slice(from).filter((l) => l.includes("input:")).map((l) => l.split("input: ")[1]).join("; ") || "nothing"})`);
        if (want === "button a") await page.screenshot({ path: `/out/pads/${tag}-${name}.png`, timeout: 60000 }).catch(() => {});
        await page.evaluate(([kind, i, v]) => window.khyFake.set(kind, i, v), [kind, i, d.rest && kind === "axis" && d.rest[i] !== undefined ? d.rest[i] : 0]);
        await sleep(700);
      }
      from = lines.length;
      await page.evaluate(() => window.khyFake.disconnect());
      if (!(await until(lines, from, (l) => l.includes("disconnected "), 10000))) missing.push("unplugging not noticed");
    }
    const ok = up && seen && !missing.length && !dead.length;
    failed += ok ? 0 : 1;
    console.log(JSON.stringify({ case: name, browser: tag, ok, started: up, padSeen: seen, played: `${got.length}/${d.play.length}`, missing, dead }));
    fs.writeFileSync(`/out/pads/${tag}-${name}.console.txt`, lines.join("\n"));
    await context.close();
  }
  // The demo's own page, as a visitor uses it.
  if (!wanted.length || wanted.includes("page")) {
    const context = await browser.newContext({ viewport: { width: 1280, height: 800 } });
    await context.addInitScript(fake);
    const page = await context.newPage();
    const lines = [];
    page.on("console", (m) => lines.push(m.text()));
    const at = id === "template" ? "/play/" : `/demos/${id}/`;
    await page.goto(root + at);
    await page.evaluate(() => { const p = document.querySelector("[data-player]"); p.dataset.src += "?KHY_INPUT_LOG=1"; });
    await page.click("[data-start]");
    const up = await until(lines, 0, (l) => /\]\[Input\]|Audio ready|GL tier/.test(l), 150000);
    await sleep(8000);
    const result = { case: "demo page", browser: tag, started: up };
    let from = lines.length;
    await page.keyboard.down("KeyW"); await sleep(1200); await page.keyboard.up("KeyW");
    result.keyWithoutClickingTheGame = await until(lines, from, (l) => l.includes("input: key W down"), 8000);
    // The focus beside the game (a click on the page around it): the controller must go on working.
    await page.evaluate(() => { document.activeElement.blur(); window.focus(); document.body.tabIndex = -1; document.body.focus(); });
    const frame = page.frames().find((f) => f.url().includes("/play/game/"));
    from = lines.length;
    await frame.evaluate((d) => window.khyFake.connect(d), PADS.xbox);
    result.padSeen = await until(lines, from, (l) => /\[Input\].*connected /.test(l) && !/disconnected/.test(l), 20000);
    await sleep(1500);
    from = lines.length;
    await frame.evaluate(() => window.khyFake.set("button", 0, 1));
    result.padWithFocusBesideTheGame = await until(lines, from, (l) => l.includes("input: pad button a down"), 8000);
    await frame.evaluate(() => window.khyFake.set("button", 0, 0));
    await page.screenshot({ path: `/out/pads/${tag}-page.png`, timeout: 60000 }).catch(() => {});
    result.ok = up && result.keyWithoutClickingTheGame && result.padSeen && result.padWithFocusBesideTheGame;
    failed += result.ok ? 0 : 1;
    console.log(JSON.stringify(result));
    fs.writeFileSync(`/out/pads/${tag}-page.console.txt`, lines.join("\n"));
    await context.close();
  }
  await browser.close();
  process.exit(failed ? 1 : 0);
})();
