# Numeric constant folding and rechecking

The goal is to let `tidy()` combine constants while preserving the type
and behavior of every live result. The [rewrite guide](../docs/rewriting.md)
defines the contract. T12 and T13 in [BUGS](../BUGS) describe the current
failures. The steps below are planned work.

## Which result owns the encoding?

Suppose `a` and `b` are unsigned eight-bit constants with value 8 and
`x` is an unsigned eight-bit variable.

| Input to cleanup | Proposed result | Reason |
| --- | --- | --- |
| Checked `a + b` | Concrete nine-bit 16 | The literal replaces the entire checked result. |
| Unchecked `a + b` | Keep the operation for checking | The registry has yet to choose a result ID. |
| Checked flat `ADD(a, b, x)` | Unconstrained 16 plus `x`, retaining the ten-bit sum | The pair has no separate producer. Its exact value suffices for rechecking. |
| Unchecked `1 + 2` | Unconstrained 3 | Both literals already share an unconstrained kind. |

The ten-bit encoding belongs to the full sum. Giving it to 16 would
make rechecking consider every ten-bit value as a possible input.
Looking up a nine-bit specialization for the pair would also introduce
a registry dependency into cleanup. Keep the exact intermediate literal
instead. A separate live root for `a + b` still needs its own concrete
result. Remap and verify both roots.

## Implementation order

1. **Protect whole results and unchecked inputs.** Add a regression test
   for the existing graph path. [Operation::tidy](../arithmetic/operation.cpp)
   combines constants using the static evaluator. When one constant
   remains, [graph cleanup](../arithmetic/algorithm.cpp) uses the member
   evaluator, which restores the checked signature. Verify the ID and all
   encoding fields. Before checking, defer folds that would discard a
   concrete numeric input or hide an invalid combination. Compare checking
   directly with cleanup followed by checking, including an integer plus
   a real literal that requires an explicit cast.
2. **Guard partial folds.** Keep the original inputs whenever the checker
   cannot validate the replacement. Enable an exact unconstrained partial
   result only as support for that operator lands. Respect operand order,
   associativity and [synchronization](../docs/concepts.md#what-a-rewrite-must-preserve).
   Skip a fold if it would lose precision, change diagnostics or erase
   information needed to recover the result family. R04 remains a separate
   finite-precision issue.
3. **Support integer literals in addition.** Use the [existing checker
   traversal](../docs/implementation-details.md#updating-a-graph-during-checking).
   Read signatures from original edges and known values from the remapped
   operands. Extend the numeric range calculation with each literal's exact
   value before any conversion. Signature-only callers cannot assume a
   value. Keep registry lookup in `Operation::resolveNumeric` and follow
   the [family rules](../docs/numeric-inference.md#choosing-a-type-family).
   Test both operand orders, `x + 0`, `x + 1`, `x + 1000`, folded
   subexpressions and a bound template parameter in `W + 1`.
4. **Extend to subtraction and multiplication.** Preserve the left fold
   for subtraction. Test `SUBTRACT(a, b, x)` and `SUBTRACT(x, a, b)`
   separately. Cover `W * 2` in a dependent template default and verify
   that multiplying by zero still waits for the runtime input.
5. **Handle runtime ranges separately.** In `x + (flag ? 1000 : 2000)`
   the second operand has no single known value. Decide how to track
   possible values separately from signature identity. Exact real literal
   analysis also needs the [precision policy](../docs/numeric-inference.md#constants-and-runtime-ranges).

For each supported partial fold, check the graph, run cleanup, remap all
roots and check again. Repeat to verify stability. Compare registry IDs,
width, offset, radix and signedness, then compare evaluation before and
after cleanup for valid inputs, neutral, unknown and unstable states.
Retain sufficient checked encodings even when the literal would allow a
smaller result. [Narrowing](numeric-lowering.md) remains optional.
