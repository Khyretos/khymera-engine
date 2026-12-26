# khy/Reflections.h

Reflections on smooth surfaces (Application::setReflections, ENG-F02): Off (the prefiltered sky alone), Screen (what is on screen, found by marching the depth), Khy (screen first, then rays through simple stand-ins for what is off screen, within a budget) or Classic (rays through the full geometry).

- `enum class Reflections : uint8_t`: Reflections on smooth surfaces (Application::setReflections, ENG-F02): Off (the prefiltered sky alone), Screen (what is on screen, found by marching the depth), Khy (screen first, then rays through simple stand-ins for what is off screen, within a budget) or Classic (rays through the full geometry).
- `Reflections reflectionsFromName(const std::string& name, Reflections fallback)`: "off", "screen", "khy", "classic"; anything else gives `fallback`.
- `struct ReflectionSettings`: The settings of reflections: how rough a surface may be and more.
