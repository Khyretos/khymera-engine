# 08. Decisions log

## Kees's answers, 2026-11-21 16:37 UTC

| # | Question | Answer | Where it landed |
|---|---|---|---|
| 1 | Spawn protection: 10 s after each spawn, ends if you attack | Yes | 02 |
| 2 | Pad size 2x2x2 | Yes, for now | 04 |
| 3 | Crates on the pad can be stolen | Yes | 04 |
| 4 | Pad and computer offline at 50%? | **No.** Separate from the base so comebacks stay possible; they stop only when 90% is destroyed (match over) | 03, 04, 05 |
| 5 | Win measure: volume | Volume | 02, 05 |
| 6 | 90% | Default; changeable in the match setup before starting | 02 |
| 7 | One body per player? | Kees asked why switching is hard (see below). Switching stays in | 02, 04, 06 |
| 8 | Tunnels end at the base footing | Initial proposal is fine | 03 |
| 9 | Vehicles can drive into the base | Yes, "part of the chaos" | 03, 05 |
| 10 | Match shape | Default mode Demolition. Demo: 1 v 1 (one team each). Start solo and build out a team of max 4. Target 1 v 1 v 1 v 1, up to 16 characters on a map. End goal 16 players | 02 |
| 11 | Camera | Third person with close/mid/far, always the player in view; aim down sight zooms over the shoulder | 02 |
| 12 | Characters | Mannequin and Synty first (no way to customise Synty; procedural humans need work). Ideal later: cartoony cel-shaded, Hanna-Barbera style. Function first | 06 |
| 13 | Videos | In `Learning/Team buddies/videos`. Capture the spirit, not a copy | 01 |
| 14 | Systems first | Ragdoll first; destruction is far along and is refined later | 06, 07 |

## Why body switching is not hard (my earlier worry was too big)
Your question is right. If the AI player exists, switching is mostly "swap who drives this body". The real costs are small and specific:
1. **Design the body and its driver as separate things from day one.** A character body is an entity; a controller (human, network peer, AI order) feeds it inputs. If the code does that, switching is one command: "this player now controls body 3".
2. **Online:** the host decides who controls which body; the client sends inputs for the body it owns. The switch is a host-validated message. It is not hard, it only has to be planned before the netcode, not added after.
3. **Camera and split screen:** each player's viewport follows their current body; switching moves the camera with a short blend.
4. **The AI must be able to run any body** (collect, guard, attack). We need that anyway for buddies.
So I withdraw the recommendation: switching is good for your "start solo, grow to four" idea, because it is the only way a solo player can fight and collect at once. The one rule: keep the body and the controller separate in the engine from M1.

## What changed in the docs
- Pad and computer no longer go offline at 50%; they are separate from the base and not in the 90%.
- Team size is 4 characters including the player; 16 characters in a four-team match.
- Match setup lets the host change the win percentage.
- Camera modes added to 02. Spirit-of-the-game section added to 01 (from two playthrough videos).
- Milestones in 07 reordered: ragdoll first, 1 v 1 demo first, body/controller split in M1.

## 2026-11-21 16:48 UTC (Kees)
Match settings choose the base material (wood, metal, adamantium), time limit or infinite time; stronger bases give longer matches (10 C4 per beam). Start with steel beams and brick walls. Custom player bases later. Materials come from the shared engine system (task 220). Written up in 09.
