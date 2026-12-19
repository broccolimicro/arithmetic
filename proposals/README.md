# Open proposals

[Design decisions and invariants](../docs/decisions.md) governs every proposal.
Record accepted rules there immediately, even while implementation is pending.
Use this directory for open questions and implementation plans. Retire completed
plans after documenting verified behavior in the [guides](../docs/README.md).
[TODO](../TODO) tracks the work and [BUGS](../BUGS) records discrepancies.

The [six review sections](questions.md) give context for accepted decisions.

| Question | Proposal |
| --- | --- |
| How should division and remainder handle runtime zero? | [Numeric operators](numeric-operators.md) |
| Which predicates and transfers can fire? | [Guards](guards.md) |
| When may cleanup and matching reorder or regroup operands? | [Operator properties](operator-properties.md) |
| How can folding and simulation share operator behavior? | [Evaluation](evaluation.md) |
| When can cleanup replace typed arithmetic inputs with a literal? | [Numeric constant folding](numeric-folding.md) |
| How should the checker handle multiple outputs and custom operators? | [Registry extensions](registry.md) |
| How do bottom-up narrowing and top-down precision analysis differ? | [Numeric narrowing and lowering](numeric-lowering.md) |
| How could an expression carry a guard through a rewrite? | [Synchronization and guards](synchronization.md) |

When a proposal lands, update the owning guide and retire the completed
plan. Keep any unresolved choices here.
