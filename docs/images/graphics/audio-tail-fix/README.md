# Aircraft rumble duration correction

The final arsenal audio audit retained a pre-existing `air_rumble` duration flag,
also reproduced from the 72-weapon source. Its nominal synthesized tail is now
3.15 seconds instead of 3.25 seconds; the attack, body, tuning and other cues
retain their existing parameters. No duration threshold was relaxed.

The complete offline audio harness now reports `TOTAL FLAGGED ITEMS: 0`, and
all 36 combat-reaction checks pass. The earlier failing audit remains in the
arsenal batch-10 evidence. This is an audio correction, not a graphics or GPU
performance acceptance claim.
