# Types and templates

A declaration can depend on values that become available only when a host
program supplies parameters. For example, a buffer might contain eight
elements of a fixed-point type whose width is supplied by the caller.

The current implementation separates three pieces of that declaration. A template holds
the expressions for width and length. A host registry chooses an ID for
the fixed-point type given its width, offset, and radix. The resulting
signature pairs that ID with the array bounds.

Start with the [working registry example](#resolve-a-parameterized-array)
to resolve a declaration. For expression checking, see the
[checker guide](type-checker.md). Use the [operator reference](#operator-reference)
to look up individual signature rules.

## Choose a representation

| Question | Before evaluation | After evaluation |
| --- | --- | --- |
| Which type do the target and arguments select? | `SignatureTemplate` | `Signature` with a kind, ID, and bounds |
| What is this parameter or member called, and what is its default? | `InstanceTemplate` | `Instance` with a name, signature, and default value |
| Which parameters and members make up this declaration? | `TypeTemplate` | `Type` with a name and two ordered lists of instances |

The [template declarations](../arithmetic/template.h) use [expressions](expressions.md)
for arguments, bounds, and defaults. The [concrete descriptions](../arithmetic/type.h)
use resolved signatures and [values](values.md).

Signatures of kind `TYPE`, `TYPE_TEMPLATE`, `OVERLOAD` or `TERM` need a registry
ID in the corresponding host namespace. Constructing one with a negative ID produces an empty
`UNKNOWN` signature. Keep the template if you also need the original
name or argument expressions.

`Signature(TYPE_TEMPLATE, 7)` identifies a declaration such as `Buffer<W>`.
`Signature(TYPE, 7)` identifies a concrete type such as `Buffer<8>`.
These signatures compare unequal even when the registry uses the same ID.

`Signature(OVERLOAD, 0)` identifies a set of candidates for a callable name.
Even a single candidate has a set identity distinct from `Signature(TERM, 0)`,
which identifies a selected term. Overload sets are compile-time identifiers
outside the data type classifications. [Free and static calls](call-resolution.md)
specialize these sets by ID.

Built-ins keep their kind (`INTEGER`, `REAL`, `BOOL` or `WIRE`) through
resolution. An ID of −1 means the encoding is unconstrained. A nonnegative
ID selects a concrete specialization. For example, `Signature(Signature::REAL)`
is unconstrained and `Signature(Signature::REAL, 42)` can describe a
registered fixed-point type. Runtime expressions can also be
[unconstrained](contextual-inference.md#encoding-and-constancy).

Use `isType()` for data, `isConcrete()` for fully specified data and
`isUnconstrained()` for open built-in encodings. Template declarations, terms and empty
signatures return false for all three. Use `empty()` to detect failure.

Array shape is independent of element encoding. For example,
`Signature(Signature::INTEGER, -1, {2, 3})` describes two rows of three
integers whose encoding is still open. Indexing once gives a row of
three unconstrained integers. Indexing again gives an unconstrained scalar.

The array constructor still requires an explicit concrete element type,
even for an empty array. Contextual binding applies to individual scalar
elements. Binding an entire unconstrained array is deferred.

`hasNumericEncoding()` requires an `INTEGER` or `REAL` signature with
positive width and radix at least two. It applies to array elements as
well as scalars. A request for a nine-bit sum can satisfy this predicate
before `resolveNumeric` selects a registry ID. Conversion and loss warnings
also require `isConcrete()`, so preparing a request cannot round or wrap
the value.

## Check numeric representability

`target.accommodates(source)` asks whether every value in the source
encoding fits exactly in the target. Both signatures must have known
scalar numeric encodings of the same radix. A specialization request
can participate before it has an ID. Callers check nominal compatibility
and family separately.

The target grid must be at least as fine as the source grid. Each extra
fractional digit needs one more digit of width to maintain the range.
A signed target needs another digit for an unsigned source. An unsigned
target cannot cover a signed source. For example, an eight-bit unsigned
integer fits a signed binary encoding with offset −2 and width 11.
Width 10 at that offset loses the upper end of the range.

See [numeric endpoints](contextual-inference.md#numeric-compatibility-and-diagnostics)
for the range formulas. A particular value may fit even when its full
source encoding does not.

## Compare signatures

For nonempty signatures, `==` and `!=` compare the kind, registry ID and
ordered array bounds. Aliases with the same ID and bounds compare equal
within a namespace. A scalar differs from a one-element array, and bounds
`{4, 8}` differ from `{8, 4}`.

Two unconstrained integers compare equal, as do two unconstrained reals.
`INTEGER` and `REAL` differ from each other and from every concrete type.
Contextual compatibility is a separate inference rule.

`operator<` orders signatures lexicographically by kind, then ID, then
bounds. Check `empty()` before comparing lookup results or inserting them
into ordered containers. If either operand is empty, all three operators
report an internal failure and return false for recovery. Discard that
result.

## Infer scalar literal signatures

`scalarLiteral(value)` uses only the `Value` type tag. Valid,
neutral, unknown and unstable values of the same type have the same
signature. For example, `Value::U(Value::REAL)` and `Value::realOf(1.0)`
both yield `Signature::REAL`.

| Value tag | Inferred signature |
| --- | --- |
| `INT` | Unconstrained `INTEGER` |
| `REAL` | Unconstrained `REAL` |
| `BOOL` | Unconstrained `Signature::BOOL` |
| `WIRE` | Unconstrained `Signature::WIRE` |

No scalar literal needs a registry. Passing any other tag to this
helper reports an internal failure and returns an empty signature.

For example, `true` and `false` start as `Signature::BOOL`, while
`vdd` and `gnd` start as `Signature::WIRE`. A variable declared as
`bool` has kind `BOOL` and the registry's Boolean ID, even when its
current value is `true`. Use the variable's declared signature for
inference. Calling `scalarLiteral` on its runtime value would lose that
identity.

### Bind a constant to a concrete type

`bindConstant(constant, target, types)` returns the target signature
for a compatible scalar constant. For numeric constants the helper
reads `target.kind` and applies the [numeric literal
rules](#contextual-numeric-literals). For example, binding `1.0` to
`fixed<8>` returns the exact registry ID of `fixed<8>`. Binding that same
literal to an integer type fails. A `BOOL` requires the registered
`bool` and a `WIRE` requires the registered `wire`.

The signature overload checks compatibility without modifying a value.
The `Value &` overload records a successful binding on a caller-owned
copy. It converts known numeric encodings and leaves the copy unchanged on failure.

```cpp
Value zero = Value::intOf(0);
Value operand = zero;
Signature bound = bindConstant(operand, target, types);
```

On success `operand.signature` equals `target` and `zero.signature` remains
empty. Bind a fresh copy for another use. Signature comparison never
performs this binding.

Incompatible targets, including arrays and terms, produce compiler
errors. An unresolved input, an unconstrained
target or a failed registry lookup produces an internal failure.
All failures return an empty signature.

### Find a common constant operand type

`commonType(lhs, rhs)` takes two unconstrained scalar signatures.
The helper requires matching kinds wherever operands need a common
type. Mixing `INTEGER` and `REAL` requires an explicit cast. Wire gates
still accept mixed data through validity.

Incompatible constants produce a compiler error. Passing a resolved,
empty or array signature to this scalar helper is an internal failure.
Both failures return an empty signature.

## Contextual numeric literals

In `x == 0`, where `x` has type `fixed<8>`, the literal takes the type
of `x`. The comparison itself produces a Boolean. The two decisions
are independent.

| Unconstrained operand | Compatible concrete target |
| --- | --- |
| `INTEGER` | Signed or unsigned integer, `fixed` or `ufixed` |
| `REAL` | `fixed` or `ufixed` |
| `BOOL` | Registered Boolean |
| `WIRE` | Registered wire |

When both operands are concrete, equality requires matching types. Arithmetic can infer a
[wider result](numeric-inference.md) and [assignment](type-checker.md#checking-a-root-in-the-sublanguage)
can convert between concrete numeric scalars of the same radix. Two unbound
operands that need a common type must have the same kind. For examples
of [shared expressions](contextual-inference.md#shared-expressions)
and [precision warnings](contextual-inference.md#numeric-compatibility-and-diagnostics),
see the contextual inference guide.

## Identity and resolution

The host assigns IDs. Arithmetic uses those IDs for compile-time identity
and checks for unresolved identifiers during comparison. Runtime state
comparisons use [data equality](values.md) and ignore signatures.

### Types and terms

A data type describes the structure of data stored in memory or carried
on a bus. A term denotes a function implemented by a circuit. The registry
assigns a distinct ID to each specialization in its namespace. For
example, `fixed<8>` and `fixed<16>` have different type IDs. Aliases for
the same specialization share an ID.

Overload resolution uses the types of the function arguments. For example,
`foo(bool)` and `foo(fixed<8>)` have distinct term IDs. Once resolved,
compare identities by kind, registry ID and ordered bounds. The original spelling can
still help explain a diagnostic.

**Any comparison involving an unresolved type or term is an internal
compiler failure.** This includes equality and ordering, even if both
names match. An unresolved identifier carries an empty signature. Its
bounds can already be known. For example, `Value::typeOf("fixed", -1, {4})`
can be specialized with width 8 to pass `fixed<8>[4]` to another template.
Resolution fills in the ID while preserving the bounds.

### Structures and member labels

At compile time, named structures follow the same type identity rules. Two values must
have the same resolved type before their members can establish equality.
For example, `Point{1, 2}` and `Vector{1, 2}` compare unequal when their
declared types differ, even though their payloads match.

An anonymous structure has an empty name. Before checking, its signature
can be empty. A nonempty name with an empty signature denotes an unresolved
named structure. Comparing an unresolved named structure reports an
internal failure. Prefer named structures for ordinary data.

An anonymous layout lives in the signature itself. For example, given
concrete signatures for a word and a flag, build their ordered pair with

```cpp
Signature pair(Signature::ANONYMOUS);
pair.members = {word, flag};
```

The ID stays −1. The pair is concrete when both members are concrete.
`pair.memberCount(types)` returns 2 and `pair.memberType(1, types)` returns
the flag signature. These queries use the registry only for named types.
Comparing layouts includes every member's bounds and nested signatures
in order. Matching layouts say nothing about value equality.

Anonymous structures compare unequal to every structure, including
themselves. They share a single sort position before resolved structures.
Duplicate elimination skips operations with anonymous or unresolved
structure constants, including those nested in aggregates.

Use `member(pairExpr, 0)` for the word and `member(pairExpr, 1)` for the
flag. The position must be a compile-time integer in bounds because each
member can have a different type. Named structures require a label.

A member label compares by name. Its `memberIndex` caches a lookup in the
containing type. Resolve the receiver's type first, then look up the
member name in that type. In `a.data` and `b.data`, the labels compare
equal even if `data` occupies slot 0 in one type and slot 2 in the other.
Only reuse a cached index for the layout that supplied it.

### Partial and final resolution

Pass typed bindings to [checkTypes](type-checker.md) or use `substitute` for expression replacements. For a final check of supported
expressions, `checkTypes` folds constant arithmetic and resolves nested
invocations in one walk. No intervening `tidy` is needed. See the
[precision limits](type-checker.md#constant-arithmetic-and-precision).
Resolve an invocation only when all
relevant template parameters are concrete. For `chan<fixed<W + 1>>`,
binding `W` to 7 allows the compiler to fold the width to 8, resolve
`fixed<8>`, then resolve the enclosing channel. The checker uses the
[integer literal](numeric-inference.md#mixed-arithmetic) directly. See the
[nested specialization test](../tests/template.cpp) for an example that
checks fresh copies of the same graph with widths 7, 15 and 7.

For [symbolic cleanup](rewriting.md#when-to-check-types),
`expr.tidy(types)` defaults to partial resolution (`requireConcrete=false`).
Use `expr.tidy(types, true)` to require every reachable invocation to
resolve. The graph-level signature is
`tidy(ops, roots, types, rules, requireConcrete)`. The flag applies to
template invocations. Ordinary runtime variables can remain in the graph.

| Invocation state | Partial pass | Final pass |
| --- | --- | --- |
| Still depends on an unbound parameter | Keep the invocation for a later pass. | Report an internal failure and replace the invocation with `UNDEF`. |
| No registry supplied | Keep the invocation. | Report an internal failure and replace the invocation with `UNDEF`. |
| Concrete and lookup succeeds | Fold to the resolved value. | Fold to the resolved value. |
| Concrete and lookup fails | Report an internal failure and replace the invocation with `UNDEF`. | Same as the partial pass. |

Report the failure **before** replacing the invocation. Include the
invoked name, supplied arguments and any remaining dependencies so the
original expression can be diagnosed. `UNDEF` records a compiler failure
here. `X` describes physical instability.

During cleanup, skip duplicate elimination for operations containing
unresolved types or terms. This lets partial specialization proceed
without triggering an illegal comparison or merging distinct invocations.
Reconsider those operations once their identities are known.

### Implementation status

See the [checker coverage table](type-checker.md#operation-coverage) for
which rules run during traversal. Evaluating a graph skips type checking.

[`areSame` and `order`](../arithmetic/value.cpp) diagnose unresolved type
and term comparisons. After a diagnostic they return false and zero,
respectively, for recovery. Discard those results. `Expression::push` and
[`tidy`](../arithmetic/algorithm.cpp) exclude operations with unresolved
constant operands from duplicate elimination, including identifiers
nested in aggregate constants.

When an inner invocation fails, cleanup propagates the undefined operand
to the enclosing invocation without repeating the diagnostic.
See the [`invoke` failure behavior](#resolving-an-existing-value).

## Resolve a parameterized array

This example supplies a small registry that recognizes one specialization
of `fixed`. The ID 42 belongs to the example registry. The library assigns
no built-in meaning to that number.

```cpp
#include <arithmetic/template.h>
#include <common/message.h>
#include <cassert>

using namespace arithmetic;

struct Registry {
    Signature specializeType(int id, std::vector<Value> args) {
        if (id == 1) {
            Signature result = resolveType("fixed", args);
            if (result.isConcrete()) return result;
        }
        error("", "invalid specialization", __FILE__, __LINE__);
        return Signature(Signature::UNKNOWN);
    }
    Signature resolveNumeric(int, Signature) const { return Signature(Signature::UNKNOWN); }
    Signature resolveType(std::string name, std::vector<Value> args) {
        if (name == "fixed" && args.size() == 3 &&
            sameData(args[0], Value::intOf(12)) &&
            areSame(args[1], Value::intOf(-2)) &&
            areSame(args[2], Value::intOf(2))) {
            Signature result(Signature::REAL, 42);
            result.width = 12;
            result.offset = -2;
            result.isSigned = true;
            return result;
        }
        return Signature(Signature::UNKNOWN);
    }

    int resolveConstructor(int) const {
        error("", "type has no constructors", __FILE__, __LINE__);
        return -1;
    }
    int specializeTerm(int, bool, std::vector<Value>,
                       std::vector<Signature>) { return -1; }
    int resolveTerm(Signature, std::string, std::vector<Value>,
                    std::vector<Signature>) { return -1; }
    std::vector<Signature> termInputs(int) const { return {}; }
    std::vector<Signature> termOutputs(int) const { return {}; }
    bool isConstExpr(int) const { return false; }
    int memberCount(int) const { return 0; }
    Member resolveMember(int receiver, std::string name) const {
        if (receiver == -1 && name == "fixed") return {Signature(Signature::TYPE_TEMPLATE, 1)};
        error("", "unknown member '" + name + "'", __FILE__, __LINE__);
        return {};
    }
    Signature memberType(int, int) const { return Signature(Signature::UNKNOWN); }
};

int main() {
    Registry registry;
    TypeSet types(registry);
    Signature count(Signature::INTEGER, 7);
    count.width = 16;
    Value width = Value::intOf(12), length = Value::intOf(8);
    width.signature = length.signature = count;
    State inputs(0, width);
    inputs.push_back(length);

    SignatureTemplate samples =
        fixedSignature(Expression::varOf(0), Expression::intOf(-2));
    samples.bounds.push_back(Expression::varOf(1));

    Signature result = samples.evaluate(inputs, types);
    assert(result.kind == Signature::REAL && result.id == 42);
    assert(result.bounds == std::vector<int>{8});
    assert(result.width == 12 && result.offset == -2 && result.isSigned);

    Signature scalar = fixedSignature(12, -2).evaluate({}, types);
    assert(scalar.id == result.id && scalar.bounds.empty());
}
```

The [signature evaluator](../arithmetic/template.cpp) performs three steps.

1. Evaluate the parameter expressions in order. The registry receives
   `fixed` and the values `[12, -2, 2]`. The last value comes from the
   default radix.
2. Look up `fixed` with `resolveMember(-1, "fixed")` and pass declaration
   ID 1 and the arguments to `specializeType`. On failure, propagate the
   empty signature and skip bounds.
3. Evaluate each bound in declaration order and append it to the signature.
   Here the binding at UID 1 supplies the length 8.

Bounds never enter the registry argument list. The scalar and the array
therefore use the same resolved ID. To describe more dimensions, append
more bound expressions.

## Provide a TypeSet

`TypeSet` is a non-owning interface to a host object. Implement all
methods with the signatures shown above, including the `const`
qualifiers. Keep the object alive while any interface refers to it.
A default-constructed `TypeSet()` has no backing object. Supply a populated
interface for signature evaluation because it calls the lookup methods
directly.

| Method | Host responsibility |
| --- | --- |
| `resolveType(name, params)` | Legacy adapter method. The checker uses declaration lookup and specialization. |
| `specializeType(templateId, params)` | Bind the selected declaration by ID, applying defaults. Diagnose failure once and return an empty signature. |
| `resolveNumeric(typeId, encoding) const` | Select a [numeric specialization](call-resolution.md#numeric-specialization) in the family of `typeId`. Return an empty signature on failure. |
| `resolveConstructor(typeId) const` | Return the constructor overload set ID for the concrete target, including defaulted bindings. Diagnose a missing set once and return a negative ID. |
| `specializeTerm(overloadId, hasReceiver, params, args)` | Select a stable term ID from an owner-specific overload set. Exclude the receiver from explicit arguments. Diagnose a failed match once and return a negative ID. |
| `resolveTerm(receiver, name, params, args)` | Legacy adapter method. Calls and constructors use `specializeTerm`. |
| `termInputs(termId) const` | Return the selected parameter signatures in [execution order](call-resolution.md#resolve-a-call-and-query-its-outputs). |
| `termOutputs(termId) const` | Return the output signatures in declaration order for a successful lookup. |
| `isConstExpr(termId) const` | Return true only when this specialization can execute at compile time without losing state or synchronization behavior. |
| `memberCount(type) const` | Return the number of fields in a resolved structure, including zero for an empty structure. |
| `resolveMember(type, name) const` | Return `Member{signature, index}` for a field or `Member{signature}` for a declaration. Use `-1` for contextual lookup and `-2` for global lookup. Diagnose failure once and return `{}`. |
| `memberType(type, member) const` | Return the field signature at a zero-based position in declaration order. |

Return the same kind, ID and numeric fields for each specialization
through type resolution, member queries, term outputs and variable
signatures. Pass that signature to `Value::typeOf(name, signature)`.
The integer overload constructs a generic `TYPE` and cannot recover
built-in classification from the ID alone.

Signed and unsigned integers
of any width return `INTEGER`. The current `fixed` and `ufixed` adapters return
`REAL`. Boolean and wire types return `BOOL` and `WIRE` respectively.
Other registered data types return `TYPE`.

For `INTEGER` and `REAL`, the host supplies `width`, `offset`, `radix`
and `isSigned`. Integers use offset zero and radix two. A fixed-point
encoding has spacing `radix^offset`. For example, signed `fixed<12,-2,2>`
has spacing 0.25. Width zero means encoding details are unavailable.
Ignore the numeric fields for other kinds.

For example, `fixed<8>` and `ufixed<8>` share a classification but retain distinct
registry IDs. Compare their original signatures for type equality.
Array dimensions belong to the signature and are checked separately.

For free and static calls, pass `false` for `hasReceiver` in `specializeTerm`.
For an instance call, pass `true` and exclude the receiver from `args`.
The selected term lists the receiver first in `termInputs`. The host uses the template values and argument signatures to
select the overload. Query outputs only after a successful lookup.
An empty output vector means the selected term produces no outputs.

The example only implements type lookup and classification. See the
[call resolution design](call-resolution.md) for examples and
[graph resolution](type-checker.md#graph-resolution) for checking calls.

## Operator reference

These helpers take signatures. For a graph, run [`checkTypes`](type-checker.md)
so it also resolves names, converts operands and updates roots.

### Infer the identity result

`arithmetic::ident(receiver)` preserves the kind, registry ID and all
array bounds of a resolved signature. It accepts both types and terms
without a registry lookup. An unresolved signature produces an internal
failure and an empty result.

### Infer the validity result

`arithmetic::isValid(receiver, types)` returns an unconstrained `WIRE`
for an unconstrained data input without querying the registry. Concrete
data yields the registered scalar `wire` signature. A structure or array
has one aggregate validity signal, even when a dimension has length zero.
This helper infers the result type without evaluating the signal.

A term denotes behavior and has no data validity of its own. Applying
validity to a term produces a compiler error. An unresolved input or
failure to resolve a required concrete `wire` produces an internal failure.
All failures return an empty signature.

### Infer wire negation

For data, `~x` means `~isValid(x)`. The signature helper
`arithmetic::wireNot(receiver, types)` therefore uses the same typing rule
as `isValid`. Negating an array or structure inverts its aggregate validity
and produces one scalar wire. A valid Boolean false has asserted validity,
so wire negation of that value produces a low wire. Terms have no validity
and are rejected.

### Infer wire gate results

`wireAnd(args, types)`, `wireOr(args, types)` and `wireXor(args, types)`
combine the validity signals of their data operands. A single operand
produces its validity wire. With multiple operands, the payload types
and shapes can differ. For example, a point and an array of flags each
contribute one validity signal. The result is always a scalar wire.

All-unconstrained inputs yield an unconstrained `WIRE` without a registry
lookup. If any operand is concrete, the result is the registered
`wire`. Constants can mix directly with concrete data in any order
because validity requires no common payload type.

The helpers check the inputs before looking up the result type. A term
produces a compiler error. An empty operand list or an unresolved
signature produces an internal failure. Each failure returns an empty
signature.

### Infer Boolean operator results

`booleanNot(receiver, types)` accepts one scalar `bool`. The helpers
`booleanAnd(args, types)`, `booleanOr(args, types)` and
`booleanXor(args, types)` accept one or more scalar `bool` operands.
When every operand is an unconstrained scalar `BOOL`, the result is
also an unconstrained `BOOL`. An empty `TypeSet()` suffices.

If any operand is concrete, the result is the registered scalar `bool`.
Each operand must match that signature or be an unconstrained scalar
`BOOL`. For example, given a registered `bool` variable `flag`, both
`flag && true` and `false || flag` return its signature. These helpers
infer the result without recording operand types in the expression graph.

Wires, numbers, structures, arrays and terms produce a compiler error.
An unresolved operand, an empty argument list or failure to resolve
a required concrete `bool` produces an internal failure.
All failures return an empty signature.

These rules apply during signature inference. The value evaluator still
supports conversions through `boolOf`. Check operand types before folding
expressions that could erase those conversions.

### Infer equality and inequality

`checkTypes` dispatches both comparisons through the signature helpers.
A concrete operand supplies the target for a compatible unconstrained
operand. The checker [binds a constant copy or inserts a runtime cast](contextual-inference.md#explicit-conversions-at-each-use).

For two unconstrained operands, `equal(lhs, rhs, types)` and
`notEqual(lhs, rhs, types)` check compatibility with `commonType` and
return an unconstrained `Signature::BOOL`. An empty `TypeSet()` suffices.
For example, `1 == 2` has operand kind `INTEGER` and result kind `BOOL`.
The checker rejects `1 == 2.5` without an explicit cast.

Two concrete data operands must share a registry ID and ordered array
bounds. Their result is the registered scalar `bool`. With one concrete
operand, either helper calls `bindConstant` on the other operand.
For example, in `flag == true` the literal adopts the registered `bool`
type of `flag`. In `gnd != signal` the constant adopts the registered
`wire` type of `signal`. For `fixed<8> x`, the helper binds `0` in
`x == 0` to `fixed<8>`. All three comparisons return registered `bool`.
Incompatible operands and terms produce compiler errors. Unresolved
operands or failure to resolve a required `bool` produce internal
failures. Both helpers return an empty signature on failure.

The intrinsic comparison recursively compares corresponding array
elements and structure members. Nominal identity is checked at compile time. Two
empty arrays of the same type compare equal. A payload mismatch cannot
mask an unstable, neutral or unknown member. These states take precedence
in that order for valid aggregate containers. Inequality inverts a valid
Boolean result and preserves all other states.

### Infer an explicit cast

Call `cast(target, source, types)` with two signatures, target first.
The current helper checks intrinsic conversions and returns
the requested signature, including its registry ID and ordered bounds.
It performs no value conversion. Use `bindConstant` for implicit binding.

| Source and target | Explicit cast |
| --- | --- |
| Identical data signatures, including structures and arrays | Preserve the signature |
| Any pair of integer, real, Boolean and wire scalars | Return the target |
| Any data value to scalar wire | Take validity, including aggregate completion |
| Different array shapes, other aggregate conversions or terms | Compiler error |

For example, converting `fixed<16>` to `fixed<8>` explicitly returns
the ID of `fixed<8>`. This grants no implicit conversion between the
two types. The helper reads the kind directly from each signature.
Missing signatures
produce internal diagnostics. Both failure paths return an empty signature.

The graph checker routes explicit conversions involving user-defined
types through the [target constructor](call-resolution.md) before
considering intrinsic rules. This includes conversions to wire.
Use `isValid` to read data validity without invoking a constructor.
See [cast implementation status](type-checker.md#casts).

### Infer a ternary result

For `condition ? a : b`, call `ternary(condition, a, b, types)` with
the three operand signatures. The condition must be a scalar Boolean.
A constant `BOOL` needs no registry. A concrete condition must match
the registered `bool`. A wire cannot serve as the condition.

The checker validates both branches even when the condition is known.
A valid condition selects the corresponding value. If the condition is
neutral, unknown or unstable, the result carries that state even when
both branches agree. For example, `U(BOOL) ? 1 : 3` yields `U(INT)`.
For aggregates the state propagates to each element.

The branches determine the result type.
Two unconstrained branches use `commonType`. With a runtime Boolean
`flag`, the expression `flag ? 1 : 2` has an unconstrained `INTEGER`
signature and a [runtime value](contextual-inference.md#encoding-and-constancy).
Both `true ? 1 : 2.5` and `flag ? 1 : 2.5` fail because the branch
kinds differ.

For one unconstrained branch, `bindConstant` checks compatibility with
the concrete branch in either position. Selecting between a `fixed<8>`
value and `0` yields `fixed<8>`. Two concrete data branches must have
the same registry ID and identical ordered array bounds. The result
preserves that signature, including any zero-length dimensions.

For example, selecting between two `int[2][3]` values returns
`int[2][3]`. Changing one branch to `int[3][2]` produces a compiler
error. Terms and invalid conditions also produce compiler errors.
Unresolved operands or failure to resolve a required concrete `bool` cause an
internal failure. All failures return an empty signature.

### Resolve an unqualified type

For a named structure, invocation or signature declaration, arithmetic
calls `resolveMember(-1, name)`. The host searches the referring module
and falls back to the global module only when the name is absent. An
invalid local match ends the search. Intrinsic operations request
`bool` and `wire` through `resolveMember(-2, name)`
so a local declaration cannot change their result types.

A concrete result already supplies its ID. A template result keeps its
declaration ID until a use requires a concrete type. Bare `Vector` and
explicit `Vector<>` both pass an empty argument list to `specializeType`.
The host rejects an independent concrete `Vector` competing with a
defaultable template during registration, even if neither is used.
A cached specialization of that template is the same declaration.
Registry failures
propagate without a second diagnostic.

### Resolve a member of a known type

Given a resolved receiver signature and a populated registry, use the
free function in [type.h](../arithmetic/type.h) before evaluating a selection.

```cpp
Value label = Value::labelOf("data");
Signature field = arithmetic::resolveMember(receiver, label, types);
```

The helper looks up the name on the receiver's type each time. A method
returns an `OVERLOAD` signature and leaves the index at −1 for
[receiver capture](call-resolution.md). For a data field,
`label.memberIndex` holds the member position and `field` contains the complete
member signature, including array bounds. On failure the signature is empty
and the label's index is cleared.

The host supplies both fields of `Member` in one query. Named selection
does not call `memberType` again. Positional construction still uses it.

The host reports a missing member as a user-facing compiler error and
returns `{}` (empty signature and index −1). Arithmetic propagates the
failure without another diagnostic. Selecting directly
from a function or array also produces a compiler error. Index an array
down to its element first. For named lookup, an unresolved receiver or
missing registry indicates an internal failure.

For an expression graph, `checkTypes` performs this lookup for each
selection in dependency order. In `a.b.c`, the signature of `b` determines
which layout supplies `c`. The evaluator uses the saved positions to
[preserve writable references](evaluation.md#member-selection).

### Select a declaration through a type

Represent a module as a registered type identifier. For example, given
module ID 10, build `geometry.Point` with the ordinary member operator.

```cpp
Expression geometry(Value::typeOf("geometry", 10));
Expression point = member(geometry, "Point");
Signature type = checkTypes(point, {}, types);
```

For a declaration, the host returns `Member{signature}`, leaving the
position at −1. The checker replaces the selection with a constant
identifier. No module fields, runtime reads or writable references are
needed. A nonnegative position denotes a data field and requires an instance.

| Registry signature | Folded identifier |
| --- | --- |
| Concrete type or alias | `Value::typeOf(name, signature)` with the underlying ID and bounds |
| `TYPE_TEMPLATE` | `Value::typeOf(name, signature)` awaiting invocation |
| `OVERLOAD` | `Value::overload(signature.id)` awaiting [call resolution](call-resolution.md) |

The result can feed another selection, as in `geometry.Point.Row`.
Use `checkTypes` to resolve declarations before evaluation. The free
`resolveMember` helper above handles data access only.

### Construct a named structure

`construct("Point", {x, y})` assigns the first expression to the first
declared field and the second expression to the second field. This is
positional construction. It does not call a conversion constructor.

For a qualified template, pass the type expression directly. Here
`module` is a registered type identifier and `data` supplies one field.

```cpp
auto type = invoke(member(module, "Buffer"), {Expression::intOf(8)});
auto buffer = construct(type, {data});
```

One `checkTypes` pass selects the declaration, specializes it and checks
the fields against that specialization. A concrete type expression
also works directly. For the string form, the host resolves `Point`
with an empty parameter list.

The checker requires a named scalar structure and exactly
`memberCount(id)` fields. An empty structure takes no arguments.
For each field, `memberType(id, i)` supplies the expected signature.
Concrete inputs must match exactly, including array bounds. An
unconstrained input [binds at that use](contextual-inference.md).

Checking leaves a resolved type identifier as the first operand.
Rechecking uses that ID to validate the fields again without repeating
name lookup. Constant folding and runtime evaluation both retain the ID.

### Construct a homogeneous array

Pass the declared element signature first, even for an empty array.
The signature helper checks that every element matches its kind,
registry ID and complete bounds.

```cpp
Signature bit(Signature::TYPE, 42);
Signature empty = arithmetic::array(bit, {}); // bounds {0}
Signature rows = arithmetic::array(empty, {empty, empty}); // bounds {2, 0}
```

Construction prepends the number of payload elements to the declared
bounds. A mismatch produces a compiler error. An unresolved signature
indicates an internal failure. Both return an empty signature.
An array of length zero still has a resolved signature and retains its
element type. Type inference preserves all dimensions. See the
[physical lowering proposal](../proposals/numeric-lowering.md#physical-lowering).

In an expression, the first operand must resolve to a type identifier.
A variable of the same type cannot serve as the declaration. The checker
binds literal copies or inserts casts for compatible runtime operands, then
checks the complete signatures with the helper above. Concrete elements
must match exactly. A `fixed<16>` variable cannot initialize a `fixed<8>`
element, even though both types accept the literal `1.5`.

For example, an empty array of four-element rows retains both dimensions.

```cpp
Expression rowType(Value::typeOf("fixed", Signature(Signature::REAL, 42, {4})));
Expression rows = arithmetic::array(rowType, {});
Signature result = checkTypes(rows, {});
assert(result == Signature(Signature::REAL, 42, {0, 4}));
assert(rows.top.isConst() && rows.top.cnst.signature == result);
```

When a payload includes a variable, the operation keeps its bound
constants for evaluation. The evaluator drops the leading type operand
and returns the payload. It assumes checking already succeeded.

### Index an array signature

For `Expression a` and `Expression i`, build a single selection with
`a(i)`. The checker accepts scalar integer constants and registered
integer types. Both carry `INTEGER` and require no registry lookup.
Real literals, including `1.0`, are rejected.

The checker uses a known integer value to check the outer bound.
A variable index can change at runtime. Evaluation checks its value
against the actual array and extends a writable reference on success.
For example, `member(bundle, "data")(i)(j)` selects one element of a
matrix field. The two indices can have different integer types.

`Signature::bounds` lists the outermost dimension first. Each call to
`arithmetic::index` removes one dimension from a copy, preserving the
kind and registry ID.

```cpp
Signature matrix(Signature::TYPE, 42, {4, 8});
Signature row = arithmetic::index(matrix, 2); // bounds {8}
Signature element = arithmetic::index(row, 7); // scalar, ID 42
```

Pass a known index as an `int64_t` to check it against the current
outer dimension. The matrix accepts indices 0 through 3 and the row
accepts 0 through 7. A zero-length dimension has no valid constant index.
For a runtime index, use `arithmetic::index(matrix)` to infer the row
signature and defer the range check.

An out-of-bounds constant or an extra array index on a scalar produces
a compiler error. An unresolved receiver produces an internal failure.
All failures return an empty signature. For scalars use [digit selection](numeric-inference.md#scalar-digit-selection).

### Slice an array signature

`arithmetic::slice(receiver, start, length)` checks a known start and
length. It replaces only the outermost dimension. For example, slicing
a matrix with bounds `{8, 4}` at start 2 with length 3 selects rows 2, 3
and 4. The result has bounds `{3, 4}` and the original element type.

In an expression, `a(start, length)` uses the same convention. Both
operands must be scalar integers. The checker folds the length before
inferring the result. A variable start is legal because it does not
affect the shape. A variable length is a compiler error.

For outer dimension `N`, require `0 <= length <= N` and
`0 <= start <= N - length`. Length zero is legal even at start `N`.
An empty array accepts only start 0 and length 0. The checker diagnoses
invalid constant selections. Evaluation checks a variable start and
returns an unstable value without a writable reference on failure.
See [MIGRATION](../MIGRATION) for migration from exclusive endpoints.

### Resolving an existing value

`invoke(value, params, types)` starts with a [value kind](values.md#constructing-a-value)
of `TYPE` or `STRUCT`. A `TYPE` carrying a `TYPE_TEMPLATE` signature calls
`specializeType` with the declaration ID. Unresolved targets use
[unqualified lookup](#resolve-an-unqualified-type). A concrete target
keeps its identity and rejects additional arguments. The function returns a copy
with its `signature` resolved and any bounds preserved. Both invocation
and declaration lookup reject term parameters, including terms nested
in aggregates, before calling the registry. A failed lookup
returns `Value::undef()` after the host diagnostic. An unsupported kind
or empty interface produces a diagnostic and an unstable wire.

## Evaluate instances and type definitions

A `TypeTemplate` contains parameter declarations followed by member
declarations. Each `InstanceTemplate` has a name, a signature template,
and an optional default expression. Evaluating it produces an `Instance`.
An omitted default becomes `Value::undef()`. During constant evaluation,
the declared type must resolve before the default runs. An unconstrained
scalar binds to that type using the same rules as an array element.
A folded call or other typed value must already match the declaration,
including all array bounds. For example, an integer literal can initialize
`fixed<8>`, while a call returning `fixed<16>` cannot.

A scalar `type` declaration accepts a resolved type value and preserves
the selected specialization's ID. A type value cannot initialize data.
An incompatible default produces a compiler error and leaves the resolved
declaration with an undefined default. The original expression stays
available for another specialization.

The following declaration describes a block with a size parameter and
a Boolean member. Constructing and inspecting the template requires no
registry.

```cpp
#include <arithmetic/template.h>
#include <cassert>

int main() {
    using namespace arithmetic;
    TypeTemplate block("Block",
        {InstanceTemplate("size", ufixedSignature(16), Expression::intOf(8))},
        {InstanceTemplate("ready", boolSignature(), Expression::boolOf(false))});

    assert(block.isConst());
    assert(block.params[0].type.name == "ufixed");
    assert(block.members[0].name == "ready");

    SignatureTemplate data = wireSignature();
    data.bounds.push_back(Expression::varOf(0));
    block.members.push_back(InstanceTemplate("data", data));
    assert(!block.isConst());
}
```

To evaluate the extended declaration, provide a registry for `ufixed`,
`bool`, and `wire`, and put the desired length at UID 0. If that slot holds
12, the resulting `data` member has bounds `{12}` while the declared
default for `size` remains 8.

**The host binds parameter values to UIDs.** The evaluator passes the same
input state to every parameter and member. It does not insert earlier
defaults into that state or derive variable IDs from names. It preserves
declaration order and returns a `Type`. Registering that type is a separate
host operation.

## Specialization with bound parameters

Within a scope, template parameters and runtime variables share one UID
namespace. Both use `Operand::VAR`. A parameter binding supplies a concrete
`Value` with its signature. A runtime variable gets its signature from its
declaration and remains in the graph. For example, with `W = 8`, checking
`x + (W * 2)` with a literal multiplier leaves `x + 16`. The folded constant keeps the inferred
encoding of the product. Only explicit compile-time bindings can be folded.

The library evaluates declarations with supplied bindings.
[Production host binding](../proposals/registry.md#bind-template-parameters)
remains open. The following example uses a test registry.

The [HierarchicalRegistry test](../tests/template.cpp) uses a smaller
`Buffer<W, D = W * 2>` inside `Device<N>`. UID 1 holds `N` in the outer
scope and `D` in the inner scope. Resolving `Device<8>` gives the buffer
16 elements while the next member of the device still sees 8. An explicit
`Buffer<8, 16>` reuses that buffer's ID. `Buffer<8, 17>` gets a different
ID and a length of 17, while its declared default remains 16.

Once the declaration ID is known, `types.specializeType(bufferId, {Value::intOf(8)})`
uses that same binding and cache without searching for the name `Buffer`.
The ID belongs to the template declaration. The returned signature carries
the specialization ID. For `A.Buffer<8>`, the checker folds the member
selection before resolving `INVOKE`. A local `Buffer` cannot override
the selected declaration, even when specialization fails.

The same test registry normalizes `fixed<8>`, `fixed<8, 0>` and
`fixed<8, 0, 2>` to one ID for both graph invocation and declaration
evaluation. Changing the offset or radix selects a different ID.
The fixture binds literal widths to a fixed-point parameter with unit
spacing. Binding `8.0` is exact. Binding `8.5` yields 8 and emits one
precision warning per binding, even when the specialization already exists.

Arguments, bounds and defaults must produce concrete compile-time values.
Ordinary expressions can retain runtime inputs. For example, `W + x` is
legal arithmetic for compatible inputs, but cannot supply an array bound
while `x` is a runtime variable.

## Evaluating declarations

All three declaration classes use `evaluate(parameters, types, caller)`.
Pass a read-only `State` of typed compile-time bindings, or `{}` for
declarations with no dependencies. The optional `CallerConstExpr`
executes only terms approved by the registry. Runtime simulation uses
the separate [expression evaluator](evaluation.md).

A `SignatureTemplate` stores its target as an expression. Use the string
constructor for a name in the referring scope. For a qualified declaration,
select the member on the module expression.

```cpp
Expression width = Expression::varOf(0);
SignatureTemplate local("Vector", {width});
Expression geometry(Value::typeOf("geometry", moduleId));
SignatureTemplate qualified(member(geometry, "Vector"), {width});
```

After checking the arguments, `SignatureTemplate::evaluate` folds a copy
of the target with the enclosing bindings. A selected template keeps its
declaration ID until `specializeType` applies the arguments or defaults.
A selected concrete type needs no further lookup. Both forms skip bounds
if resolution fails. Reusing the declaration with different bindings
leaves the original target, arguments and bounds intact.

The evaluator checks and folds a copy of each parameter and bound
expression. It uses the resulting value directly, including its inferred
signature. Literal values and folded results must be concrete, including
any elements of aggregates. An invalid parameter stops the enclosing type
lookup. For example, neither `fixed<1 + 2.5>` nor `fixed<2.5 + 1>` reaches
the registry as a request for `fixed`.

For `fixed<increment(7)>`, supply a `CallerConstExpr` and a registry that
marks the selected term eligible. The checker selects and executes the
call once, then passes the resulting `8` to `specializeType`. The original
declaration retains its call expression. A runtime-only call or missing
constant caller leaves the parameter nonconstant and produces a compiler
error. Nested type arguments such as `chan<fixed<8>>` resolve inside out.

`InstanceTemplate::evaluate` resolves the declaration before checking a
copy of the default. A failed lookup skips bounds and defaults. A literal
binds to the destination. Typed data must match the resolved signature
exactly, including bounds. A type-valued default keeps the selected
specialization's ID. An incompatible default produces a compiler error
and leaves the default undefined.

`isConst(types)` inspects expressions without executing them. A signature
checks every argument and bound. An instance requires a constant signature
and checks `Expression::isConstant(types)` only when a default is supplied.
Calls require a resolved ID and registry approval. Omitting the registry
makes an expression containing a call nonconstant.
A type checks all parameter and member instances. For example, `fixedType()`
is constant even though callers must supply its width.

### Bound validation

After resolving the type, `evaluate` checks each bound in declaration
order. For example, `wire[7 + 1]` and `wire[increment(7)]` both yield
eight elements when the caller can fold `increment`. Mixed arithmetic
such as `wire[1 + 2.5]` fails before integer and range validation.

The signature evaluator accepts valid `Value::INT` dimensions from zero
through `INT_MAX`, inclusive. The first invalid bound produces a compiler
error and an empty signature. No partial dimensions survive. For example,
`wire[4][0]` preserves both dimensions and `wire[4][-1]` fails.

## Built-in declarations

The helpers construct templates. The host supplies their registry entries.

| Name | Signature helper | Definition helper | Parameters |
| --- | --- | --- | --- |
| `type` | `typeSignature()` | `typeType()` | None |
| `wire` | `wireSignature()` | `wireType()` | None |
| `bool` | `boolSignature()` | `boolType()` | None |
| `chan` | `chanSignature(t)` | `chanType()` | One parameter named `type` with signature `type` |
| `ufixed` | `ufixedSignature(width, offset, radix)` | `ufixedType()` | Unsigned fixed-point declaration |
| `fixed` | `fixedSignature(width, offset, radix)` | `fixedType()` | Signed fixed-point declaration |

`chanSignature` accepts a `Value` or an `Expression`. Both fixed-point
helpers accept either integer arguments or expressions. Their declarations
use the same parameter order and defaults.

| Parameter | Declared signature | Default |
| --- | --- | --- |
| `width` | `ufixedSignature(16)` | Omitted |
| `offset` | `fixedSignature(32)` | 0 |
| `radix` | `ufixedSignature(8)` | 2 |

For example, `fixedSignature(12, -2)` describes one use of `fixed`.
`fixedType()` describes the three parameters a declaration of `fixed`
accepts. Evaluating the definition requires the registry to resolve the
signatures of those parameters too.
