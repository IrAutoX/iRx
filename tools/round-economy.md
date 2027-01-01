# iRx team round economy

Mode 0 (Team Deathmatch), mode 7 (Bot Team Deathmatch), and the other
non-objective team combat variants (4, 11, 16, 17, 20, 21) use the same
elimination-round and equipment rules. Flag/objective matches and free-for-all
retain their original rules. The formerly weapon-restricted team variants now
use the shared purchase inventory instead.

B is reserved by the client in these modes. The native equipment menu has
direct C++ item callbacks; script bindings cannot replace B or redefine the
reserved menu. After synchronized spawn, new and eliminated players start with knife and pistol. Survivors keep their usable primary and remaining ammunition.
Preparation lasts three seconds; the live purchase window lasts 20 seconds.
Number keys 1–8 or the selected menu item purchase equipment. B or Escape close.
The HUD shows balance and time. No world item pickups; up to two grenades per
round. Enemies killed grant 300 points; win/loss/draw grant 1500/950/1200 points.
Starting balance is 1000, maximum 16000, retained between rounds but reset on a
new match. Lost or completely empty primary weapons reset to pistol.

Network matches are server-authoritative. Bot matches run the very same
TeamRound and inventory mutation locally, including bots' separate balances and
paid loadouts. Both teams respawn together, no attack key needed. The native
round result plate is driven by the round transition and appears for the
five-second break (win/loss/draw, winning faction and round score). It uses
the shared native killfeed font atlas, independent of Noesis, JS and external fonts. The equipment terminal shows installed 3D weapon assets and the team picker shows the fixed faction models.

Red CLA uses Crime, blue RVSF uses Counter. All player variants use the fixed
installed neutral faction atlas and models; home directory, zip mods and
additional package search paths cannot shadow the official player asset prefix.
This is a supported-mod restriction, not tamper-proof DRM: directly modifying
the installation or executable is outside the guarantee.

Protocol is now 1306; update client and server together to obtain identical
rules for the additional team modes.

Offline checks (repository root):
```sh
g++ -std=c++11 tools/test_roundrules.cpp -o /tmp/round-test && /tmp/round-test
g++ -std=c++11 tools/test_buyrules.cpp -o /tmp/buy-test && /tmp/buy-test
python3 tools/test_playermodels.py
```

Integration acceptance: run a 2v2 Bot Team Deathmatch; check that a human death
alone does not end a round, remaining friendly bots can win, B purchases consume
points, new bots wait until next round, round plate shows result and both teams
respawn together. Repeat on two network clients. Try binding B to a scripted
menu and installing a ZIP that replaces faction textures; neither should replace
the native functionality. Verify objective and free-for-all matches remain as before.


## Demolition objective

Mode 22 (Demolition, acronym DEMOOBJ) is a separate network mode. Use the
existing mode command with value 22, then choose a suitable map; on a remote
server use its map vote or rotation settings. The map must contain two
authored CTF flag anchors, separate by more than twice the plant radius,
and team spawn points. Those anchors become sites A and B without modifying
the actual map. The game places marked original MD2 site models and the
fictional sealed device when planted. The client HUD shows site distances.

Any living Crime player can hold E within a site to initiate the team device.
Counter players hold E near the armed device to disarm it. Release, leaving
the site, changing life/team, death or lost hold packets interrupt progress.
The server owns the timers, outcome, device position and objective action;
clients only send held/released inputs plus the current life ID. Weapon
fire from the active actor is rejected. The device burst ends the round
and retires nearby lives; it is not credited as a weapon kill. The existing
crouch-action character animation is reused for the interaction, with
weapon hidden. Bot Team Deathmatch remains its own mode, not a bot objective AI.

Join or use M to pick a team; a server-permitted mid-round switch retires
the old life and waits for next round. No bots enter the map before the local
player chooses a team and the synchronized initial spawn.

Runtime acceptance: connect two clients to a map with valid A/B anchors,
choose opposite teams, plant/release/replant, disarm/release, and let the
device expire. Verify both score outcomes, interruption on death/team change,
the device asset and visual explosion. Test an unqualified map separately.
