# Open numeric questions

[Division and remainder](../docs/numeric-inference.md#division-and-remainder)
currently diagnose a runtime zero divisor and return an unstable value.
Verify this behavior against circuit semantics before settling it.
The [inverse rule](../docs/numeric-inference.md#zero-input) uses a maximum
that no nonzero input can produce. Ordinary division can reach its maximum.

## Numeric categories

Reserve integer literal binding to concrete real encodings for fixed
point. If floating point is introduced, distinguish it before accepting
implicit integer bindings. Require an explicit conversion to floating point.
