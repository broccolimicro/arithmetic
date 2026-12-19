# Open proposals

Start with the [guides](../docs/README.md) for implemented behavior and its
physical motivation. These proposals contain agreed designs awaiting
implementation and open questions. An agreed rule stays here until its
implementation is verified.
[TODO](../TODO) tracks the work and [BUGS](../BUGS) records observed failures.

Start with the [six review sections](questions.md). Compare recommendations
with [established decisions](../docs/decisions.md) before changing a contract.

| Question | Proposal |
| --- | --- |
| How should concrete division and inverse round? | [Numeric operators](numeric-operators.md) |
| Which predicates and transfers can fire? | [Guards](guards.md) |
| When may cleanup and matching reorder or regroup operands? | [Operator properties](operator-properties.md) |
| How can folding and simulation share operator behavior? | [Evaluation](evaluation.md) |
| When can cleanup replace typed arithmetic inputs with a literal? | [Numeric constant folding](numeric-folding.md) |
| How should the checker handle multiple outputs and custom operators? | [Registry extensions](registry.md) |
| How do bottom-up narrowing and top-down precision analysis differ? | [Numeric narrowing and lowering](numeric-lowering.md) |
| How could an expression carry a guard through a rewrite? | [Synchronization and guards](synchronization.md) |

When a proposal lands, update the owning guide and retire the completed
plan. Keep any unresolved choices here.
