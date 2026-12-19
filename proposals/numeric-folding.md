# Numeric constant folding and rechecking

This proposal applies to [checked expressions](../docs/rewriting.md#when-to-check-types).
Start with `checkTypes()`, then compare all live results before and after
cleanup and rechecking.
T13 in [BUGS](../BUGS) tracks the remaining partial folding failure.

## Which result owns the encoding?

Suppose `a` and `b` are unsigned eight-bit constants with value 8 and
`x` is an unsigned eight-bit variable.

Use [whole-result folding](../docs/rewriting.md) as the baseline.
For a checked flat `ADD(a, b, x)`, the pair has no separate producer.
Keep an exact unconstrained 16 plus `x` only once the checker can validate
that combination and retain the ten-bit sum.

The ten-bit encoding belongs to the full sum. Giving it to 16 would
make rechecking consider every ten-bit value as a possible input.
Looking up a nine-bit specialization for the pair would also introduce
a registry dependency into cleanup. Keep the exact intermediate literal
instead. A separate live root for `a + b` still needs its own concrete
result. Remap and verify both roots.

## Constants and runtime ranges

Use the first concrete operand’s family for both `1 + x` and `x + 1`.
In arithmetic, include the literal's mathematical value when computing
the output range. Converting it to the peer's encoding first could lose
data. For `uint<8> x`, these are sufficient results.

| Expression | Range | Result |
| --- | --- | --- |
| `x + 0` | 0 to 255 | `uint<8>` |
| `x + 1` | 1 to 256 | `uint<9>` |
| `x + 1000` | 1000 to 1255 | `uint<11>` |
| `x - 1` | −1 to 254 | `int<9>` |

For a fixed-point operand, include the literal's required resolution.
Adding `0.25` to a binary value with unit spacing requires at least two
fractional bits. If no finite representation exists, as for decimal
`0.1` in binary, require an explicit conversion unless the operation
defines a rounding policy. Exact literal analysis awaits precision beyond
the current `int64_t` and `double` payloads.

Compute a temporary range for each producer alongside its signature
during checking. For `uint<8> x`, the selection in `x + (flag ? 1000 : 2000)`
has bounds 1000 and 2000. The sum ranges from 1000 to 2255 and needs
twelve unsigned bits. The condition controls which constant arrives.
It supplies no numeric width.

If mixed arithmetic needs a finite encoding and a sufficient range cannot
be established, require an explicit cast. Do not guess a width. This is a
fallback. Unconstrained inputs originate in constants and a resolved
function already has a concrete result signature.

## Implementation order

1. **Guard partial folds.** Keep the original inputs whenever the checker
   cannot validate the replacement. Enable an exact unconstrained partial
   result only as support for that operator lands. Respect operand order,
   associativity and [synchronization](../docs/concepts.md#what-a-rewrite-must-preserve).
   Skip a fold if it would lose precision, change diagnostics or erase
   information needed to recover the result family. R04 remains a separate
   finite-precision issue.
2. **Support integer literals in addition.** Use the [existing checker
   traversal](../docs/implementation-details.md#updating-a-graph-during-checking).
   Read signatures from original edges and known values from the remapped
   operands. Extend the numeric range calculation with each literal's exact
   value before any conversion. Signature-only callers cannot assume a
   value. Keep registry lookup in `Operation::resolveNumeric` and follow
   the [family rules](../docs/numeric-inference.md#choosing-a-type-family).
   Test both operand orders, `x + 0`, `x + 1`, `x + 1000`, folded
   subexpressions and a bound template parameter in `W + 1`.
3. **Extend to subtraction and multiplication.** Preserve the left fold
   for subtraction. Test `SUBTRACT(a, b, x)` and `SUBTRACT(x, a, b)`
   separately. Cover `W * 2` in a dependent template default and verify
   that multiplying by zero still waits for the runtime input.
4. **Propagate temporary ranges.** Test runtime choices among constants,
   shared producers and repeated checking. Exact real literal
   analysis also needs the [precision policy](#constants-and-runtime-ranges).

For each supported partial fold, check the graph, run cleanup, remap all
roots and check again. Repeat to verify stability. Compare registry IDs,
width, offset, radix and signedness, then compare evaluation before and
after cleanup for valid inputs, neutral, unknown and unstable states.
Retain sufficient checked encodings even when the literal would allow a
smaller result. [Narrowing](numeric-lowering.md) remains optional.
