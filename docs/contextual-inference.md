# Contextual type inference

Suppose one result feeds two comparisons. One compares against a signed
8-bit value and the other against a signed 16-bit value. Which width
should the result have? Each comparison gets its own conversion.

## Shared expressions

Take the unconstrained integer `200`. The two comparisons need different
representations of the same number.

| Use | Value after conversion |
| --- | --- |
| Original root | `200` |
| Compare with signed `fixed<8>` | `−56` after wrapping, with an overflow warning for a known constant |
| Compare with signed `fixed<16>` | `200` |

## Explicit conversions at each use

If the producer is a constant expression, the checker folds it once and
binds a separate copy at each use. If it is a runtime call, duplicating
the call could duplicate behavior. The checker keeps one producer and
inserts a `CAST` on each edge that needs a concrete encoding.

```text
read() ──┬── original root
         ├── CAST fixed<8>  ── comparison with narrow
         └── CAST fixed<16> ── comparison with wide
```

This works for equality, inequality, ternary branches, typed array elements
and structure fields. The
[implementation guide](implementation-details.md#inserting-implicit-casts)
explains how the checker edits the graph. A separate
[root conversion helper](type-checker.md#checking-a-root-in-the-sublanguage)
also allows same-radix conversions between concrete numeric scalars at assignment.

## Encoding and constancy

An unconstrained signature leaves the output encoding open. Constancy
answers a separate question about when the value is known. For a runtime
Boolean `flag`, the [ternary signature helper](types.md#infer-a-ternary-result)
illustrates the distinction. The checker keeps the selection in the graph.

| Expression | Inferred result |
| --- | --- |
| `flag ? 1 : 2` | `INTEGER` |
| `flag ? 1.0 : 2.0` | `REAL` |
| `flag ? true : false` | `BOOL` |
| `flag ? vdd : gnd` | `WIRE` |
| `flag ? 1 : 2.0` | Compiler error without an explicit cast |

The condition must be scalar Boolean. Its encoding imposes no constraint
on the branches. A concrete branch can supply a compatible target for the
other branch. Check both branches even when the condition is constant.
For `fixed<8> x` assigned `flag ? 1 : 2`, the destination supplies the
encoding at the assignment. Keep the selection unconstrained and cast
its result at that use.

## Numeric compatibility and diagnostics

For the rules governing arithmetic results, see
[numeric inference](numeric-inference.md). The rules below describe
binding when a destination encoding is already known.

Unconstrained integer and real operands require an explicit cast to mix.
Reject `1 + 2.0` and `1 == 1.0` before folding. A common concrete target
can accept both categories independently. For example, a `fixed<8>` array
can accept both `1` and `2.0` as elements.

`fixed` and `ufixed` are registered concrete types with width, offset
(default 0) and radix (default 2). Their signatures use `REAL` and a registry ID.
There is no unconstrained fixed-point kind. Floating point is not a
built-in type. An integer literal cannot bind implicitly to a future
floating-point target.

Explicit numeric casts suppress precision and overflow warnings.
For implicit binding of data and template parameters, warn when the constant
value and target details establish precision loss or overflow. This applies
to integer and real literals. Skip diagnostics that cannot be determined
from the available information. Keep the target signature.

The spacing between adjacent values is `radix^offset`. Divide the evaluated constant by that spacing.
A fractional result indicates precision loss. Check the scaled value
against the target's range before rounding. Emit one warning per binding,
combining precision loss and overflow when both apply.

For `N = radix^width`, the unsigned scaled range is `0` through `N - 1`.
Signed radix-complement values range from `-floor(N/2)` through
`ceil(N/2) - 1`. Multiply both endpoints by the spacing to obtain the
payload range. For example, `fixed<3,0,10>` spans −500 through 499 and
`fixed<2,0,3>` spans −4 through 4.

| Value | Target | Outcome |
| --- | --- | --- |
| `1.5` | `fixed<8,-1>` | Exact |
| `1.5` | `fixed<8>` | Rounds down to 1 |
| `3` | `fixed<8,1>` | Rounds down to 2 |
| `256` | `ufixed<8>` | Wraps to 0 |

With radix 10, `fixed<8,-1,10>` has spacing 0.1. A decimal literal such
as `0.1` is exactly representable there. The current `double` payload
can lose that distinction before binding. Avoid introducing additional
rounding when testing representability. After diagnosis, floor to the target grid and wrap using
radix complement on the bound copy. See the [compatibility table](types.md#contextual-numeric-literals).
