---
id: ui/prompts-stay-clear-of-dev-panels
title: Game prompts stay readable over developer panels, and panels start out of the middle
area: ui
kind: fix
status: merged
date: 2026-11-15
tasks: [166c]
tags: [ui, prompt, imgui, panel, dock, imgui.ini, layout, rmlui, hud, readable]
what: "On soucouyant the Khymera Showcase panel sat across the middle of the screen in every khy_demo still, over 'E Start target practice', even after 166b drew the prompt again over covering panels."
why: "Kees's PC batch 22: the prompt is still behind the info panel."
how: "Cause: desktop builds keep the ImGui layout in imgui.ini, and FirstUseEver honours it; the saved layout had the panel docked, 1900 px wide, in the middle. And the 166b 'draw the prompt again over a covering panel' ran from ScriptModule::renderUi(), which only runs while the Scripts panel is open (F1 engine panels), so it never ran in a normal session; its cover check also skipped docked panels (a docked panel is a child window of a see-through dock host). Now it runs from renderUiOverlay() every frame (the GL tier calls renderUiOverlay too), counts docked panels (not the dock hosts) and logs once 'world button prompt under the panel ...: drawn on top'. khy_demo's panel takes its place again every run (ImGuiCond_Once, undocked): top left, a quarter of the width at most (300 px at 1x), its height capped at 60%."
purpose: "A developer panel placed with FirstUseEver can come back anywhere from imgui.ini. Place game panels with Once (or clamp them) and keep them off the middle and the bottom centre where prompts are; any cover check must count docked windows."
kees: "the E Start target practice prompt is still behind the info panel (PC batch 22)"
source: PC batch 22, 2026-11-15 09:13
settings:
  - name: khy_demo Khymera Showcase panel
    does: "each run: top left, width min(300, max(220, 25% of the screen)) x UI scale, auto height up to 60% of the screen, undocked; folded on narrow screens"
  - name: World-button prompt
    does: "bottom 31% centre (RmlUi); drawn again on top as text when any panel, docked or floating, covers it"
proof: [engine/src/modules/ScriptModule.cpp, games/showcase/src/ShowcaseModule.cpp]
related: [animation/a-teleport-lets-go-of-the-old-spot, controls/start-stop-in-the-world]
---

## Details

Reproduced in the cloud with a saved layout docking the panel over the
bottom half: before, the prompt was hidden and nothing was logged; after,
the panel opens at the top left and, when docked back over the prompt by
hand, the prompt is drawn on top. Code that must run while a module's
panel is hidden belongs in renderUiOverlay(), not renderUi().

The 2560x1440 stills showed the panel's top at 54% of the height and its
right edge at 75% of the width: no code puts it there, only a saved
layout. Players never see the panel (shipping builds have no ImGui), but
every developer still and video does.

## Soucouyant result (2026-11-15)

Merged in PC batch 26 at 3afe9aa5: the info panel docks top left and the start prompt is drawn over it and stays readable. Pictures in /media/development/Software/khymera-engine/showcase/3d-gameplay/task166c/ (stand-prompt-clear, stuck-rounds-close).
