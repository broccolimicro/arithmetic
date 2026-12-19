# Numeric constant folding and rechecking

This proposal applies to [checked expressions](../docs/rewriting.md#when-to-check-types).
Start with `checkTypes()`, then compare all live results before and after
cleanup and rechecking.

## Which result owns the encoding?

Suppose `a` and `b` are unsigned eight-bit constants with value 8 and
`x` is an unsigned eight-bit variable.

Use [whole-result folding](../docs/rewriting.md) as the baseline.
For a checked flat `ADD(a, b, x)`, the pair has no separate producer.
The checker can now size `16 + x`. The checked sum must retain its ten-bit
encoding and original family.

The ten-bit encoding belongs to the full sum. Giving it to 16 would
make rechecking consider every ten-bit value as a possible input.
Looking up a nine-bit specialization for the pair would also introduce
a registry dependency into cleanup. Keep the exact intermediate literal
instead. A separate live root for `a + b` still needs its own concrete
result. Remap and verify both roots.

## Verified integer cases

`ArithmeticRegistry.RechecksExactPartialFoldsWithoutChangingResultFamilies`
models the replacements directly in a checked graph. The remaining variable
belongs to a different family from the constants.

| Original | Replacement | Retained output |
| --- | --- | --- |
| `8 + 8 + x` | `16 + x` | unsigned 10 bits |
| `8 - 8 - x` | `0 - x` | signed 10 bits |
| `8 * 8 * x` | `64 * x` | unsigned 24 bits |

The separate constant sum retains its nine-bit type. Two cleanup and
recheck passes require no new numeric lookups. These cases leave a concrete
operand in each operation. They do not establish safety when the fold
removes the last concrete input or the intermediate literal rounds or
overflows. Automatic partial folding remains disabled for checked concrete
numeric operations.

## Verification

Use [mixed arithmetic](../docs/numeric-inference.md#mixed-arithmetic)
when rechecking. Keep R04 and finite evaluation precision in mind.

For each supported partial fold, check the graph, run cleanup, remap all
roots and check again. Repeat to verify stability. Compare registry IDs,
width, offset, radix and signedness, then compare evaluation before and
after cleanup for valid inputs, neutral, unknown and unstable states.
Retain sufficient checked encodings even when the literal would allow a
smaller result. [Narrowing](numeric-lowering.md) remains optional.
