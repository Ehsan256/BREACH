# Operator signature weapons

Choose an operator in Settings or the multiplayer lobby. **J** equips that operator's signature weapon; the binding can be changed in Controls. The original ten weapons keep keys **1–9, 0**. The mouse wheel, **Q**, the **X** weapon panel, Arsenal and class loadouts also support the signature slot. Arsenal can set it as the deployment weapon.

| Operator | Exclusive weapon | Role | Base damage | Capacity / starting reserve |
| --- | --- | --- | --- | --- |
| Ghost | SPECTRE .300 | Accurate automatic rifle with integral suppression and a smaller enemy alert radius | 140 | 30 / 90 |
| Captain Price | BASTION 7.62 | Heavy automatic support fire; ammunition box, belt and cover reload | 125 | 100 / 200 |
| Soap | THUNDER-12 | Automatic shotgun with ten pellets and a detachable drum | 90 per pellet | 20 / 60 |
| Farah | SANDSTORM .50 | Semi-automatic precision rifle, magnified scope, heavy recoil and 600 m range | 1,800 | 8 / 16 |

Damage is before body-part multipliers, range falloff and wave-mode upgrades. The guns trade exceptional output for limited reserve ammunition, recoil or longer reloads. Signature guns are available immediately to their owners in all modes. They are excluded from random shops and challenges that would require another operator's weapon. Normal ammunition supplies and wave upgrades still work.

Changing operator releases an incompatible held weapon. Other operators' signatures cannot be equipped directly, through a buffered switch or through saved classes. Multiplayer peers display the same weapon geometry; all players need matching builds (currently protocol version 13).

The four reference renders in `assets/operators/weapons/` appear in the arsenal. Their prompts are saved in `PROMPTS.txt`. Actual playable meshes, separate magazines, charging handles, open optic housings, transparent lenses and the belt-feed cover are implemented in `src/models_signature.cpp` and `src/viewmodel.cpp`.

For visual checks, `--operator 0..3 --weapon 10..13` selects the matching operator and signature. The reload suite exercises ownership, switching, reload commitment/cancellation, ammunition conservation, optic clearance/alignment, complete mesh validity, live damage and all signature upgrade slots.
