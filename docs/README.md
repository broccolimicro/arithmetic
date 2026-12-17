# Arithmetic guides

Try the [runnable example](../README.md#quick-start) first. It computes
`y = (x + 0) * 2` and records the write to `y`. The
[architecture guide](architecture.md) follows the same example through
the library and maps each component to its source.

## Build and run an expression

1. [Expressions](expressions.md) shows how to build a graph, share a
   computation and substitute parameters.
2. [Type checking](type-checker.md) explains when to check a graph, which
   operations work today and why the root can change.
3. [Evaluation](evaluation.md) shows how to supply inputs and use the
   returned value or its writable location.
4. [Rewriting](rewriting.md) covers simplification, custom rules and
   checking that a rewrite preserves behavior.

## Simulate a circuit

Start with [design concepts](concepts.md) if you're wondering why a valid
zero differs from a neutral signal or why a guard can resolve uncertainty.

| Task | Guide |
| --- | --- |
| Interpret a signal or combine constraints | [Values and signal states](values.md) |
| Track variables, partial writes and interference | [States and regions](state.md) |
| Evaluate simultaneous assignments or select an alternative | [Actions](actions.md) |

## Connect a compiler

- [Integration](integration.md) shows how to supply storage and execute a host function.
- [Types and templates](types.md) explains signatures, declarations and the registry interface.
- [Contextual inference](contextual-inference.md) follows one value into two different encodings.
- [Numeric inference](numeric-inference.md) describes planned arithmetic widths, shifts and assignment conversions.
- [Call resolution](typeset-proposal.md) explains overload selection, receivers and planned tuple results.
- [Implementation details](implementation-details.md) shows where to find IDs and how checking changes operands.

## Maintain the library

Use the [development guide](development.md) to build, test and debug.
Check [SEMANTICS](../SEMANTICS) when migrating from `develop`,
[BUGS](../BUGS) for known discrepancies and [TODO](../TODO) for planned work.

See the [type system refactoring proposal](../proposals/type-system-refactoring.md)
for proposed ownership boundaries and the review sequence.
