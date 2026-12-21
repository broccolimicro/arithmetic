# Open proposals

[Design decisions and invariants](../docs/decisions.md) governs every proposal.
Record accepted rules there immediately, even while implementation is pending.
Use this directory for open questions and implementation plans. Retire completed
plans after documenting verified behavior in the [guides](../docs/README.md).
[TODO](../TODO) tracks the work and [BUGS](../BUGS) records discrepancies.

[MIGRATION](../MIGRATION) tracks the steps that belong to Bok callers.

| Question | Proposal |
| --- | --- |
| How should future floating-point types bind literals? | [Numeric operators](numeric-operators.md) |
| How should the simulator distinguish transfers, vacuous writes and glitches? | [Guards](guards.md) |
| When may cleanup and matching reorder or regroup operands? | [Operator properties](operator-properties.md) |
| How can folding and simulation share operator behavior? | [Evaluation](evaluation.md) |
| When can cleanup replace typed arithmetic inputs with a literal? | [Numeric constant folding](numeric-folding.md) |
| How do qualified calls and casts use the same lookup as fields? | [Unified lookup and calls](unified-lookup.md) |
| How should the host handle template binding and custom operators? | [Registry extensions](registry.md) |
| How do bottom-up narrowing and top-down precision analysis differ? | [Numeric narrowing and lowering](numeric-lowering.md) |
| How should the host lower guards and track aggregate completion? | [Synchronization and guards](synchronization.md) |

When a proposal lands, update the owning guide and retire the completed
plan. Keep any unresolved choices here.
