# Synchronization and guards

The [synchronization contract](../docs/concepts.md#generalizing-beyond-zero)
defines what `sync(data, dependency)` must preserve. Its implementation
and use in guard lowering still need validation.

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
