# khy/net/LocomotionReplay.h

khy::Locomotion (vault, climb, hang, leap, wall run) behind Rewindable, for input replay (khy/net/InputReplay.h): the same class on the client (Prediction) and on the server (one per player, fed by NetServer::nextInput). Takes the character out of RigidWorld::step() (RigidWorld::setCharacterManual): each input steps it here, once.

- `class LocomotionReplay : public Rewindable`: A history slot keeps a copy of the Locomotion and the character's whole state (RigidWorld::characterState), so going back and replaying gives the very same numbers as the first time.
- `std::function<void(NetPlayerState&)> describe`: The game's own touches on what others see (flags, aux).
- `Locomotion& locomotion()`: The locomotion.
