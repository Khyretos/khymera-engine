# khy/UpscalerPlugin.h

Drop-in vendor upscalers (task 129). A developer who is licensed for a closed upscaler (FSR 4, DLSS, XeSS) writes a small shim library around the vendor's SDK, implementing this C interface, and drops it in the game's upscalers/ folder. khy::scanUpscalerPlugins loads and lists it; nothing calls that yet, since a project from someone else must not run its libraries by being opened. No vendor code and no shim lives in this repository; without a plug-in nothing changes and FSR 3.1 stays the default. The interface is plain C so any compiler can build a shim.


