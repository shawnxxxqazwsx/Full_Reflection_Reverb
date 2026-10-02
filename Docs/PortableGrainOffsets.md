# Portable HF grain read optimization

Stage two, based on local stage-one commit 45ee63e10a2f4bab1422399b40baf2eaf7a0f5d8. This changes integer address preparation, not the selected 03 acoustic model.

The immutable HF pattern bank now stores each grain's already-clamped effective offset. The callback adds this offset to its clamped tap base and reads the same ring cell. Original random offsets and signs are generated in the original order; floating-point multiplication, accumulation, filtering and fades retain their original order. The existing int16 storage is sufficient because clamping moves the generated nonnegative offset toward zero. The preparation bound reproduces the audio path's float conversion of the ring mask. prepare replaces all banks while producer and consumer are stopped; reset retains valid patterns. No extra allocation or pattern memory is introduced.

## Verification

An independent comparison covers 683 records and 50,594,457 floats per compiler mode: GCC generic, GCC native/FMA, Linux Clang generic and Linux Clang native/FMA. All outputs are bit-identical, with zero callback allocations. Cases include stereo, speaker/HOA outputs, publication fades, reset/reprepare, boundary taps and sample rates from 22.05 to 192 kHz. Paired sanitizers report no ASan memory errors; the pre-existing hash6 signed-overflow UBSan finding remains identical in both versions. Leak checking is unavailable under this executor's ptrace setup.

The full selected 03 Nos render is also byte-identical in GCC candidate, Linux Clang stage-one reference and Linux Clang candidate: 20,668,352 bytes, SHA-256 c13db09e59711394a23e6fbbe4236da20953e80f2cee6c551dc40430c4b1b19f. This includes the actual processor, dual independent L/R sources and complete natural tail. Reusing the documented export recipe preserves the previously selected listening file.

Final suite outcomes and exact manifests are provided in the accompanying evidence archive. The pre-existing three relative HF quality thresholds in IsmSanityCheck are not changed or represented as passing.

## Measured cost

Interleaved A/B and reversed B/A runs use the actual selected 03 room and sources at 48 kHz. Each configuration has two rounds, 2,048 initial steady callbacks and eight source edits per round. Times below are median thread CPU microseconds; they are not worst-case bounds.

| Compiler | Block | Steady before / after | Source commit before / after |
|---|---:|---:|---:|
| Linux Clang 19 | 64 | 938.52 / 765.38 | 1978.18 / 1563.45 |
| Linux Clang 19 | 128 | 1940.71 / 1507.12 | 3788.70 / 2778.85 |
| Linux Clang 19 | 256 | 3885.92 / 3079.61 | 7407.96 / 5704.85 |
| GCC 14, stage-one vector path | 64 | 492.02 / 451.89 | 906.58 / 819.59 |
| GCC 14, stage-one vector path | 128 | 993.71 / 920.58 | 1805.69 / 1558.73 |
| GCC 14, stage-one vector path | 256 | 2138.27 / 1869.70 | 3555.56 / 3221.40 |

Linux Clang steady median improves 18.45–22.34%; GCC improves a further 7.36–12.56% over stage one. The 48 kHz buffer budgets are 1333.33, 2666.67 and 5333.33 microseconds. Clang source-edit median still exceeds those budgets. Clang 64-sample commit p99 worsened from 2943.70 to 3195.20 microseconds; with only 16 commit observations this is close to the observed maximum, not a robust tail estimate. The raw CPU and wall-clock tables retain all samples and outliers.

These are shared Linux x86 cloud measurements. Thread CPU excludes descheduling but still reflects cache, frequency and virtualization effects. Neither Apple Clang/ARM execution nor macOS AU/DAW real-time performance has been measured. The portable scalar change is useful evidence for future Mac validation, not Mac certification. No reflection order, grain count, source gain or acoustic parameter was reduced.
