# Safe operator transformations

## When is a unary operation an identity?

The [current cleanup shortcut](../docs/rewriting.md#sorting-and-regrouping)
can expose a data operand where a wire is required (R05 in [BUGS](../BUGS)).
Check the unary operation’s payload, state, signature and writable location.
Matching signatures alone cannot establish that replacing the operation
with its operand preserves the location.

One option is to keep unary wire gates intact. Another is to normalize
them to `isValid(x)` if the result preserves all four observations.
Unary Boolean gates have the same reference problem even when the data
type is correct. Decide whether an operation producing only a value may
ever become a writable expression. Keep group capture in rewrite patterns
independent.

## Ordered grouping for associative-only operators

Before registering an associative-only operator, restrict captures to
contiguous groups in input order. The current partition iterator permits
arbitrary groups even with complete coverage. Consider `Composition` for group lengths and `nextShift()` for
contiguous partial spans. Preserve the unmatched prefix and suffix.
Nested and structured matches still
require full coverage. Keep repeated variable bindings consistent and
reserve elastic group capture for operators that support grouping.

Keep the positional tests in [rewrite.cpp](../tests/rewrite.cpp) passing.
Check partial addition matches and replacement of the selected group.

## Deferred cases

In exact arithmetic the subtrahends in `a - b - c` can exchange places,
and `a - (b + c)` computes the same number. Neither transformation allows
moving the minuend or replacing the tail with `b - c`. Defer specialized
tail handling until a use case justifies it. Check intermediate encodings,
rounding and synchronization before enabling such optimizations.
