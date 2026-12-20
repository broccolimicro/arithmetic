# From an expression to a circuit update

The [quick start](../README.md#quick-start) computes `y = (x + 0) * 2`.
With `x = 5`, the answer is 10. In a circuit, we also need to know when
that answer is valid, which storage it updates and whether a rewrite
changes when the circuit can proceed. The [architecture guide](architecture.md)
walks through the example and maps each step to the source.

[Design decisions and invariants](decisions.md) is the single source of
truth for the library's rules, including agreed work marked **Pending**.
The guides explain current behavior.

## Follow the computation

1. **Build the graph.** [Expressions](expressions.md) explains how a root
   points to a literal, a variable or a computation shared by several uses.
2. **Choose the types.** The quick start evaluates values directly.
   A compiler substitutes parameters and [checks every live root](type-checker.md)
   together. The checker can fold a whole computation into one operand.
3. **Decide whether to simplify.** Removing `+ 0` keeps the dependency on
   `x`. Replacing `x * 0` with zero can remove it. Read [design concepts](concepts.md)
   for why that matters and [rewriting](rewriting.md) for the limits of cleanup.
4. **Read the inputs.** [Evaluation](evaluation.md) returns the computed
   value and, for a writable expression such as `y`, its location.
   [Values](values.md) explains how to distinguish a valid zero from a spacer.
5. **Record the write.** The [actions guide](actions.md) shows how each action reads the current snapshot
   and collects pending assignments. The simulator chooses an alternative
   and applies the writes. The [state guide](state.md) explains how
   partial writes and competing assignments interact.

## Connect a compiler

The [integration examples](integration.md) show how a host supplies a graph,
registry and caller. Follow a specific decision through the compiler below.

| Question | Guide |
| --- | --- |
| What does a declaration like `fixed<8>` mean? | [Types and templates](types.md) |
| Which overload runs for `foo<8>(flag)`? | [Call resolution](call-resolution.md) |
| How wide is the sum before assignment? | [Numeric inference](numeric-inference.md) |
| What if two destinations require different encodings? | [Contextual inference](contextual-inference.md) |
| Where did the checker store IDs, conversions and cached signatures? | [Implementation details](implementation-details.md) |

For simulator integration, start with [two-state evaluation](evaluation.md#evaluate-a-synchronized-source)
and [synchronized assignments](actions.md#evaluate-synchronized-assignments).
[MIGRATION](../MIGRATION) lists the remaining guard lowering and firing checks.

The [coverage table](type-checker.md#operation-coverage) describes what
works today. [Proposals](../proposals/README.md) collect agreed designs awaiting
implementation, including [partial numeric folding](../proposals/numeric-folding.md),
and questions still under discussion.

## Maintain the library

Use [Development](development.md) to build, test and trace an operator.
For changes since `develop`, read [MIGRATION](../MIGRATION). Check
[BUGS](../BUGS) for observed discrepancies, [TODO](../TODO) for remaining
work and [proposals](../proposals/README.md) for pending designs and open questions.
