// Starts one demo in Firefox and prints the first page error's call stack and the last engine lines.  node crash.js ID
const fs = require("fs");
const pw = require(process.env.PWCORE);
const find = (prefix, tail) => `/ms-playwright/${fs.readdirSync("/ms-playwright").find((n) => n.startsWith(prefix + "-"))}/${tail}`;
(async () => {
  const id = process.argv[2];
  const browser = await pw.firefox.launch({ executablePath: find("firefox", "firefox/firefox"), headless: !process.env.DISPLAY, firefoxUserPrefs: { "webgl.force-enabled": true } });
  const page = await (await browser.newContext({ viewport: { width: 960, height: 540 } })).newPage();
  const lines = [];
  let died = null;
  const errors = [];
  page.on("console", (m) => lines.push(m.text()));
  page.on("pageerror", (e) => { died = died || e; errors.push(String(e.message).replace(/@http[^>]*> /g, "@ ").slice(0, 3000)); });
  await page.goto(`http://localhost:8080/play/game/all/${id}/index.html`);
  for (let i = 0; i < 240 && !died; i++) {
    await page.waitForTimeout(500);
    if (i === 30 || i === 60) { await page.keyboard.down("Enter"); await page.waitForTimeout(300); await page.keyboard.up("Enter").catch(() => {}); }
  }
  console.log(died ? `DIED ${died.message}\n${(died.stack || "").split("\n").slice(0, 25).map((l) => l.replace(/@http[^>]*>[^:]*:/, " ").slice(0, 200)).join("\n")}` : "no page error in two minutes");
  console.log(lines.filter((l) => !/rmlui|Loaded font/.test(l)).slice(-6).map((l) => l.slice(0, 220)).join("\n"));
  console.log(errors.slice(0, 4).join("\n---\n"));
  await browser.close();
})();
