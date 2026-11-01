# PvP teamwork and rematches

Normal PvP rewards confirmed contributions with small gold medal animations:

| Medal | Rule | Support points |
| --- | --- | --- |
| Assist | At least 20 confirmed health/armor damage, with the latest contribution within eight seconds of another player's kill | 50 |
| Recon assist | A teammate kills an enemy identified by your current four-second drone scan | 25 |
| Revenge | Kill the opponent responsible for your most recent death | 50 |
| Savior | Kill an enemy who damaged a still-living teammate within three seconds, while that teammate has 40 health or less | 75 |

Damage assists work in FFA. Recon and savior are team-only. Damage and recon
credit can both apply to one kill. Support points contribute to MVP selection
and appear separately from the match score, so they cannot end a kill-limit or
objective match early. They do not grant killstreaks, weapon upgrades, or career
XP. Evolution keeps its existing weapon progression and does not award these
medals.

The host records actual mitigated damage and awards each medal once. Spawn
protection, friendly fire rejection, expired contributions, new victim lives,
and duplicate death reports cannot generate credit. Totals and medal events
carry the match epoch and sequence. Host-authenticated packets carry the results
to clients; clients cannot claim their own rewards.

At match end, gameplay stops and a shared results screen shows the scoreboard,
MVP, assists, support points, and every participant's readiness. Choose the
current map for a rematch or one of two compatible alternatives. The existing
`NetLobbyCtl` handles voting, tie-breaking, and the five-second ready countdown.

- Click a map card or press **1–3** to vote.
- Click **Blue / Red** or press **B / R** to choose the next team in team modes.
- Click **Ready for rematch** or press **Enter** to toggle readiness.
- Changing a vote or team cancels that player's ready state and the countdown.
- **Left / Right** pages large scoreboards. **Esc** leaves the session.

All connected human players must ready up; bots do not block the countdown.
Disconnects remove players from the ready quorum while preserving their final
results. Team choices apply only at the next deployment. A new round resets
health, ammunition, drones, scores, support awards, pickups, and combat effects.
The existing sockets, player IDs, password, and voice connection remain intact.
Both same-map rematches and voted map changes use this flow. A dedicated server
automatically readies its idle host seat when a PvP match finishes.

Protocol **17** is required on every peer. Map IDs in repeated match snapshots
provide recovery if a map-change snapshot arrives before the reliable launch
message. Old-match choices, rewards, health, and spawn grants are rejected.

Targeted validation commands:

```powershell
.\Breach.exe --pvp-social-test --mute
.\Breach.exe --pvp-social-nettest --mute
.\Breach.exe --alltests --mute
```

`--pvp-social-nettest` runs a password-protected host and two clients through
actual loopback UDP, with six percent packet loss and twelve percent duplicate
datagrams. `MW4_PVP_PROBE=assist` or `results`, combined with the existing native
demo screenshot options, captures the presentation after an actual three-player
combat exchange.

## Validation performed

- Standard build and incremental links passed.
- Teamwork: 25 checks passed, including actual health-path contributions,
  armor/protection filtering, expiry, life resets, duplicate kills, revenge,
  savior, recon, FFA, MVP, and Evolution isolation.
- Results/rematch: 18 checks passed, including input validation, real keyboard
  controls, readiness cancellation, deterministic votes, layout bounds, and
  legacy LAN Evolution compatibility.
- New three-player UDP integration: 25 checks passed under loss and duplication.
  Verified assist presentation and totals on remote peers, consistent MVP,
  team changes, countdown cancellation, a voted map change, fresh spawn grants,
  preserved identity/password, stale events, disconnects, and a same-map rematch.
- Full regression run: all 18 suites passed, including Zombie, Extraction,
  existing PvP modes, progression, HUD, and lobby checks.
- Existing UDP combat tests: 40 PvP checks and 49 Evolution checks passed.
- Network tests: 34 core checks and 37 network-extra checks passed.
- Native OpenGL captures at 1600x900 showed a real three-player firearm exchange
  earning both assist types, the gold assist card, and the completed results
  screen with live vote/team/ready state.

Multiplayer was exercised through real UDP sockets on one Windows PC. Separate
physical LAN computers, live microphone chat, and dedicated-server deployment
were not tested. All peers need the new build because the protocol changed.
