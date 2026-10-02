# Portable grain weights and bounded edit-state work

This performance stage builds on the isolated defined-hash6 checkpoint. It preserves the chosen 03 acoustic model, plugin version/IDs, parameter meaning, source count, all 32 grains and every filter/fade expression.

## Grain weights

Publication now stores each signed grain coefficient as float rather than storing an int8 sign. It calculates the original sign-times-kHfAs product once. The callback still multiplies that exact coefficient by the same delayed float, accumulates in the same order, and executes the original pole/shelf recurrences. No horizontal reduction, reassociation, fast-math, acoustic thinning or early fade truncation was introduced. Original RNG order and grain offsets are unchanged. The optimization applies to scalar paths, including the portable source path; only actually tested Linux compiler/targets are qualified.

Storage increases by 3 bytes * 32 grains * 2048 max taps * 2 ears * 4 banks = 1,572,864 bytes (1.5 MiB) per ISM engine, or 6 MiB for four source engines. This is bounded prepare-time storage, not callback allocation. The current stereo processor also prepares its legacy Mid and Side engines, so its six-engine allocation increase is 9 MiB. This is a calculated storage increment, not a measured whole-plugin RSS change. The original pattern member names sgnL/sgnR are retained but now contain signed float weights.

## Edit-state prefixes

Fade entry copies only the outgoing bank's live state prefix and clears only the incoming bank's prefix. Every reachable filter state remains initialized exactly as before. Retired fade arrays are not cleared after completion because they are overwritten before any future read. prepare/reset keep their full clears. Audio ownership, publication timing, callback-boundary adoption and the complete 20 ms fade remain unchanged. In particular, the old bank is still evaluated for the rest of a callback when fadePos reaches fadeLen: its cosine endpoint is not exactly zero.

See accompanying state safety proof and empty/growth/shrink/maximum/reset/speaker regression. Neither optimization changes the still-failing three inherited HF acoustic quality thresholds. Complete same-target bit comparisons, full Nos output identity, CPU samples and honest verification limits are recorded in the checkpoint rather than inferred from this design description. Linux cloud timing cannot certify Apple Clang/ARM or DAW real-time operation.
