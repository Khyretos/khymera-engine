# rays

Ray-traced sun and moon shadows - switch modes and read their cost.

Ray-traced shadows for the sun and moon (ENG-F07, ENG-F86; docs/RENDERING_PRINCIPLES.md "Soft shadows"). Hardware ray query where the GPU has it, a compute BVH tracer otherwise.

## rays.info() -> info

{rayQuery, software, ms}: GPU ray support, software mode, shadow-ray GPU time.

What the ray-traced shadows run on now. ms is only measured with KHY_SHADOW_RAY_TIMING=1 and is averaged over up to the last 2 seconds.
- returns `info` (table): {rayQuery = boolean (the GPU has ray query), software = boolean (rays run on the compute tracer now), ms = number (shadow rays' GPU milliseconds)}

## rays.shadows(mode?) -> mode

The shadow-ray mode; give "off", "khy", "classic" or a _software one to switch.

Reads or sets the ray-traced shadow mode: "off", "khy" (the engine's soft shadows), "classic",
or "khy_software" / "classic_software" to force the compute BVH tracer even where the GPU has
ray query, to compare the two in one run.

- `mode` (string, optional): off, khy, classic, khy_software or classic_software
- returns `mode` (string): The mode now (with _software when the compute tracer is used)
