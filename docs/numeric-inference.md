# Numeric inference

The checker infers intermediate widths before it knows the destination.
Concrete arithmetic requires a common radix. The checker also handles
[unconstrained arithmetic](type-checker.md#inferring-one-operation).
For [mixed arithmetic](#mixed-arithmetic), the checker uses literal values
and temporary bounds alongside concrete encodings.

## Temporary numeric ranges

For `flag ? 1000 : 2000`, the checker infers an unconstrained integer
and records the inclusive interval `[1000, 2000]`. The flag selects a value
at runtime. It contributes no width. A nested choice with `-10` extends
the interval to `[-10, 2000]`. Both choices keep the same type.

A `Range` stores inclusive integer bounds, an offset and a common factor of the possible step counts.
Multiply each endpoint by `radix^offset` to recover the value. Integers
use offset zero, so even `INT64_MAX` has exact bounds.

Before a concrete operand supplies a radix, the checker uses decimal
steps. For `flag ? 0.125 : -1.75`, it aligns the branches at offset −3.
The stored bounds are −1750 and 125, representing −1.75 through 0.125.
The checker keeps the finer offset even when a later branch extends
the interval to a whole number. Nonfinite values and step counts that
overflow during alignment give unknown bounds.

Folded literals follow the same rules. Identity and `sync` forward the first input’s range.
If either branch has unknown bounds, the choice does too. Other
runtime computations currently have unknown bounds. Concrete inputs
continue to use their full encoding range, even for a known payload.

A bounded runtime choice still waits for its condition.

## Mixed arithmetic

For `uint<8> x`, both `x + 1000` and `1000 + x` request an eleven-bit
result from the family of `x`. The literal stays 1000 throughout checking
and evaluation. Converting it to eight bits first would change it to 232.

| Expression | Possible values | Result |
| --- | --- | --- |
| `x + 0` | 0 through 255 | `uint<8>` |
| `x + 1` | 1 through 256 | `uint<9>` |
| `x - 1` | −1 through 254 | `int<9>` |
| `x + (flag ? 1000 : 2000)` | 1000 through 1255 or 2000 through 2255 | `uint<12>` |
| `x * 2` | Even values from 0 through 510 | `uint<10>` |

Sums and differences use the actual literal endpoints. For multiplication,
division and remainder, first find the smallest width covering the open
input on its grid, then apply the usual encoding rules. For example,
the literal 2 needs two binary digits. The product rule adds those two
digits to eight even though the actual product fits in nine.
An integer literal has offset zero. A negative lower bound requires a
signed input. The checker uses at least one digit, including for zero.

A real literal needs a concrete fixed-point operand. Treat its shortest
round-trip decimal as a fraction and find the fewest fractional digits
needed in the concrete radix. In binary, 0.25 needs two fractional bits.
Decimal 0.1 needs one decimal digit and has no finite binary encoding.
Use an explicit cast to choose where to round. This policy cannot recover
source digits already lost during parsing or folding.

The checker requires a cast when it cannot establish bounds and spacing.
Integer choices use unit spacing. For real choices the checker aligns
branch step counts and takes their greatest common divisor. For example,
0, 0.125 and 1 give 0, 125 and 1000 thousandths. Dividing by 125 gives
0, 1 and 8 eighths, so a binary consumer needs three fractional bits.
Replacing 0.125 with 0.1 leaves the endpoints unchanged but requires a
cast for binary arithmetic. A decimal consumer can use either choice.
Scaled bounds must fit signed 64-bit step counts. Signature-only inference has no values or ranges and
cannot size mixed operands.


## Division and remainder

Integer division truncates toward zero. The remainder takes the dividend's
sign, so `-7 / 3` gives `-2` and `-7 % 3` gives `-1`. A signed eight-bit
dividend divided by a signed eight-bit divisor needs nine signed bits
because `-128 / -1` gives 128.

A fixed-point operand makes the quotient fixed point. For input offsets
`i` and `j`, floor the quotient at offset `o = min(i, j)`. At quarter-step
resolution, `-1 / 3` gives `-0.5`. Both evaluators use the input grids
even when the payloads happen to be whole integers. For an unbound real
literal, division uses both the step count and offset from the same
range conversion as inference. Recomputing the count from the floating-point
payload can move the quotient across a rounding boundary.

The smallest nonzero divisor has magnitude one divisor step. In output
steps, dividing by it shifts the dividend's digit indices by `i - j - o`
positions. Start with the dividend width plus that shift, with at least
one digit in the final result. A signed divisor can require another digit
when negating an unsigned dividend or an even-radix signed minimum.
For signed odd-radix dividends, a negative shift can also require one
extra digit when flooring past the negative endpoint.

Remainder accepts integers only. Its magnitude never exceeds the dividend
magnitude and is strictly less than the divisor magnitude. Use the smaller
input width after allowing a sign digit for an unsigned divisor when the
dividend is signed.

The checker rejects known zero divisors. A runtime zero divisor
reports an error and returns an unstable value for both operations.

## Fixed-point inverse

For an input of width `w` and offset `o`, `inv(x)` requests width `w + 1`
in the input family, preserving radix and signedness. The offset is
`1 - w - o` for signed binary and `-w - o` otherwise. For example,
signed binary `fixed<8,-2>` yields `fixed<9,-5>`.

Folding and runtime evaluation both use `inv(Value)`. For an input
of `k` steps with offset `i` and output offset `o`, the result in output
steps is `floor(radix^(-i-o) / k)`. Recovering the integer step count
before division avoids flooring an exact decimal reciprocal one step
too low. The calculation still uses host floating-point precision.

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

### Zero input

The checker rejects a known zero. At runtime, either sign of zero reports
division by zero and produces X with the checked reciprocal signature.

## Why the carry matters

Suppose `a`, `b` and `result` are unsigned eight-bit integers.

```text
result = (a + b) >> 1
```

For `a = b = 200`, the sum is 400 and the answer is 200. Computing the
sum in eight bits would give 144 and an answer of 72. Infer the sum
bottom-up with nine bits, even though the destination needs only eight.

The enclosing language supplies the destination at [root checking](type-checker.md#checking-a-root-in-the-sublanguage).
See [precision analysis](../proposals/numeric-lowering.md) for possible optimizations.

## Inferring a result

A concrete numeric signature identifies a registered type. Its encoding
fields describe the grid of representable values when available. An expression may produce only
a subset of that range. The checker uses the encoding range for concrete operands.

For radix `r` and offset `o`, adjacent values differ by `r^o`. Start
with the [representable endpoints](contextual-inference.md#numeric-compatibility-and-diagnostics)
for each concrete operand. Choose the resolution, then a width and
signedness that can represent both output endpoints. The examples below
use binary encodings.

| Operation | Resolution and range | Example |
| --- | --- | --- |
| Addition | Use the finer input spacing. Add the lower bounds and the upper bounds separately. Allow for carry. | `uint<8> + uint<16> → uint<17>` |
| Subtraction | Use the finer spacing. Subtract the largest right value from the smallest left value and vice versa. | `uint<8> - uint<8> → int<9>` |
| Negation | Preserve spacing. Negate and exchange the endpoints, allowing for the most negative input. | `-int<8> → int<9>` |
| Multiplication | Sum widths and offsets across all operands. | `fixed<8,-2> * fixed<8,-3> → fixed<16,-5>` |
| Ordering and sign tests | Compare numeric values and return a scalar Boolean. | `x < y`, `ltz(x)` |

Promote mixed signed and unsigned operands to a sufficient signed range.
For example, `int<8> + uint<8>` spans −128 through 382 and requires ten
signed bits. Different radices require an explicit cast. For operands
with different offsets, count the digits needed to align their grids
before adding the carry. Thus `fixed<8,-2> + fixed<8,-3>` fits in
`fixed<10,-3>`.

### Addition

For one `ADD`, the checker aligns all concrete operands to the finest
spacing and adds their lower and upper endpoints separately. It chooses
the smallest width that covers both sums. Four unsigned eight-bit
operands span 0 through 1020, so their sum needs ten bits. Widening by
one bit at each step would allocate eleven. Nested operations still
infer their own intermediate types.

The result is signed if any operand is signed and fixed point if any
operand is fixed point. The first concrete operand selects the registry family.
A single operand retains its type. For multiple operands the checker
requests one specialization after sizing the complete sum.

To handle very wide encodings exactly, the checker stores endpoint
contributions as coefficients of radix powers. It carries between
occupied positions and skips empty gaps. This computes a width without
materializing the full values. Evaluation still uses finite payloads.

### Subtraction

A single `SUBTRACT` computes `a - b - c` by subtracting every later
operand from the first. To find the minimum, subtract the largest
possible values of `b` and `c` from the smallest possible `a`. To find
the maximum, subtract their smallest values from the largest `a`.

For three unsigned eight-bit inputs the range is −510 through 255,
so the result needs ten signed bits. As with addition, the checker
uses the finest spacing and resolves the whole result once through
the first concrete operand's family. A one-input `SUBTRACT` preserves the input.
Unary minus uses `NEGATION`.

### Multiplication

For concrete factors of the same radix, sum their widths and offsets.
The result is signed if any factor is signed and fixed point if any
factor is fixed point. Resolve once through the first concrete operand's family.
A single operand retains its type.

No extra carry digit is needed. For example, the largest positive
product of two signed eight-bit integers is `(-128) × (-128) = 16384`.
That exceeds the signed fifteen-bit maximum by one and fits in sixteen
bits. More generally, a factor of width `w` in radix `r` has magnitude
below `r^w` in units of its spacing. A signed factor has magnitude at
most half that bound. With two or more factors, the product therefore
fits the summed width even for odd radices. This width can be larger
than the minimum.

### Negation

The checker preserves an unconstrained integer or real. A concrete
operand keeps its numeric kind, offset and radix. The result is signed.

- A signed even-radix encoding has one extra negative value. Negating
  `int<8>` must accommodate 128, so the checker requests `int<9>`.
- A signed odd-radix encoding has symmetric endpoints. Three signed
  base-three digits cover −13 through 13, so the original type suffices.
- An unsigned operand needs one additional digit for the signed result.
  Negating `uint<8>` must accommodate −255.

For widening, the checker calls `resolveNumeric` with the input type ID
and the requested encoding. An unavailable specialization produces a
compiler error. A missing registry or an inconsistent result is an internal
failure. The inferred width can exceed the evaluator's storage. Negating
`INT64_MIN` still reports integer overflow during folding or simulation.

### Choosing a type family

On initial inference, use the ID of the **leftmost concrete numeric operand** to ask the host
for a specialization supporting the inferred encoding. The registry can distinguish families with
identical encodings and select a signed counterpart for subtraction.
For a checked operation, the [agreed ownership rules](type-checker.md#signature-ownership)
retain the family through sorting. If a checked commutative operation
needs a new encoding, use the previous result ID as the family argument
to [numeric specialization](call-resolution.md#numeric-specialization). Both sorting and
family preservation use `Operation::isCommutative()`. For example,
sorting `y + x` into `x + y` keeps the family of `y` on recheck.

When all operands are unconstrained, retain their common unconstrained
kind. Mixing unconstrained integers and reals requires an explicit cast.
A runtime condition in `flag ? 1 : 2` leaves the result an unconstrained
integer. It does not make the expression constant.

## Scalar digit selection

Use `digit(value, position)` to read one digit of a concrete integer or
fixed-point scalar. Position zero reads the least significant stored digit.
The result is a read-only unsigned integer of width one and offset zero
in the input radix. Even in binary the result is numeric.

For a three-digit decimal encoding with offset −1, 12.3 occupies 123
steps. Positions 0, 1 and 2 return 3, 2 and 1. The signed value −12.3
uses radix complement and occupies the stored pattern 877. Its digits
are 7, 7 and 8 in the same order.

The position may be any scalar integer. Known positions outside the
stored width fail checking. A runtime position outside that width produces X.

## Shifts

A shift moves digits in the radix of a concrete integer or fixed-point
scalar. The encoding stays unchanged. Cast a literal first to specify it.
Left shifts multiply by a radix power and wrap to the original width.
Right shifts divide by that power and floor to the original grid.

For example, shifting 12.3 left once in three decimal digits with offset
−1 gives 23.0. Shifting −1.1 right once on that grid gives −0.2.
In binary, shifting −1.5 right once on a signed grid with half steps gives
−1.0. A count at least as large as the width gives zero except for a
negative signed right shift, which gives one negative step.

The count must be a scalar integer. Reject a known negative count at
compile time. A negative count encountered at runtime produces X.

Constant and variable counts must agree. For `uint<8> x = 200` and `n = 1`:

| Expression | Value |
| --- | --- |
| `x << 1` or `x << n` | 144 |
| `cast<uint<9>>(x) << 1` | 400 |
| `cast<uint<9>>(x << 1)` | 144 |

**Widen before shifting** to retain the high bit. A later cast cannot
recover it.

## Assignment conversions

At assignment, `checkRoot` converts concrete numeric scalars of the same
radix, including narrowing and conversion to unsigned. It issues [loss diagnostics](contextual-inference.md#numeric-compatibility-and-diagnostics)
when available information establishes loss. Explicit numeric casts
suppress those warnings. Keep cross-radix and user-defined conversions
explicit. These rules apply at a destination. They do not relax overload
matching or turn Boolean and wire values into numeric operands.

Materialize each required runtime conversion as a cast at its use.

## Retaining a checked encoding

For unsigned eight-bit `x`, `(((x + x) + x) + x)` initially needs eleven
bits under nested inference. Cleanup and rechecking retain those eleven
bits. Fresh inference on the flat sum requires only ten. The largest sum is 1020,
which fits in ten bits. But shifting 1020 left by one gives 2040 in
eleven bits and 1016 in ten. The shift observes the original width.

[The regression test](../tests/cache.cpp) checks the retained width
without consulting a registry. The [narrowing proposal](../proposals/numeric-lowering.md)
covers deliberate changes to intermediate encodings.
