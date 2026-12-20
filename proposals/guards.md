# Guard checking and transfer conditions

## Enabling a data transfer

For concrete inputs in the single-spacer encoding, let G mean that the
preceding guards hold. Let D and S be the validity bits of the destination
and source. An ordinary transfer is enabled by

```text
G AND ((NOT D AND S) OR (D AND NOT S))
```

The phase test is exclusive OR. It identifies the normal transitions
between spacer and data. When G holds, the payloads also matter.

| Destination | Source | Interpretation |
| --- | --- | --- |
| N | N | Vacuous |
| N | Valid | Write data |
| Valid | N | Return to spacer |
| Valid | Same valid data | Vacuous |
| Valid | Different valid data | Instability risk from bypassing the spacer. Model the attempted change as X. |

For example, replacing a valid dual-rail false with true changes two
rails. The transition can pass through a transient codeword and glitch.
The phase test alone cannot distinguish this case from rewriting the
same data. The rule applies to the single-spacer model in the [concepts guide](../docs/concepts.md#delay-insensitive-encoding).

## Guard observations

Implement the [agreed observation policy](../docs/decisions.md#net-ends-and-guards)
in `passesGuard` and `Operation::propagate`. The [Boolean helper](../docs/concepts.md#how-the-simulators-check-a-guard)
combines constraints from all passing cubes. Arithmetic can track participation
directly on the expression graph.

1. Start at the passing root. Record a bare variable directly (G01).
2. Track which results contributed to the required phase separately from
   their evaluated values. Skip unselected operations, including their
   descendants unless another participating path reaches them.
3. For wire OR at V, follow every passing input. At N, follow all inputs.
   For wire AND at N, follow every controlling N. At V, follow all inputs.
   Wire NOT reverses the required phase.
4. Combine observations by variable ID in one action. Check the action
   against the global state before applying it in tests.

Exercise both passing inputs of `[a | b]`, the conflicting write in
`[a | ~a]` (G02) and the unselected branches in G03. Compare guard
status, the action and both states after intersection. Include a shared
subexpression reached from a passing and a nonpassing branch.

This walk starts after the pass decision. Investigate shared unknowns
in forward evaluation separately (R10, R11).
