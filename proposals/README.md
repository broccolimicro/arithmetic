# Open proposals

Start with the [guides](../docs/README.md) for current behavior and agreed
semantics. These proposals explore how to close the remaining gaps.
[TODO](../TODO) tracks the work and [BUGS](../BUGS) records observed failures.

| Question | Proposal |
| --- | --- |
| When may cleanup and matching reorder or regroup operands? | [Operator properties](operator-properties.md) |
| How can folding and simulation share operator behavior? | [Evaluation](evaluation.md) |
| How can checking specialize a template in one traversal? | [Template bindings](template-bindings.md) |
| How should the checker handle multiple outputs and custom operators? | [Registry extensions](registry.md) |
| How do bottom-up narrowing and top-down precision analysis differ? | [Numeric narrowing and lowering](numeric-lowering.md) |
| How could an expression carry a guard through a rewrite? | [Synchronization and guards](synchronization.md) |

When a proposal lands, update the owning guide and retire the completed
plan. Keep any unresolved choices here.
