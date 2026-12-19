# Concrete division, remainder and inverse

The [checker table](../docs/type-checker.md#inferring-one-operation)
covers existing unconstrained division and remainder. The rules below
are agreed for concrete encodings. Runtime behavior at zero remains open.
Use the [checked input signatures](../docs/evaluation.md#input-encodings)
in both evaluators.

## Numeric categories

Reserve integer literal binding to concrete real encodings for fixed
point. If floating point is introduced, distinguish it before accepting
implicit integer bindings. Require an explicit conversion to floating point.

## Division and inverse

Integer division produces an integer quotient. For fixed-point division,
use the finer input resolution and bound the quotient over nonzero
divisors. Apply the numeric conversion rounding policy where approximation
is necessary. Integer remainder magnitude is less than the divisor's
magnitude. Diagnose a known zero divisor. Verify runtime zero handling
against circuit semantics before adopting instability as the result.

### Fixed-point inverse

Widen the result by one radix digit. Keep the input radix and signedness.
Choose the finest output spacing that accommodates the largest reciprocal
magnitude on both sides of zero. Floor inexact reciprocals to that grid.
Every representable nonzero input then has a nonzero result.

The input encoding determines the output grid. Flooring is part of
`INVERSE` itself. Do not insert a separate `CAST` for this rounding.
Folding, evaluation and rewriting must preserve the point where it occurs.
For `fixed<8,-2> x = 3`, `inverse(x)` yields 10/32 in `fixed<9,-5>`,
so `inverse(x) * 3` yields 30/32. Simplifying the product to 1 would
discard the rounding step.

| Input with width `w` and offset `o` | Output width | Output offset |
| --- | --- | --- |
| Unsigned, any radix | `w + 1` | `-w - o` |
| Signed, binary | `w + 1` | `1 - w - o` |
| Signed, radix 3 or greater | `w + 1` | `-w - o` |

For example, `ufixed<8,-2>` becomes `ufixed<9,-6>`. The reciprocal of
0.25 fits exactly at 4. The reciprocal of 63.75 rounds down to 1/64.

**Why signed binary shifts the offset by one.** A signed binary input
has spacing `2^o` and maximum magnitude `2^(w-1+o)`, attained at the
negative endpoint. Its nonzero reciprocals therefore have magnitudes
from `2^(1-w-o)` through `2^(-o)`. Use the lower bound as the output
spacing. The upper bound then needs `2^(w-1)` steps. A signed output
of width `w + 1` has step indices from `-2^w` through `2^w - 1`.
One finer binary position would require positive index `2^w`, just
outside that range. The same rule works for a one-bit signed input,
whose only nonzero value is negative.

For `fixed<8,-2>`, the result is `fixed<9,-5>` with spacing 1/32.

| Input | Exact reciprocal | After flooring |
| --- | --- | --- |
| −32 | −1/32 | −1/32 |
| −0.25 | −4 | −4 |
| 0.25 | 4 | 4 |
| 31.75 | 4/127 | 1/32 |

**Other radices.** With spacing `r^(-w-o)`, the largest reciprocal
requires `r^w` steps. Unsigned outputs have room for this. For signed
radix complement with `r >= 3`, the positive limit
`ceil(r^(w+1) / 2) - 1` also reaches that index. The negative side
has at least as much room. Every input magnitude is less than
`r^(w+o)`, so the reciprocal magnitude exceeds one output step.
For example, `fixed<3,0,10>` becomes `fixed<4,-3,10>`. Using the
binary offset adjustment here would round the reciprocal of 499 to zero.
