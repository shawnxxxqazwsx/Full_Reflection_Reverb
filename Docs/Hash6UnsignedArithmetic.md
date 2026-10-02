# Defined hash6 arithmetic

The lattice hash intentionally operates modulo 2^32. Its previous implementation multiplied four signed coordinates by signed constants before converting to uint32_t. Overflow was undefined behavior; converting the product afterwards did not fix it. The other two multipliers were already unsigned.

The fix explicitly converts all six coordinates to uint32_t before unsigned multiplication. Hash constants, mixing order and RNG interpretation are unchanged. Negative coordinates map modulo 2^32 as intended. This is a correctness fix, not an acoustic redesign.

Hash6Regression tests individual coordinate INT_MIN/INT_MAX and near-boundaries, the full [-8,8]^3 lattice with binary parity and four seeds, plus 100,000 pseudo-random full-range coordinate sets. Its independent oracle uses uint64_t products followed by explicit truncation. Total: 257,672 cases.

Validation evidence must accompany this source. Do not infer Mac/Apple-Clang qualification from Linux tests, or treat the three inherited IsmSanityCheck high-frequency thresholds as passing. Selected03 full Processor output must remain the reference before this change is accepted.
