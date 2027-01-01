# Round Team Deathmatch economy

Only mode 0 (Team Deathmatch) uses the equipment terminal and round economy.
After a synchronized server spawn, B opens the native menu. Number keys 1–8 or
the menu selection purchase equipment; B or Escape close it. The HUD shows the
balance and remaining buy time. Players spawn with knife/pistol, with three
seconds of pre-fight preparation and a 20-second live buy window.
The server owns points and inventories. Weapon and armour purchases consume points,
and a player may buy up to two grenades per round. World item pickups are disabled
in this mode. Points reset on a new match; rounds retain points but reset equipment.
Enemy kills grant 300 points; winning/losing/drawing awards 1500/950/1200 points.
Starting balance is 1000, maximum 16000. Other modes keep their existing loadouts.

The protocol is 1303: update client and server together. The original elimination
and overtime rule is unchanged. Red CLA uses Crime, blue RVSF uses Counter.
The old custom-skin UV layout remains available outside round TDM.

Offline checks (run from repository root):
```sh
g++ -std=c++11 tools/test_roundrules.cpp -o /tmp/round-test && /tmp/round-test
g++ -std=c++11 tools/test_buyrules.cpp -o /tmp/buy-test && /tmp/buy-test
python3 tools/test_playermodels.py
```

Integration acceptance: build client and server; join mode 0 on two clients with
different active teams; check simultaneous automatic spawning, prepare period,
purchase selection, deduction/denials, grenade/armour/ammo, kill and round rewards,
round restart without attack-key input, and that non-round modes are unchanged.
