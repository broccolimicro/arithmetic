# Numeric inference

The checker infers intermediate widths before it knows the destination.
It implements negation, addition, subtraction and multiplication on
concrete operands of one radix. It also handles [unconstrained arithmetic](type-checker.md#inferring-one-operation).
The sections on mixed literal ranges, concrete division and
inverse describe agreed rules awaiting implementation.

## Why the carry matters

Suppose `a`, `b` and `result` are unsigned eight-bit integers.

```text
result = (a + b) / 2
```

For `a = b = 200`, the sum is 400 and the answer is 200. Computing the
sum in eight bits would give 144 and an answer of 72. Infer the sum
bottom-up with nine bits, even though the destination needs only eight.

The checker should infer a sufficient representation for each operation.
The enclosing language supplies the destination at [root checking](type-checker.md#checking-a-root-in-the-sublanguage).
A later optimization can work backward from observable outputs and prove
which bits can safely be omitted.

## Inferring a result

A concrete numeric signature identifies a registered type. Its encoding
fields describe the grid of representable values when available. An expression may produce only
a subset of that range. Keep facts about possible values separate from
type identity. The storage and traversal for range analysis are still open.

For radix `r` and offset `o`, adjacent values differ by `r^o`. Start
with the [representable endpoints](contextual-inference.md#numeric-compatibility-and-diagnostics)
or tighter bounds when known. Choose the resolution, then a width and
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
operand is fixed point. The first operand selects the registry family.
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
the first operand's family. A one-input `SUBTRACT` preserves the input.
Unary minus uses `NEGATION`.

### Multiplication

For concrete factors of the same radix, sum their widths and offsets.
The result is signed if any factor is signed and fixed point if any
factor is fixed point. Resolve once through the first operand's family.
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
for a specialization supporting the inferred encoding. When mixed inputs are supported, both
`1 + x` and `x + 1` will use the ID of `x`. The registry can distinguish families with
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

## Constants and runtime ranges

Mixing concrete and unconstrained operands in addition, subtraction and multiplication remains planned.
The [numeric folding plan](../proposals/numeric-folding.md) covers both
source literals and constants produced by partial arithmetic folds.
In arithmetic, include the literal's mathematical value when computing
the output range. Converting it to the peer's encoding first could lose
data. For `uint<8> x`, these are sufficient results.

| Expression | Range | Result |
| --- | --- | --- |
| `x + 0` | 0 to 255 | `uint<8>` |
| `x + 1` | 1 to 256 | `uint<9>` |
| `x + 1000` | 1000 to 1255 | `uint<11>` |
| `x - 1` | −1 to 254 | `int<9>` |

For a fixed-point operand, include the literal's required resolution.
Adding `0.25` to a binary value with unit spacing requires at least two
fractional bits. If no finite representation exists, as for decimal
`0.1` in binary, require an explicit conversion unless the operation
defines a rounding policy. Exact literal analysis awaits precision beyond
the current `int64_t` and `double` payloads.

For `x + (flag ? 1000 : 2000)`, the branch values bound the sum even
though the choice is only known at runtime. If no finite bound can be
established, require an explicit encoding before physical lowering.
Keep a shared runtime computation intact across uses.

## Shifts

A bitwise shift preserves the left operand's encoding. That operand must
be a concrete binary integer or fixed-point scalar. Cast a literal first
to specify its width. The count can be a literal or a runtime integer
scalar. A signed right shift fills
with the sign bit. Other shifts fill with zeros. A count at least as large
as the width fills the entire result. Reject a known negative count at
compile time. A negative count encountered at runtime produces X.

The least significant bit has value `2^offset`. For example, shifting
`−1.5` right once on a signed grid with half steps gives `−1.0`. Shifting
out every bit of that negative value leaves `−0.5`, the all-ones pattern.

Constant and variable counts must agree. For `uint<8> x = 200` and `n = 1`:

| Expression | Value |
| --- | --- |
| `x << 1` or `x << n` | 144 |
| `cast<uint<9>>(x) << 1` | 400 |
| `cast<uint<9>>(x << 1)` | 144 |

**Widen before shifting** to retain the high bit. A later cast cannot
recover it. Lowering may implement a constant shift by adjusting an
offset only when the observable encoding, discarded bits and value are
preserved. Constant folding must never change the shift's meaning.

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

## Assignment, rewriting and lowering

At assignment, `checkRoot` converts concrete numeric scalars of the same
radix, including narrowing and conversion to unsigned. It issues [loss diagnostics](contextual-inference.md#numeric-compatibility-and-diagnostics)
when available information establishes loss. Explicit numeric casts
suppress those warnings. Keep cross-radix and user-defined conversions
explicit. These rules apply at a destination. They do not relax overload
matching or turn Boolean and wire values into numeric operands.

Materialize each required runtime conversion as a cast at its use.

### Narrowing a checked expression

A rewrite may reduce an intermediate's width or precision if every
reachable value remains exactly representable. No affected computation
may require more width or precision than it did before the rewrite.
Preserve [synchronization](concepts.md#what-a-rewrite-must-preserve),
rounding behavior, resolved overloads and externally visible type identities.
Keep the original [type family](#choosing-a-type-family) even when two
families have identical encodings. A narrower specialization within that
family can have a different registry ID.

For unsigned eight-bit `x`, `(((x + x) + x) + x)` initially needs eleven
bits under nested inference. Cleanup and rechecking retain those eleven
bits. Fresh inference on the flat sum requires only ten. The largest sum is 1020,
which fits in ten bits. But shifting 1020 left by one gives 2040 in
eleven bits and 1016 in ten. The shift observes the original width.

Propagate the new signature through every affected consumer and live
root. Consider each use of a shared result independently.

| Original use | Required treatment after narrowing |
| --- | --- |
| `sum + y` | Infer the addition again and propagate any safe change. |
| `sum << 1` | Widen the input losslessly to the original eleven bits before shifting. |
| `cast<uint<16>>(sum) << 1` | Keep the existing widening cast. The shift still uses sixteen bits. |
| `cast<uint<8>>(sum) << 1` | Keep the existing narrowing cast. It still discards the same high bits. |

At an existing implicit or explicit cast, verify that the conversion
remains equivalent and stop propagation there. Never insert a second
cast before it. If equivalence cannot be established, decline the
rewrite. Otherwise, where a consumer directly observes the old encoding,
restore it with a lossless cast on that input alone. For `INVERSE`, this
preserves the input grid that determines rounding inside the operator.

These rules apply when an optimization deliberately narrows a result.
Ordinary rechecking retains a sufficient encoding.

The [numeric narrowing proposal](../proposals/numeric-lowering.md) separates
lossless bottom-up narrowing from top-down analysis of which digits
consumers observe during lowering.
