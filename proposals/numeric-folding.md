# Numeric constant folding and rechecking

This proposal applies to [checked expressions](../docs/rewriting.md#when-to-check-types).
Start with `checkTypes()`, then compare all live results before and after
cleanup and rechecking.

## Which result owns the encoding?

Suppose `a` and `b` are unsigned eight-bit constants with value 8 and
`x` is an unsigned eight-bit variable.

Use [whole-result folding](../docs/rewriting.md) as the baseline.
For a checked flat `ADD(a, b, x)`, the pair has no separate producer.
The checker can now size `16 + x`. Verify that cleanup retains the ten-bit
sum and the original family before enabling this optimization.

The ten-bit encoding belongs to the full sum. Giving it to 16 would
make rechecking consider every ten-bit value as a possible input.
Looking up a nine-bit specialization for the pair would also introduce
a registry dependency into cleanup. Keep the exact intermediate literal
instead. A separate live root for `a + b` still needs its own concrete
result. Remap and verify both roots.

## Verification

Use [mixed arithmetic](../docs/numeric-inference.md#mixed-arithmetic)
when rechecking. Keep R04 and finite evaluation precision in mind.

For each supported partial fold, check the graph, run cleanup, remap all
roots and check again. Repeat to verify stability. Compare registry IDs,
width, offset, radix and signedness, then compare evaluation before and
after cleanup for valid inputs, neutral, unknown and unstable states.
Retain sufficient checked encodings even when the literal would allow a
smaller result. [Narrowing](numeric-lowering.md) remains optional.
