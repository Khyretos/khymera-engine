# khy/Upscale.h

Credit: see upscale_fsr1.glsl.

- `float fsrEasuWeight(float d2, float lob)`: EASU's tap weight for a squared, stretched distance `d2` (texels^2) with lobe `lob` (0.21 along strong edges .. 0.5 in flat areas): an approximated Lanczos-2, 1 at the centre, 0 at distance 2 when lob is 0.25.
- `void fsrToFilterSpace(const float in[3], float out[3])`: The reversible tone map the upscaler filters in, and its inverse: c / (1 + max channel), so bright HDR pixels don't ring.
- `void fsrFromFilterSpace(const float in[3], float out[3])`: and back: c / (1 - max channel)
