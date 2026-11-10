# Explicit co-op host transfer

The host can choose **Transfer host and leave** in an unstarted Zombie/Survival
lobby or during a cleared-wave intermission. Every remaining player must be
connected and alive, with no unresolved purchase, queued damage, revive or
active strike/projectile. The next connected player is the default successor.
This is an explicit transfer between running participants; it does not recover
an abruptly crashed host or transfer a fight in progress.

The old host freezes simulation while transporting a bounded, validated
snapshot over its authenticated reliable connections. Each participant proves
it can reach the successor directly. Per-member credentials come from Windows
RtlGenRandom. The original authority resumes if preparation times out before
commit; after commit it never resumes the old simulation. Repeated commit and
completion messages handle lost acknowledgements. A postcommit outage is
bounded to 15 seconds and closes the affected session safely instead of leaving
players indefinitely frozen.

Players retain their IDs and their own running processes' inventory, health,
armor, ammunition, attachments and cosmetics. No deployment/respawn/refill path
runs. The successor receives the authoritative wave, score, difficulty plan,
performance history, living companion bodies and next NPC ID, roster, upgrade
tables, wall-shop ownership/RNG, paid defenses/builds, and spent-life aircraft,
launcher and mounted-gun ledgers. Local DShK resources reconcile conservatively
against the old host's latest canonical state. The retiring host's participant
slot is removed.

A promoted host keeps its current UDP socket. Existing participants switch to
that endpoint automatically. Its actual port appears in the completion notice;
new participants can join using an explicit `IPv4:port` address. Default-port LAN
broadcast discovery does not locate a promoted socket on a different port.
Internet transfers require direct successor reachability; preparation fails
safely when NAT/firewall rules prevent it.

`--host-handoff-test --mute` uses actual local UDP sockets to exercise three
participants, intermission state adoption, invalid credentials, new explicit
endpoint joins, resource preservation, a precommit unreachable participant and
bounded postcommit failure. Physical multi-PC/NAT testing remains separate.

Transfer also preserves the shared projectile ID allocator and per-owner request
serials. The epoch stays unchanged, so existing explosion tombstones cannot
suppress a newly spawned grenade, RPG, aircraft or missile. Active smoke clouds
must clear before preparation. The normal menu/game network pumps stop the
same frame when preparation arrives, before processing deploy or gameplay
input.
