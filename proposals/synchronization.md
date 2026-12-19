# Synchronization and guards

The [rewrite contract](../docs/concepts.md#what-a-rewrite-must-preserve)
motivates the agreed designs below. The location of the previous phase
for nested synchronization remains open.

## Generalizing beyond zero

Consider simplifying `(a * b) / a` to b where cancellation is valid.
The output must still wait for a. A wire expression such as
`isValid(a) & isValid(b)` describes a condition but returns a wire and
loses b's payload. Pairing that condition with b as separate roots works
only if every consumer knows to use both. A nested expression normally
consumes one operand.

The planned first-class operator `sync(data, dependency)` takes exactly
two operands. It carries the first operand's payload and synchronizes
with the second operand's validity. Thus `sync(b, a)` and
`sync(b, isValid(a))` mean the same thing. Operand order matters because
the first operand supplies the payload and, when addressable, the location.

The validity signal follows Muller C-element semantics. Wire inversion
obeys `~sync(a, b) = sync(~a, ~b)`.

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

## Folding guards into destinations

A guard wire g preceding an assignment can be carried by the destination.

```text
[g]; x := y    →    sync(x, g) := y
```

The destination still identifies x. The dependency on g belongs to the
decision to fire the write, including when y is constant. For a Boolean
predicate p, use `isTrue(p)` as the guard wire so a valid false payload
does not enable the write.

The goal is to carry synchronization through the expression graph wherever
a guard controls a subsequent assignment. This is planned behavior.
[Action evaluation](../docs/actions.md#what-each-evaluator-does) currently takes
only the reference from the destination, and guard construction looks at
the sources. Both paths need to account for destination dependencies.

## Where the previous phase lives

Can the simulator implement `sync` without additional state per node?
When the inputs disagree, the C-element holds its previous output.
Identify where to read that phase for nested expressions and writable
destinations. Trace a synchronized constant through return to spacer.
A permanently valid input could prevent reset.

## Early output

One option is a pragma selecting a circuit designed for early output.
Compare both arrival orders and reset before allowing a controlling
input to bypass a dependency. See the [signal model](../docs/concepts.md).

## Guard equivalence

One possible way to reason about equivalent CHP guard conditions uses
quantifier elimination. This remains unimplemented. Account for the
possibility of state insertion before applying HSE assumptions to CHP.
See [TODO](../TODO) sections 1–3 for the guard and rewrite checks.
