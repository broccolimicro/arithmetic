# Guard checking and transfer conditions

## Truthiness

**Agreed, pending checker implementation.** Restrict checked `isTrue(x)`
to scalar Boolean and wire inputs. Reject numeric inputs, arrays,
structures and terms before folding. Use an explicit comparison or
Boolean conversion for numbers. The [value helper](../docs/values.md#validity-and-truthiness)
remains available for unchecked evaluation.

After validating the input, reuse the output rule for `isValid(x)`.
Test unconstrained `WIRE` without a registry and registered scalar wire
for concrete inputs. Compare both evaluators on true, false, asserted
wire, N, U and X. In particular, a valid false Boolean must block the
[guard](../docs/actions.md#guards-and-selection) even though its validity
wire is asserted.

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
