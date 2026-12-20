# Synchronization and guards

The [rewrite contract](../docs/concepts.md#what-a-rewrite-must-preserve)
motivates the agreed designs below. Synchronization gates an existing
validity signal. Aggregate completion determines that signal for an
aggregate and has separate timing semantics.

See [sync](../docs/values.md#wire-and-boolean-logic) for the implemented
operation and [the rewrite contract](../docs/concepts.md#symbolic-equivalence-and-synchronization)
for the conditions on future simplifications.

## Aggregate completion

The intended completion signal for an aggregate follows a Muller
C-element. When every component is valid, the output asserts. When
every component is neutral, the output returns to neutral. While concrete
inputs disagree, it holds its previous output.

| Phase | First component | Second component | Completion |
| --- | --- | --- | --- |
| Spacer | N | N | N |
| First datum arrives | V | N | N |
| Both data present | V | V | V |
| Second datum returns to neutral | V | N | V |
| Spacer restored | N | N | N |

The same pair (V, N) occurs twice with different outputs. The components
determine the aggregate data. The surrounding simulator owns the
completion detector's history and advances it as events occur. Treat
aggregate validity supplied to the arithmetic library as the **previous
completion state**. A read of the aggregate should not advance time.

### Uncertainty and instability at a C-element

For two inputs, agreement between one concrete input and the previous
output holds that output even when the other input is unknown or
unstable. If the concrete input opposes the previous output, the other
input can determine whether the output changes. The two inputs are
interchangeable.

| First | Second | Previous | Next |
| --- | --- | --- | --- |
| V | U | N | U |
| V | U | V | V |
| N | U | V | U |
| N | X | N | N |
| V | X | V | V |
| U | U | V | U |
| N | X | V | X |
| V | X | N | X |

For example, with N and X as inputs, a previous N cannot be driven to V
because one input is already N. A previous V could fall to N, so the
unstable input affects the result. These are completion rules for the
simulator, separate from wire constraint intersection and union.

## Transfer conditions

See [guard checking and transfer conditions](guards.md) for enabling rules.

## Guards on assignments

Arithmetic already supports [two-state source evaluation](../docs/evaluation.md#evaluate-a-synchronized-source)
and [per-alternative observations](../docs/actions.md#evaluate-synchronized-assignments).
The host still needs to lower guards and decide when to commit observations.

Fold a preceding wire guard into the **right-hand side** of each assignment
it controls. Leave the destination expression unchanged.

```text
[g]; x := y           →   x := sync(y, g)
[g]; buffer[i] := 7   →   buffer[i] := sync(7, g)
```

For a Boolean predicate `p`, use `sync(y, isTrue(p))`. A valid false
payload would otherwise satisfy a validity test.

[Action evaluation](../docs/actions.md#what-each-evaluator-does) gets
the writable reference from the destination and the value from the
source. This placement preserves the selected location even for a
dynamic index. The synchronized source retains the data signature and
depends on the guard even when the payload is constant.

Verify enabling and firing through both phases. A blocked transfer leaves
the destination untouched. Writing a spacer is a separate transition.

For aggregate payloads, verify that a later validity read observes the
gated signal without rewriting the members.

## Guard equivalence

One possible way to reason about equivalent CHP guard conditions uses
quantifier elimination. This remains unimplemented. Account for the
possibility of state insertion before applying HSE assumptions to CHP.
See [MIGRATION](../MIGRATION) for simulator and guard checks and [TODO](../TODO) for rewrite checks.
