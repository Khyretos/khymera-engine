---
id: platforms/vulkan-on-apple-moltenvk
title: Making a Vulkan engine start on macOS and iOS
area: platforms
kind: technique
status: merged
date: 2026-11-01
tasks: [P3]
tags: [macos, ios, moltenvk, vulkan]
what: MoltenVK is hidden unless the instance asks for portability enumeration.
why: The engine must start on Apple devices.
how: Enable VK_KHR_portability_enumeration; see the body.
source: thread lesson file lessons/vulkan-on-apple-moltenvk.md
---

## The lesson as written by its thread

1. Since Vulkan loader 1.3.216, MoltenVK is hidden unless the instance asks for it. Enable VK_KHR_portability_enumeration and set VK_INSTANCE_CREATE_ENUMERATE_PORTABILITY_BIT_KHR, but only when the loader lists the extension. A build that compiles and unit-tests fine on a Mac can still find no GPU at all.
2. If the device lists VK_KHR_portability_subset, you must enable it. Its features struct is in vulkan_beta.h and its sType only exists with VK_ENABLE_BETA_EXTENSIONS. Under volk, include vulkan_beta.h directly and use the registry value 1000163000.
3. Ship MoltenVK inside the app (Contents/Frameworks). Load it before the window: SDL_Vulkan_LoadLibrary(path), then volkInitializeCustom(SDL's vkGetInstanceProcAddr). MoltenVK on its own is a complete Vulkan, so no loader or ICD json is needed.
4. Put the same lookup behind an env override (KHY_VULKAN_LIBRARY). Then the new code path can be tested on Linux with the system loader.
5. In a bundle, SDL_GetBasePath() is Contents/Resources/, so data goes there and dylibs go in Frameworks with an @executable_path/../Frameworks rpath. That avoids install_name_tool.
6. On iOS, SDL must own main(). Rename the game's main to khy_game_main in its own source file only (a COMPILE_DEFINITIONS source property) and generate an entry file that includes SDL_main.h. You can build and run that entry on Linux to prove it.
7. Signing: ad hoc (codesign -s -) is free. Notarising needs a paid account, so keep it as future work.
8. Bash scripts that must also run on a Mac: macOS ships bash 3.2, so no mapfile, no associative arrays and no sed -i.

From the thread lesson file lessons/vulkan-on-apple-moltenvk.md.
