# Numeric inference

The checker infers intermediate widths before it knows the destination.
It implements negation, addition, subtraction and multiplication on
concrete operands of one radix. It also handles [unconstrained arithmetic](type-checker.md#inferring-one-operation).
For inputs the checker cannot yet handle, see [mixed literal ranges](../proposals/numeric-folding.md)
and [concrete division and remainder](../proposals/numeric-operators.md).

## Fixed-point inverse

For an input of width `w` and offset `o`, `inv(x)` requests width `w + 1`
in the input family, preserving radix and signedness. The offset is
`1 - w - o` for signed binary and `-w - o` otherwise. For example,
signed binary `fixed<8,-2>` yields `fixed<9,-5>`.

Only the result encoding is inferred. Folding and runtime evaluation
still compute a floating-point reciprocal without [flooring it to the grid](../proposals/numeric-operators.md#fixed-point-inverse).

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
