# khy/ChargedStrike.h

A charged strike (Kees 2026-11-28: "the longer you hold it, the farther it goes behind ... you release on the sweet spot, which means extra damage, or else you release it just with a lot of force"): hold the button to charge, the arm or the tool winds back further the longer it is held, and letting go strikes with a force that grows with the charge; let go inside the sweet spot (a band near the top) for a bonus. Shared by Chaos Buddies' slap and Kreative Destruction's hammers: the numbers are each item's data (a "charge" block), the body reads the state every frame.

- `struct ChargeSettings`: An item's charge numbers.
- `struct ChargeState`: What it is doing now: plain values, read every frame (the body, the meter, the hit).
- `class ChargedStrike`: One hold-to-charge strike: feed it the button every frame, read the state.
- `ChargeSettings& settings()`: The numbers in use; change them between charges (another item in hand).
- `const ChargeSettings& settings() const`: The numbers in use.
- `void update(float dt, bool held)`: One frame: `held` is the button. A release is reported for exactly one frame.
- `void cancel()`: Drops a charge without striking (knocked out, the item changed).
- `const ChargeState& state() const`: the charge now (and whether it was just released)
- `static bool sweetAt(const ChargeSettings& s, float charge, float heldS)`: The numbers for a charge (0..1) held `heldS` seconds: what a release at that moment would give.
- `static float forceAt(const ChargeSettings& s, float charge)`: forceMin..forceMax along forceCurve
- `static float radiusAt(const ChargeSettings& s, float charge)`: radiusMin..radiusMax, straight
