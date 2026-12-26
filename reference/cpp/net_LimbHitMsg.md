# khy/net/LimbHitMsg.h

Limb hits on the wire (G811, khy/LimbHits.h): a client's claim to the host, and the judged hit the host sends everyone. Points are in the struck piece's rest space, so every machine marks the same spot on the skin in any pose.

- `struct NetLimbHit`: A hit the host judged: which character, which bone piece, the point in its rest space, who struck.
- `void serialize(Stream& s, LimbHitClaim& c)`: Reads or writes a client's claim: the same code for both directions.
- `void serialize(Stream& s, NetLimbHit& h)`: Reads or writes a judged hit: the same code for both directions.
