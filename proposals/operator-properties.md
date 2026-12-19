# Safe operator transformations

## When is a unary operation an identity?

The [current cleanup shortcut](../docs/rewriting.md#sorting-and-regrouping)
can expose a data operand where a wire is required (R05 in [BUGS](../BUGS)).
Check the unary operation’s payload, state, signature and writable location.
Matching signatures alone cannot establish that replacing the operation
with its operand preserves the location.

Apply the [writable reference decisions](../docs/decisions.md#writable-references)
to ordinary cleanup. Normalize unary wire gates to validity. Retain unary
Boolean gates when forwarding the operand could expose a location.
Exercise both single-argument builders and one-element vectors, including
variables, writable members and folded constants.

Update the ordinary cleanup expectations in
[`RuleCleanupKeepsSingleInputPatterns`](../tests/rewrite.cpp). Keep
associative group capture in rule mode. Audit unary arithmetic forwarding
and casts reduced to identity against the same location contract.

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
