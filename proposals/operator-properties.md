# Separate operand ordering from grouping

The [rewrite guide](../docs/rewriting.md#sorting-and-regrouping) defines
the properties. This plan covers the changes to cleanup, matching and
folding. Each step has a separate verification target in [TODO](../TODO).

## 1. Match only legal operand groups

In `search()`, choose candidate positions using the pattern operator's
properties. The current `PartitionIterator` permits arbitrary assignments
of positions to groups. Requiring every input still allows permutations.

| Commutative | Associative | Candidate bindings | Example |
| --- | --- | --- | --- |
| No | No | One input per position in order, exact arity | Subtraction |
| Yes | No | Permutations of individual inputs, exact arity | Binary equality |
| No | Yes | Contiguous groups in original order | Possible future concatenation |
| Yes | Yes | Arbitrary groups and permutations | Addition |

For ordered exact matches, compare positions directly. For an ordered
partial match the entire matched span must also be contiguous. Preserve
the unmatched prefix and suffix. Nested and structured matches still
require full coverage. Keep repeated variable bindings consistent and
reserve elastic group capture for operators that support grouping.

Check that `x - y` has exactly one binding for `a - b` and that `x + y`
still admits both orders. Exercise a ternary or call with distinct inputs
and verify that no positions are skipped or exchanged. Check partial
addition matches and replacement of the selected group (R05).

## 2. Preserve evaluation order when folding constants

A single `SUBTRACT(x, 3, 2)` means `(x - 3) - 2`. At `x = 10` the result
must remain 5 through cleanup (R06). Folding the trailing pair as
`3 - 2` silently changes the result to 9.

Keep complete constant evaluation available for binary comparisons and
other nonassociative operators. For left folds, a leading constant prefix
can be evaluated in order. Require associativity before combining an
interior run independently. Follow the existing structured-operation
rules. Compare evaluation before and after cleanup, including a fully
constant subtraction and an addition with adjacent constants.

## 3. Enable symmetric comparisons

First separate single-input cleanup from commutativity. Preserve elastic
patterns in rule mode and ordinary single-input collapse for the existing
gates, addition and multiplication. A comparison has no unary identity.

Mark intrinsic `EQUAL` and `NOT_EQUAL` commutative only. Check both
matching orders, canonical sorting and duplicate elimination. Keep
nested comparisons binary. Verify literal binding and the direction of
rules constructed with comparison syntax.

## Deferred cases

In exact arithmetic the subtrahends in `a - b - c` can exchange places,
and `a - (b + c)` computes the same number. Neither transformation allows
moving the minuend or replacing the tail with `b - c`. Defer specialized
tail handling until a use case justifies it. Check intermediate encodings,
rounding and synchronization before enabling such optimizations.
