// look.js ID STEPS: starts one demo in Firefox and follows STEPS (a comma list: wait:SECONDS, key:NAME, hold:NAME:SECONDS,
// shot:NAME, click:X:Y). Prints the page errors and the engine lines matching $GREP. BROWSER=chromium: not Firefox.
const fs = require("fs");
const pw = require(process.env.PWCORE);
const find = (prefix, tail) => `/ms-playwright/${fs.readdirSync("/ms-playwright").find((n) => n.startsWith(prefix + "-"))}/${tail}`;
(async () => {
  const [id, steps] = process.argv.slice(2);
  const browser = process.env.BROWSER === "chromium"
    ? await pw.chromium.launch({ executablePath: find("chromium", "chrome-linux64/chrome"), headless: !process.env.DISPLAY,
        args: ["--use-angle=swiftshader", "--enable-unsafe-swiftshader", "--ignore-gpu-blocklist", "--no-sandbox"] })
    : await pw.firefox.launch({ executablePath: find("firefox", "firefox/firefox"), headless: !process.env.DISPLAY, firefoxUserPrefs: { "webgl.force-enabled": true } });
  const page = await (await browser.newContext({ viewport: { width: 960, height: 540 } })).newPage();
  const lines = [], t0 = Date.now(), dead = [];
  page.on("console", (m) => lines.push(`+${((Date.now() - t0) / 1000).toFixed(0)}s ${m.text()}`));
  page.on("pageerror", (e) => dead.push(String(e.message).slice(0, 200)));
  await page.goto(`http://localhost:8080/play/game/all/${id}/index.html${process.env.QUERY || ""}`);
  for (const step of steps.split(",")) {
    const [what, a, b] = step.split(":");
    if (what === "wait") await page.waitForTimeout(+a * 1000);
    else if (what === "key") { await page.keyboard.down(a); await page.waitForTimeout(250); await page.keyboard.up(a); await page.waitForTimeout(500); }
    else if (what === "hold") { await page.keyboard.down(a); await page.waitForTimeout(+b * 1000); await page.keyboard.up(a); }
    else if (what === "click") { await page.mouse.click(+a, +b); await page.waitForTimeout(500); }
    else if (what === "shot") await Promise.race([page.screenshot({ path: `/out/${id}-${a}.png` }), page.waitForTimeout(60000)]);
    if (dead.length) break;
  }
  console.log(dead.length ? `DEAD ${dead[0]}` : "alive");
  fs.writeFileSync(`/out/${id}-look.console.txt`, lines.join("\n"));
  const grep = new RegExp(process.env.GREP || "warn|error", "i");
  console.log(lines.filter((l) => grep.test(l) && !/rmlui|No sound|microtask|motion sensor/.test(l)).slice(-25).map((l) => l.slice(0, 260)).join("\n"));
  await browser.close();
})();
