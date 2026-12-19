# Concrete division and remainder

The [checker table](../docs/type-checker.md#inferring-one-operation)
covers existing unconstrained division and remainder. The rules below
are agreed for concrete encodings. Runtime behavior at zero remains open.
Use the [checked input signatures](../docs/evaluation.md#input-encodings)
in both evaluators.

## Numeric categories

Reserve integer literal binding to concrete real encodings for fixed
point. If floating point is introduced, distinguish it before accepting
implicit integer bindings. Require an explicit conversion to floating point.

## Division and remainder

Integer division produces an integer quotient. For fixed-point division,
use the finer input resolution and bound the quotient over nonzero
divisors. Apply the numeric conversion rounding policy where approximation
is necessary. Integer remainder magnitude is less than the divisor's
magnitude. Diagnose a known zero divisor. Verify runtime zero handling
against circuit semantics before adopting instability as the result.
