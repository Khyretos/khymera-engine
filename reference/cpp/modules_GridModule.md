# khy/modules/GridModule.h

Draws a fading, anti-aliased reference grid on the Y=0 plane. Exists mostly so you have *some* fixed reference in the scene to judge scale, rotation, and perspective by — point at this module if you want an example of the minimal shape a rendering module takes: own a Pipeline, implement render(), draw with no vertex/index buffers at all.

- `class GridModule : public Module`: Draws a fading, anti-aliased reference grid on the Y=0 plane. Exists mostly so you have *some* fixed reference in the scene to judge scale, rotation, and perspective by — point at this module if you want an example of the minimal shape a rendering module takes: own a Pipeline, implement render(), draw with no vertex/index buffers at all.
