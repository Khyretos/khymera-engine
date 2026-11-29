#pragma once
// Sounds made in code for guns, blasts and tools, so a game needs no sound
// files for them (khy_demo's guns, the destruction demo's tools). Each is
// a mono khy::SoundBuffer at 48 kHz, peak-normalised to 0.95; play it with
// AudioModule::play (a VoiceDesc with the position, so it is heard from
// there, through walls muffled). The same seed gives the same sound.
//
//   auto shot = khy::synthShot(0.03f, 110.0f, 0.22f, 0x7654321u); // a pistol
//   khy::VoiceDesc d; d.sound = shot; d.position = muzzle; audio.play(d);
#include "khy/AudioMixer.h"

#include <cstdint>
#include <initializer_list>

namespace khy {

// A shot: a sharp crack, a body of filtered noise (`body` s), a low thump
// (`thump` Hz) and a tail (`tail` s, the range's echo). A pistol is
// (0.03, 110, 0.22), a rifle (0.05, 70, 0.35), a heavy rifle (0.08, 50, 0.6).
SoundHandle synthShot(float body, float thump, float tail, uint32_t seed);
// An explosion: a crack, then a long rumble of low noise and a deep thump (3 s).
SoundHandle synthBoom(uint32_t seed);
// Metal clicks at `times` (s): an empty gun, a magazine going in.
SoundHandle synthClicks(std::initializer_list<float> times, uint32_t seed);
// One blow of a pneumatic breaker: the piston's knock on the chisel (a
// short ring of steel), the chisel's crunch into stone, a puff of air.
SoundHandle synthHammerBlow(uint32_t seed);
// A short electronic beep at `hz` (a detonator arming, a timer).
SoundHandle synthBeep(float hz, float seconds);

} // namespace khy
