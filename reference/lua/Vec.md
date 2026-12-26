# Vec

Makes a 3D vector, Vec(x, y, z).

The vector type every binding takes and returns (see the Vec type for its operators and methods).

## Vec(x?, y?, z?) -> v

Makes a vector; missing parts are 0.

A new Vec. Vec() is the zero vector, Vec(1) is Vec(1, 0, 0).
- `x` (number, optional): Across (default 0)
- `y` (number, optional): Up (default 0)
- `z` (number, optional): Forward/back (default 0)
- returns `v` (Vec): The new vector

```lua
local up = Vec(0, 1, 0)
local p = Vec(2, 0, -3) + up * 1.5
print(p, p:length())
```
