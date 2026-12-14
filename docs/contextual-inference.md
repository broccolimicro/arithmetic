# Contextual type inference

**Design proposal.** The [signature helpers](types.md#implementation-status)
work on individual operations today. This document describes what the
planned checker must preserve. The [API proposal](type-checker.md)
describes how to resolve the graph and return only root signatures.

## What a use of an expression needs

Given a variable `x` of type `fixed<8>`, consider `x == (1 + 2)`.
The comparison returns a registered `bool`. Its operands must agree on
`fixed<8>` at the comparison.

**Agreed evaluation rule.** Check the constant expression's internal
operations for compatibility, then evaluate it with unlimited width and
precision. Only the resulting constant receives a concrete type from its
consumer. Here the addition computes the unconstrained integer `3`.
The comparison binds `3` to `fixed<8>`. Neither literal nor the addition
uses eight-bit arithmetic. This is a design requirement. The current
`Value` evaluator uses finite machine numbers.

Keep three facts distinct for each use.

| Fact | Meaning | Example for the sum |
| --- | --- | --- |
| Inferred signature | What the expression supplies without an enclosing expectation | `INTEGER` |
| Expected signature | What the consumer requires, if known | `fixed<8>` from the other comparison operand |
| Bound signature | What this use supplies after compatibility checks | The registered `fixed<8>` |

An operation rule must communicate its result and the requirements on
each operand in source order. Some slots have no expected type. Others
have a relation such as “both branches must agree” until a concrete
type is available. Represent absence of an expectation separately from
an empty `Signature`, which signals failure.

Use [the existing constant kinds](types.md#infer-scalar-literal-signatures)
for unconstrained expressions. A concrete signature retains its kind,
registry ID and ordered bounds. Binding a literal never authorizes an
implicit conversion between two concrete types. Keep physical validity
separate from typing. An unknown wire still has a wire type.

## Shared expressions

Suppose two comparisons share the same addition node `s = 1 + 2`.
The variables `x` and `y` have distinct registered types. The following
table shows the required results for one graph.

| Use | Evaluated constant | Type bound at this use | Comparison result |
| --- | --- | --- | --- |
| `x == s` | `3` (`INTEGER`) | `fixed<8>` | Registered `bool` |
| `y == s` | `3` (`INTEGER`) | `fixed<16>` | Registered `bool` |

**Agreed strategy: duplicate constants when binding.** Evaluate the
addition at unlimited precision. Give each distinct concrete target its
own copy of the resulting `3` and direct each comparison to the matching
copy. If another root requests the unconstrained sum, preserve the
original `INTEGER` result for it. Neither comparison changes the type
of the other copy or the precision of the addition.

Uses with identical target signatures may reuse a bound copy. Cleanup
must keep differently typed copies distinct even when their payloads
are equal. Restrict duplication to constants. Preserve runtime calls
and writable references. The [checker guide](type-checker.md) places copies
in the resolved graph or roots and returns only root signatures.

## Propagation rules

Start from the live roots, including a literal or variable with no
stored operations. Read variables from the supplied signature vector
by UID. Use the expression index only to locate an operation. Treat a
literal's value tag as its initial constant kind.

Gather operand information, then propagate expectations to the uses
that need them. Stop at the result of a constant-only expression.
Revisit a dependent rule when an expectation becomes
known. The examples below specify outcomes independently of traversal
order. They include planned behavior beyond today's helpers.

| Context | Required propagation |
| --- | --- |
| Identity | Preserve the full signature. For a constant-only expression, bind the evaluated result at its use. |
| Equality | Match both operands. A concrete side supplies the other side's type. The Boolean result places no Boolean requirement on the payloads. |
| Ternary | Require a scalar Boolean condition and check both branches. For a fully constant ternary, evaluate in the common branch kind before binding the result. |
| Boolean gate | Require scalar Boolean inputs. A concrete input binds Boolean constants to registered `bool`. |
| Wire gate or validity | Accept each data operand independently. A wire result imposes no common payload type. Reject terms. |
| Assignment | The sublanguage checks writability and uses the root helper to check the inferred source against the destination. |
| Typed array | Apply the declared element signature to every payload slot. Retain it even when there are no elements. |
| Member access | Resolve the receiver before the label. Retain the member position for that layout and preserve the destination reference. |
| Call | Supply argument signatures to the host. Apply the selected parameter signatures to their respective arguments. Keep outputs separate. |

A consumer can constrain a constant expression only according to the
operator's rules. For example, an expected registered `bool` on the
result of `1 == 2.5` leaves the numeric operands with common kind `REAL`.
It supplies no numeric width. Do not guess an encoding from the host
machine's integer or floating-point representation.

**Agreed root policy.** Expression checking takes no expected root type.
A constant-only root such as `1 + 2` returns an unconstrained signature.
The sublanguage checks the enclosing use and will be able to call the proposed
[root helper](type-checker.md#checking-a-root-in-the-sublanguage) to
bind the result. The existing `requireConcrete` flag controls template
invocation resolution.

## Checking and evaluation

Preserve the original operands until their constraints have been checked.
Substitute known template arguments, then [fold checked constants inline](type-checker.md#inline-folding-during-traversal)
as the checker visits dependencies. This lets enclosing invocations
resolve without another cleanup pass. A term may still need call-site argument signatures
before the host can select an overload. See the [call resolution proposal](typeset-proposal.md#interaction-with-substitution-and-cleanup).

General `tidy()` currently folds and casts constants. Running it on an
unchecked expression can turn `true && 1` into a valid Boolean value
and remove the evidence of an error. Any early evaluation must preserve
the facts needed to check the original expression. Fold using the checked
operand and result types. See [BUGS](../BUGS) T01–T04.

Report incompatible operands at the offending use. A failure in one use
must not invalidate an independently compatible use of the same constant.
Report missing required registry entries and broken graph references as
internal failures. Avoid repeating diagnostics while propagating a failed
child result. Defer literal range and precision checks to physical lowering.

## Verification cases

- Check a bare literal, a variable root and identity with no unnecessary
  registry lookup. Check a bound copy separately in the sublanguage.
- Check the shared sum in both root orders. Verify distinct copies of
  `3` bound to `fixed<8>` and `fixed<16>`, plus an unconstrained root.
  Repeat after cleanup to catch accidental merging.
- Evaluate `(2^100 + 1) - 2^100` (mathematical notation) before binding
  the result to `fixed<8>`. Expect exactly `1` without intermediate
  overflow or rounding.
- Share `1.5` between a fixed-point target and an explicit integer target.
  Only the integer use fails. Repeat in reverse order.
- Reject unequal concrete branch types even when the condition is
  constant. Check that the selected branch cannot hide an invalid operand.
- Reject `true && 1` before folding. Compare checked and folded results
  for mixed numeric constants and verify that empty arrays retain their
  element signature.

The [checker guide](type-checker.md) describes how callers receive root
signatures and check their use after intermediate
typing information has been discarded. Numeric family queries, arithmetic result widths
and overload ambiguity rules remain separate decisions.
