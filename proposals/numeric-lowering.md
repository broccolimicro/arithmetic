# Numeric narrowing and lowering

**Proposal.** Give the optimizer two independently callable functions.
The names below are provisional. Neither function exists yet.

| Function | Direction | Question | Result |
| --- | --- | --- | --- |
| `narrowTypes()` | Inputs to roots | What encoding holds every possible value? | A checked graph with losslessly narrowed intermediates |
| `requiredPrecision()` | Roots to inputs | Which parts of those values can consumers observe? | Per-operation precision requirements for lowering |

The distinction matters even for simple addition. Two unsigned eight-bit
inputs can sum to 510. The first function needs nine bits to represent
that range. The second can establish that an eight-bit wrapping assignment
only observes the low eight bits.

## Where the functions run

1. Use `checkTypes()` to establish the full-width graph. The sublanguage
   uses `checkRoot()` to validate destinations and make conversions explicit.
2. Simplify with `tidy()` or `minimize()`. Remap every live root.
   Revalidate any type-changing edits before optimizing.
3. Optionally run `narrowTypes()` on the checked graph.
4. Optionally run `requiredPrecision()` on the final graph before physical
   lowering. It can also run directly on the full-width graph.

Skipping either or both functions must leave a correct implementation.
Neither function belongs inside the cleanup loop. For example,
[`minimize()`](../arithmetic/algorithm.cpp) calls its minimizer callback
after each cleanup. A caller can wait until rewriting finishes to analyze
all uses together. A later graph edit invalidates any affected analysis.

## Structural cleanup and rechecking

Allow `tidy()` to flatten a checked operation without a numeric registry
when the existing result signature still represents every possible result
and the rewrite preserves [observable behavior](../docs/concepts.md#what-a-rewrite-must-preserve).
Keep that signature on the surviving operation. If safety cannot be
established, skip the transformation. Sorting and duplicate elimination
remain subject to their own checks.

For example, flattening `(((x + x) + x) + x)` for unsigned eight-bit
`x` reduces the required width from eleven bits to ten. Keeping eleven
bits is safe and lets a following shift keep its original behavior.
A wider signature alone does not prove regrouping safe under finite
precision (R04 in [BUGS](../BUGS)).

**Open decision.** Ordinary rechecking currently recomputes the width,
so this example returns to ten bits (T11). We propose retaining a verified
sufficient signature on type-preserving rechecks and leaving optional
narrowing to `narrowTypes()`. Type-changing edits still require
[invalidation and fresh inference](../docs/type-checker.md#rechecking-and-invalidation).

## Bottom-up function — `narrowTypes()`

Start with the operation set, every live root and a registry for resolving
new specializations. Visit producers before consumers. Reuse the numeric
encoding helpers to compute sufficient widths and precision. Resolve a
smaller encoding in the original family and propagate the candidate through
all affected uses before committing it. Keep the original encoding if a
specialization is unavailable or any use cannot be preserved.

Follow the [checked narrowing rules](../docs/numeric-inference.md#narrowing-a-checked-expression).
In the flattened sum example, the maximum is 1020. Ten bits suffice even
if there is no assignment target. If a shift also consumes the sum, restore
eleven bits at that use. A shift through an existing cast already has an
encoding boundary. Verify the cast and avoid stacking another one.
Preserve observable root types and keep shared producers shared.

## Top-down function — `requiredPrecision()`

Start with every live root and its observable encoding. Visit consumers
before producers. Translate each consumer's requirements into requirements
on its inputs. Combine **all** uses before propagating through a shared
producer. For an unknown consumer or an unproven conversion, require the
full checked encoding.

For `sum = a + b` with unsigned eight-bit inputs, compare three graphs.

| Uses of `sum` | Required implementation |
| --- | --- |
| Only a wrapping eight-bit assignment | The low eight bits suffice. |
| Only division by two with the full quotient observed | Retain the carry. |
| Both uses share the sum | Retain the carry and truncate only on the assignment path. |

An existing cast fixes the conversion that must be reproduced. Its
semantics can still tell this pass which input digits matter. Keep the
requirements separate from `Operation::signature` so a lowering choice
cannot change overload selection, rounding or simulation. The sublanguage
chooses the physical implementation.

## Verification

Run the same graphs with neither function, each function alone and both
in sequence. Compare all observable outputs and synchronization against
the full-width graph. Check that repeating bottom-up narrowing is
idempotent, that a second consumer retains the carry regardless of root
order, and that the top-down analysis leaves checked signatures unchanged.

## Where to convert a value

Today [numeric.cpp](../arithmetic/numeric.cpp) converts known encodings
using the grid recorded in a signature. If user-defined numeric encodings
need different conversions, consider a separate encoder selected by
resolved type ID. Binding, folding and runtime evaluation should agree
on the numerical result. The sublanguage still chooses the physical
representation on wires.
