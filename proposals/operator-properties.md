# Ordered grouping for associative-only operators

The [rewrite guide](../docs/rewriting.md#sorting-and-regrouping) defines
the properties. No current operator is associative without also being
commutative. Before introducing one, extend `search()` to preserve order
when grouping inputs. The current `PartitionIterator` permits arbitrary
assignments of positions to groups even when every input is required.

| Commutative | Associative | Candidate bindings | Example |
| --- | --- | --- | --- |
| No | No | One input per position in order, exact arity | Subtraction |
| Yes | No | Permutations of individual inputs, exact arity | Binary equality |
| No | Yes | Contiguous groups in original order | Possible future concatenation |
| Yes | Yes | Arbitrary groups and permutations | Addition |

Non-associative matching uses `CombinatoricIterator(n, n)` and advances
with `nextPerm()` only for commutative operators. For associative-only
operators, consider `Composition` for group lengths and `nextShift()` for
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
