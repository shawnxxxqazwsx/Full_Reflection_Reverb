# Mac deployment portability fixes

This addresses the staged universal build's stack-guard crashes and exact-dry/coincident-source failures. It does not change an acoustic parameter, plugin identity, limiter policy or assertion threshold.

## Geometry worker stack

The old `std::thread` worker inherited its platform's default stack. Each `IsmBuildResult` is 442,472 bytes (2,048 taps × 216 bytes plus metadata). Clang19 Release measured `buildScene` at442,712 stack bytes and its callee `buildTaps` at480,408 bytes, exceeding a512KiB stack even before `rebuildEarly` and runtime frames. Mac reports stopped in `___chkstk_darwin` through those exact functions. An explicit512KiB Linux pthread reproduces the crash;2MiB succeeds.

The worker stack has not been enlarged. `buildTapsOnHeap` owns a value-initialized result; its tap array doubles as scratch instead of allocating another array. Polygon image storage is also a bounded heap allocation, only on the polygon path. `buildScene` copies the owned tap values directly into its already heap-owned scene. `rebuildEarly` keeps a heap owner and a reference through publication. No pointer to temporary storage is published. Each per-source temporary is destroyed after assignment; source-count scaling does not accumulate these temporaries.

All construction remains on the geometry/control or explicitly non-realtime path. Audio callbacks adopt existing immutable banks and gain no new allocation/free operation. Existing publication gates and lifecycle synchronization are untouched. The output object and scene sizes are unchanged. Extra live temporary storage is bounded by one result and at most1,024 polygon images; it is released on return, including exception unwinding. No unbounded cache is introduced.

Final measured frames: `buildTapsOnHeap`1,464 bytes and `buildScene`248 bytes on Linux Clang19 Release. The fixed direct probe passes64/256/512KiB pthread stacks. The portable regression uses256KiB (half the observed Mac default), eight plans, orders1/5,44.1/96kHz and four sources;38,095 serialized floating values match the ordinary-stack build exactly. A192-case canonical tap/metadata dump matches the pre-fix source byte-for-byte. These measurements are not a universal stack-depth guarantee for arbitrary external callers of the retained by-value convenience API.

## Floating-point contraction

Mac's saved Selected03 preset revealed requested Output0dB at+7.152557373046875e-7dB and Early/Late0dB at-1.430511474609375e-6dB. Native-FMA compilation reproduces those exact values in the normalized-range affine round-trip: the Output gain becomes1.00000011920929. The existing exact-dry test correctly rejects it. A separate native-FMA run reproduces the three coincident-opposite-source cancellation failures; fusion leaves a residual because one contribution is fused into the preceding rounded sum.

C++ compilation now explicitly uses `-ffp-contract=off` for GNU/Clang/AppleClang, including the project's JUCE translation units. This defines separate multiply/add rounding consistently with the selected generic non-FMA reference, without changing parameter ranges or modifying a tiny requested value with an ad-hoc threshold. Explicit `std::fma`, if present, retains its explicit meaning. Normalization returns exact0dB/unity and the existing native-target cancellation tests pass without relaxed thresholds. Fresh CMake compile commands confirm the flag on all318 C++ entries.

## Mac revalidation

Use a clean build directory, not old objects compiled with the old contraction policy. Keep `FRR_COPY_PLUGIN_AFTER_BUILD=OFF`. Re-run GeometryStackRegression, MultiSourceRoomRegression, ProcessorAuditRegression, ProcessorMultiSourceRegression and FrrDspBatch2; then the remaining existing suites, native UI, installed/staged AU validation and AU/VST3 state/audio smoke.

FrrDspBatch1 previously hit the runner's300-second timeout while still progressing through its large peak matrix. Run it with a bounded larger timeout (for example1,800 seconds) and retain the terminal result; a timeout is not a successful test and is not justification for changing its assertions. The three inherited IsmSanityCheck HF assertions remain separately documented failures. No realtime or actual DAW certification follows from these fixes.
