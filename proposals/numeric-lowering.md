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

## Bottom-up function — `narrowTypes()`

Start with the operation set, every live root and a registry for resolving
new specializations. Visit producers before consumers. Reuse the numeric
encoding helpers to compute sufficient widths and precision. Resolve a
smaller encoding in the original family and propagate the candidate through
all affected uses before committing it. Keep the original encoding if a
specialization is unavailable or any use cannot be preserved.

### Narrowing a checked expression

A rewrite may reduce an intermediate's width or precision if every
reachable value remains exactly representable. No affected computation
may require more width or precision than it did before the rewrite.
Preserve [synchronization](../docs/concepts.md#what-a-rewrite-must-preserve),
rounding behavior, resolved overloads and externally visible type identities.
Keep the original [type family](../docs/numeric-inference.md#choosing-a-type-family) even when two
families have identical encodings. A narrower specialization within that
family can have a different registry ID.

Use the [eleven-bit sum](../docs/numeric-inference.md#retaining-a-checked-encoding)
to check that a shift still observes the original width.
Propagate the new signature through every affected consumer and live
root. Consider each use of a shared result independently.

| Original use | Required treatment after narrowing |
| --- | --- |
| `sum + y` | Infer the addition again and propagate any safe change. |
| `sum << 1` | Widen the input losslessly to the original eleven bits before shifting. |
| `cast<uint<16>>(sum) << 1` | Keep the existing widening cast. The shift still uses sixteen bits. |
| `cast<uint<8>>(sum) << 1` | Keep the existing narrowing cast. It still discards the same high bits. |

At an existing implicit or explicit cast, verify that the conversion
remains equivalent and stop propagation there. Never insert a second
cast before it. If equivalence cannot be established, decline the
rewrite. Otherwise, where a consumer directly observes the old encoding,
restore it with a lossless cast on that input alone. For `INVERSE`, this
preserves the input grid that determines rounding inside the operator.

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

If user-defined numeric encodings
need different conversions, consider a separate encoder selected by
resolved type ID. Binding, folding and runtime evaluation should agree
on the numerical result. The sublanguage still chooses the physical
representation on wires.

## Physical lowering

A constant shift may use an offset adjustment if it preserves discarded
bits, output encoding and value. Compare against [bitwise shifts](../docs/numeric-inference.md#shifts).
Lower an empty payload to a synchronization wire. Decide whether nested
empty arrays need one wire per element or one for the entire aggregate.
