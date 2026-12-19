# Guard checking and transfer conditions

## Truthiness

The [value helper](../docs/values.md#validity-and-truthiness) and
[guard examples](../docs/actions.md#guards-and-selection) show what
the evaluator accepts today. Decide whether checked `isTrue(x)` requires
a scalar Boolean or also accepts numeric and wire inputs. Preserve N,
U and X and distinguish valid false from validity. Test both evaluators,
rejected inputs and registered versus unconstrained wire results.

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

Decide whether a passing OR guard can resolve both inputs when either
alone suffices. Compare the [HSE observation](../docs/concepts.md#what-an-or-guard-tells-the-observer)
with the consequences of learning only the necessary information.
