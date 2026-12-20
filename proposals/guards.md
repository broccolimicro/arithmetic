# Guard checking and transfer conditions

The simulator must decide whether a pending write can fire. Arithmetic
already [evaluates synchronized sources](../docs/actions.md#evaluate-synchronized-assignments).
A pending write alone does not establish that the guard passed. In
particular, a blocked source and a genuine return to spacer can both
appear neutral. Keep the guard condition available when testing enablement.
See W06 in [BUGS](../BUGS) and the simulator checklist in [MIGRATION](../MIGRATION).

## Enabling a data transfer

The table covers stable requests. An unstable assignment is always
nonvacuous because another glitch may propagate.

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
