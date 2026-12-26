# Credit Khymera

Made something with Khymera Engine? We would love a credit. It is **a request,
not a condition**: the code is under the MIT licence, which does not ask for it.

## The credit line

```text
Made with Khymera Engine by Kreative Kompas
https://engine.kreative-kompas.com/
```

Put it wherever it fits: the credits screen, the title screen, the store page,
the README of your project.

## The badge

Right-click a badge to save it. Use the dark one on dark backgrounds, the light
one on light backgrounds. Show it unchanged, at least 240 pixels wide.

![Made with Khymera Engine, dark badge](../assets/branding/generated/made-with-khymera-dark.png)

![Made with Khymera Engine, light badge](../assets/branding/generated/made-with-khymera-light.png)

In Markdown (a README, a game page that takes Markdown), with the picture saved
next to it:

```markdown
[![Made with Khymera Engine](made-with-khymera-dark.png)](https://engine.kreative-kompas.com/)
```

On a web page:

```html
<a href="https://engine.kreative-kompas.com/">
  <img src="made-with-khymera-dark.png" alt="Made with Khymera Engine by Kreative Kompas" width="320">
</a>
```

## On your game's title screen

Every game already opens with the Khymera intro. To keep the credit on the menu
too, save this as `scripts/credit.lua` in your game. It shows the line in the
bottom right corner while the title or pause menu is open.

```lua
local credit = ui.open([[
<rml>
<head><style>
  body { width: 100%; height: 100%; font-family: Noto Sans; pointer-events: none; }
  div { display: block; position: absolute; right: 24dp; bottom: 52dp; font-size: 16dp; color: #ffffff; }
</style></head>
<body><div>Made with Khymera Engine by Kreative Kompas</div></body>
</rml>
]])
ui.show(credit, ui.menuOpen())
hook.Add("Menu", "credit.menu", function(open) ui.show(credit, open) end)
```

## The names and logos

The code is yours to use. The names **Khymera Engine** and **Kreative Kompas**,
the logos, the app icon and the mascot art belong to Kreative Kompas and are not
part of the MIT licence. Saying you use Khymera and showing the badge is
welcome. Please don't present a fork or your own product as the official
Khymera Engine, or use our logos as your own. The full note is `TRADEMARKS.md`
in the engine's folder.
