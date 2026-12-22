# Values and signal states

A valid zero, a neutral integer, and an unknown integer all test false in a
C++ condition. They mean different things to a circuit. Zero is available
data, neutral is the idle phase of the encoding, and unknown means the
simulator lacks information. **Check validity before reading a payload.**

See [Design concepts](concepts.md) for the intended value lattice and its physical interpretation.

This guide describes the concrete [Value API](../arithmetic/value.h) and
[its implementation](../arithmetic/value.cpp). See the [architecture guide](architecture.md)
for how expression evaluation produces values.

## Constructing a value

A `Value` has a `type` (data kind) and a `state` (encoding state).
Use the named factories to make both explicit.

| Kind | Factory | Contents |
| --- | --- | --- |
| `WIRE` | `Value::vdd()`, `Value::gnd()` | A signal with no data payload |
| `BOOL` | `Value::boolOf(false)` | Boolean `bval` |
| `INT` | `Value::intOf(42)` | Signed 64-bit `ival` |
| `REAL` | `Value::realOf(0.5)` | Double-precision `rval` |
| `STRING` | `Value::stringOf("abc")` | Text in `sval` |
| `ARRAY` | `Value::arrOf({1, 2})` | Elements in `arr` |
| `STRUCT` | `Value::structOf("Point", {1, 2})` | Type name, compile-time signature and ordered members in `arr` |
| `LABEL` | `Value::labelOf("x")` | Member name and cached `memberIndex` |
| `TYPE`, `TERM` | `Value::typeOf("bool")`, `Value::termOf("f")` | Name and compile-time signature |
| `UNDEF` | `Value::undef()` | No value supplied |

The numeric and Boolean payload fields share storage with `memberIndex`. Read only the field
selected by `type`. Labels, types, and terms are identifiers. All four
encoding-state predicates return false for them.

`Value::signature` holds a [Signature](../arithmetic/signature.h) during
compilation. It starts empty on ordinary literals. A resolved identifier,
bound literal or folded selection can carry a concrete signature including
all array dimensions. The value tag still determines how to read the
payload. An integer literal bound to `fixed<8>` still uses `ival`.

Use `Value::typeOf("Buffer", Signature(Signature::TYPE_TEMPLATE, 42))`
for a template declaration. The value has the same `Value::TYPE` tag as a
specialized type identifier. Its signature identifies declaration 42, so
`areSame` can compare it but `isConcreteParameter()` returns false.

Use `Value::overload(7)` for a callable name before selection. It prints as
`overload:7` and carries `Signature(OVERLOAD, 7)` under the `Value::TERM` tag.
It compares distinctly from `Value::termOf("f", 7)`. Even a singleton set
needs selection before execution. See [call resolution](call-resolution.md)
for selection by overload ID.

Simulator state may carry stale signatures. The [evaluator](evaluation.md#input-encodings)
refreshes each temporary argument from the graph before dispatch.
The simulator need not maintain signatures in stored values. Compare
simulator data with `sameData` and use `orderData` for state ordering.
Both ignore signatures recursively.

See [identity and resolution](types.md#identity-and-resolution) for the
comparison rules for identifiers, named structures and anonymous structures.

| State | Example | Predicate |
| --- | --- | --- |
| `VALID` | `Value::intOf(0)` | `v.isValid()` |
| `NEUTRAL` | `Value::gnd(Value::INT)` | `v.isNeutral()` |
| `UNKNOWN` | `Value::U(Value::INT)` | `v.isUnknown()` |
| `UNSTABLE` | `Value::X(Value::INT)` | `v.isUnstable()` |

`gnd()`, `U()`, and `X()` default to `WIRE`. **X means unstable and U means
unknown.** An unstable signal can indicate an illegal encoding or a failed
operation. A default-constructed value has kind `UNDEF` and state `UNSTABLE`,
so check `isUndef()` first when absence has a separate meaning.

All three factories preserve the requested kind. They initialize Boolean
storage to false, numeric storage to zero and aggregates with no members.
Check the state before interpreting the payload.

## Validity and truthiness

Use member predicates for C++ control flow. Use free functions to carry
signal states into further calculations. The table abbreviates valid,
neutral, unknown, and unstable wires as V, N, U, and X.

| Input `v` | `v.isValid()` | `v.isTrue()` | `isValid(v)` | `isTrue(v)` |
| --- | --- | --- | --- | --- |
| Valid nonzero integer | true | true | V | V |
| Valid zero or Boolean false | true | false | V | N |
| Neutral integer | false | false | N | N |
| Unknown integer | false | false | U | U |
| Unstable integer | false | false | X | X |

`if (v)` uses `v.isTrue()`. Once converted to C++ `bool`, the reason for
a false result is lost. The following example keeps that distinction.

```cpp
#include <arithmetic/value.h>
#include <cassert>

int main() {
    using namespace arithmetic;
    Value zero = Value::intOf(0);
    Value pending = Value::U(Value::INT);

    assert(isValid(zero).isValid());
    assert(isTrue(zero).isNeutral());
    assert(isTrue(pending).isUnknown());
    assert((zero + pending).isUnknown());
}
```

## Conversions

`Value::intOf(3)` constructs an integer from a C++ number.
`arithmetic::intOf(v)` converts an existing `Value`. The free functions
also back the value overload `cast(string, Value)` for the names `wire`,
`bool`, `int`, and `real`. An [expression cast](type-checker.md#casts)
requires a resolved target before evaluation.

| Valid input | `wireOf` | `boolOf` | `intOf` | `realOf` |
| --- | --- | --- | --- | --- |
| Asserted wire | V | true | 0 | 0.0 |
| Boolean false / true | V | unchanged | 0 / 1 | 0.0 / 1.0 |
| Integer | V | nonzero | unchanged | converted to double |
| Real | V | nonzero | truncated toward zero for representable values | unchanged |

For these scalar kinds, conversion preserves neutral, unknown, and unstable
states in the target kind. A neutral wire converted to `BOOL` is still
neutral. Use `stringOf(v)` to format a value as text.

## Wire and Boolean logic

See [Early output and arrival order](concepts.md#early-output-and-arrival-order) for a wire-level example.

For wire values, `&` and `|` model physical AND and OR gates. Use
`intersect(a, b)` and `unionOf(a, b)` to combine constraints. The tables
below show how controlling inputs mask instability. See the
[comparison with Boolean](concepts.md#wire-constraints-and-gate-operations).

Wire operators first call `wireOf`. Wire NOT (`operator~`) swaps V
and N, leaving U and X unchanged. Read each table by row and column.

| Wire AND (`&`) | V | N | U | X |
| --- | --- | --- | --- | --- |
| V | V | N | U | X |
| N | N | N | N | N |
| U | U | N | U | X |
| X | X | N | X | X |

| Wire OR (`\|`) | V | N | U | X |
| --- | --- | --- | --- | --- |
| V | V | V | V | V |
| N | V | N | U | X |
| U | V | U | U | X |
| X | V | X | X | X |

`sync(data, dependency)` copies the first value and sets its state to
`(data & dependency).state`. For a payload of 7 and a dependency moving
through N, V, N, the payload stays 7 while validity follows N, V, N.
A valid false dependency supplies V. Use `isTrue` to gate on its truth.

Boolean operators first call `boolOf`. Boolean NOT (`!`) flips the data
bit and retains the state. Boolean AND, OR and XOR require both inputs
to be valid before computing the payload. Otherwise unstable takes
priority over neutral, then unknown. For example, `false && N` yields N,
`true || X` yields X and Boolean XOR of N and U yields N.

## Arithmetic and comparison

At the payload level, `+`, `-` and `*` use real arithmetic when one input
is an integer and the other is real. For example, adding 2 and 1.75 gives
3.75 in either order. [Concrete fixed-point division](numeric-inference.md#division-and-remainder)
uses the two input encodings. Unencoded division converts the right
operand to the left operand’s kind. These operations assume checked inputs. Two values bound
to the same fixed-point type can have different payload tags.
Unconstrained integer and real literals require an explicit cast to mix.

Numeric addition and division check unstable first, then neutral, then
unknown. Thus a neutral integer plus an unknown integer is neutral.
Integer addition overflow and division by zero report diagnostics and
return unstable results. Addition also concatenates two valid strings or
two arrays.

Choose the comparison that matches the question.

- `a == b` computes a Boolean **Value**. Matching valid Boolean, integer,
  real and string operands compare their data. Two valid wires compare
  equal. Arrays and named structures compare their payloads recursively.
  The compiler checks nominal compatibility before evaluation. Nonvalid
  inputs propagate unstable, neutral, then unknown in priority order.
- Low-level numeric equality compares the represented values exactly, with no
  tolerance. `1 == 1.0` is true and `1 == 1.5` is false in either order.
  An integer can equal a real only when the real is integral and in the
  signed 64-bit range. Comparing directly preserves large integer values.
  Earlier rounding of a `double` still matters. For example, `0.1 + 0.2`
  can compare unequal to `0.3`. See [equality inference](types.md#infer-equality-and-inequality).
- `areSame(a, b)` returns a C++ **bool**. It compares valid scalar data,
  label names, or type and term identities. It distinguishes bound and
  unbound constants. [Signature identity](types.md#compare-signatures)
  includes kind, ID, bounds and anonymous members. Encoding fields are checked separately.
  It compares valid arrays and
  structures recursively by kind, length, and contents. Named structures
  must also have the same resolved type ID. Anonymous structures always
  compare unequal. Nonvalid scalars with the same state can match across kinds.
- `a.isSubsetOf(b)` tests containment. For instance, a known integer is a
  subset of an unknown integer. Matching arrays and structures of equal
  length are checked element by element.

## Aggregates and references

`arrOf` and `structOf` create valid containers. Their members have independent
states. For `Value::arrOf({1, Value::gnd()})`, the container's `isValid()`
returns true and `wireOf` returns V. Both read the supplied container state.
Gating the container changes that state without changing its members.
See [aggregate completion](../proposals/synchronization.md#aggregate-completion)
for the simulator's role.

A `ValRef` pairs a computed value with its location information.
A direct `Reference` combines a variable UID with a `Slice`. An
[anonymous constructor](evaluation.md#structure-construction) collects
references in `ref.members`. Check `ref.isWritable()` for the whole group
and `ref.isDirect()` before using a UID.

- `Slice::member(i)` selects a structure member by position.
- `Slice::index(i)` selects an element or bit.
- `Slice::slice(start, length)` selects a possibly empty range. Further
  selections are relative to that range. Index 1 within `[2:3]` selects
  index 3 of the original variable. A zero-length write changes no elements.

For a standalone value use `get` and `set` with a slice. For a variable use
`State::get` and `State::set` with the full reference. The
[expression tests](../tests/expression.cpp) show array writes, integer bit
ranges, and member selection through nested references.

## Combining information

`intersect` combines constraints on one location. `unionOf` combines
alternatives. Both return a new value. These examples use valid integers
unless a state is shown explicitly.

| Inputs | `intersect` | `unionOf` |
| --- | --- | --- |
| 3 and 3 | 3 | 3 |
| `"a"` and `"a"` | `"a"` | `"a"` |
| `"a"` and `"b"` | X | U |
| 3 and 4 | X | U |
| 3 and unknown integer | 3 | U |
| 3 and unstable integer | X | 3 |
| `[1, 2]` and `[1, 3]` | `[1, X]` | `[1, U]` |

Intersection treats an undefined input as absent. For arrays and same-name
structures it extends the shorter input with undefined slots as needed.
Union combines corresponding elements only for equal lengths and matching
aggregate kinds, with matching names for structures.

Scalar joins compare states before payloads. Joining a valid zero with
a neutral or unknown integer yields an unknown integer in either order.
Joining two neutral integers preserves neutral. On wires, joining two
asserted levels preserves V and joining V with N gives U.

## Applying assignments

The scalar overloads of `localAssign` and `remoteAssign` mutate their first
argument. Both ignore undefined and unknown scalar writes.

| Incoming scalar | Stable local | Unstable local | Stable remote | Unstable remote |
| --- | --- | --- | --- | --- |
| Same as current | unchanged | unchanged | unchanged | unchanged |
| Different valid or neutral value | incoming | X | U | X |
| X arriving at a non-X end | X | X | X | X |

For an unknown aggregate write of the same aggregate kind, the functions
recurse over overlapping elements. This permits partial updates.
`vacuousAssign` ignores absent writes and unknown scalar writes.
A stable drive is vacuous when the destination already holds the same
value. A stable assignment of a known value to X restores the driven
value. An unstable drive is always nonvacuous, even at X.

The [execution model](architecture.md#assignments-and-alternatives) explains
how actions collect writes before the simulator applies them.
