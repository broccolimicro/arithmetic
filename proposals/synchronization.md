# Synchronization and guards

The [rewrite contract](../docs/concepts.md#what-a-rewrite-must-preserve)
motivates the agreed designs below. Synchronization gates an existing
validity signal. Aggregate completion determines that signal for an
aggregate and has separate timing semantics.

## Generalizing beyond zero

Consider simplifying `(a * b) / a` to b where cancellation is valid.
The output must still wait for a. A wire expression such as
`isValid(a) & isValid(b)` describes a condition but returns a wire and
loses b's payload. Pairing that condition with b as separate roots works
only if every consumer knows to use both. A nested expression normally
consumes one operand.

The planned first-class operator `sync(a, b)` takes two ordered operands.
Copy the payload and signature of `a`, discard its writable reference
and change only its validity. Implicitly convert `b` to a wire using
the [validity conversion](../docs/concepts.md#converting-data-to-wires).

```text
isValid(sync(a, b)) = isValid(a) & wireOf(b)
```

Use the ordinary wire gate in both evaluators. No previous output or
assignment phase is needed. For a valid 7 and guard sequence N, V, N,
the result has validity N, V, N and retains the payload 7 throughout.
A valid Boolean false on the right supplies V. Use `isTrue` when the
predicate itself must hold.

Do not distribute inversion over both operands. With valid `a` and
neutral `b`, inverting the result gives V, while AND of the inverted
inputs gives N. Check U and X against the wire gate, including W01 in
[BUGS](../BUGS). A rewrite must still preserve the original operation’s
state behavior. For example, current wire AND gives V for V and U,
whereas multiplying zero by an unknown integer gives U.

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
gated signal without rewriting the members. The current `wireOf`
recomputes completion from members (W04), so setting the container
state alone cannot guarantee this.

## Early output

One option is a pragma selecting a circuit designed for early output.
Compare both arrival orders and reset before allowing a controlling
input to bypass a dependency. See the [signal model](../docs/concepts.md).

## Guard equivalence

One possible way to reason about equivalent CHP guard conditions uses
quantifier elimination. This remains unimplemented. Account for the
possibility of state insertion before applying HSE assumptions to CHP.
See [TODO](../TODO) sections 1–3 for the guard and rewrite checks.
