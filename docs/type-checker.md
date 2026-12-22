# Expression type checker

Run `checkTypes` before simplifying
or evaluating a typed expression. [Cleanup order](rewriting.md#when-to-check-types)
explains how early folding or sorting can change the result.
The checker updates the graph **in place**.
A root that used to point to an addition may now hold its sum directly.

Both entry points accept an optional final `const State &parameters`.
For example, to bind UID 1 while keeping UID 0 as a runtime input:

```cpp
Value width = Value::intOf(8);
width.signature = byteSignature; // A resolved integer encoding.
State parameters(1, width); // UID 0 is UNDEF.
Expression sum = Expression::varOf(0) + Expression::varOf(1);
Signature result = checkTypes(sum, {byteSignature}, types, {}, parameters);
```

Each supplied value replaces its variable and provides its signature,
including for a bare root. A nonconcrete value or missing concrete
signature is an internal error before traversal. An absent or `UNDEF`
slot uses the runtime declaration at that UID. The host must diagnose
missing parameter bindings first. Only pass compile-time bindings here.
See [specialization with bound parameters](types.md#specialization-with-bound-parameters).

Checking changes the graph in place. Use a fresh copy for each specialization.
Normal numeric rules apply. For example, adding a concrete integer parameter
to a literal uses the full parameter encoding and the literal value.

**Pass every live root together and read the updated roots afterward.**
The return value gives their signatures in the same order. The checker
records [result signatures](#signature-ownership) on the updated graph
alongside the IDs, member positions and conversions needed for execution.

## Entry points

```cpp
#include <arithmetic/check.h>
#include <cassert>

void checkRoots() {
    using namespace arithmetic;
    std::vector<Signature> variables = {{Signature::TYPE, 17, {4}}};
    Expression source = Expression::varOf(0);
    Signature result = checkTypes(source, variables);
    assert(result == variables[0]);

    SimpleOperationSet operations;
    std::vector<Operand> roots = {Operand::intOf(3), source.top};
    auto results = checkTypes(operations, roots, variables);
    assert(results[0].kind == Signature::INTEGER);
    assert(results[1] == variables[0]);
}
```

The single-expression overload checks `expression.top`. The graph overload
returns the signature of each `roots[i]` at position `i`, preserving order
and repeated requests. Pass resolved variable signatures indexed by UID.
An invalid UID, empty signature or unconstrained variable declaration
reports an internal failure. The checker returns an empty signature for
that root and continues checking independent roots.

Supply a [registry](types.md#provide-a-typeset) when an operation needs
a concrete type, member or term. The checker infers the expression's
own result. The [enclosing statement](#checking-a-root-in-the-sublanguage)
determines whether that result is acceptable.

## Looking up an operand signature

[`Operand::getSignature`](../arithmetic/operand.h) looks in a different
place for each kind of operand.

| Operand | Source of its signature |
| --- | --- |
| Bound constant | `Value::signature` |
| Unbound scalar literal | `scalarLiteral(value)` |
| Variable | `variables[uid]` |
| Computed result | `expressions[exprIndex]` |

Both vectors default to empty. Invalid indices, missing operations and
cycles produce internal diagnostics. Shared dependencies reuse the first
result, including an empty signature from a failed check. This avoids
repeating the same diagnostic. The checker skips unreachable operations.

## Signature ownership

Each checked operation owns its
result in `Operation::signature`. An `EXPR` operand stores only the index
of its producer. Every use, including a root held by the caller, reads
the signature from that operation through the containing graph.
Use `operand.signature(operations)` for any data operand after checking.
The graph must contain the referenced producer. Calling `signature()`
without a graph works for variables and constants. An expression without
a graph or with a missing producer reports an internal failure.

For example, in `(a + b) * a` with two unsigned eight-bit inputs,
the addition owns the nine-bit result. The first input of the
multiplication points to the addition. If another consumer needs a
conversion, its `CAST` owns the target signature and points to the
same addition. A folded constant carries its own signature. A variable
still gets its type from its declaration and can cache it locally.

### Operation identity

Include the result signature in operation equality, ordering and duplicate
elimination. Otherwise sorting `x + y` and `y + x` could merge results
from different type families. Compare signature presence first. A checked
operation differs from an unchecked one. Two unchecked operations retain
structural comparison. Never compare two empty signatures directly.
For two checked operations use [signature identity](types.md#compare-signatures).
References still compare by kind and index.

### Rechecking and invalidation

[Cleanup](rewriting.md) keeps concrete numeric operands separate when
folding only part of the operation would introduce a bare literal.

- On first inference select the [numeric family](numeric-inference.md#choosing-a-type-family)
  before sorting. A type-preserving rewrite retains that selection.
  Recompute the required encoding from the updated inputs. Keep the
  previous concrete result of the same numeric kind when it
  [accommodates](types.md#check-numeric-representability) that encoding.
  This needs no registry lookup. If a commutative operation needs a new
  specialization, use the retained family even after sorting.
- [Substitution](expressions.md#transform-an-expression) invalidates the
  affected operation and all dependent results. `substitute(from, to)`
  treats every match as a change. `substitute(mapping)` invalidates only
  when a reference changes. Rechecking infers results afresh, including
  family selection. A type-preserving renumbering keeps the producer's
  signature intact. Rechecking cannot recover discarded call parameters.
- [Extraction](rewriting.md) clears both the edited and extracted result
  signatures. Use graph-level `extract` to invalidate downstream consumers
  as well. `Operation::extract` only has access to the two local operations.
- [Rule replacement](rewriting.md) invalidates the matched operation and
  dependent results for full and partial matches, including expression
  replacements. The [checked overload](rewriting.md#verify-a-replacement-during-development)
  rechecks all affected results and diagnoses incompatible changes.
- Ordinary rechecking retains a [sufficient encoding](numeric-inference.md#retaining-a-checked-encoding).
  Deliberate [narrowing](../proposals/numeric-lowering.md) is pending.

### Current implementation

`Operation::signature` defaults to empty. Both operation equality and
`areSame(Expression, Expression)` compare it through `sameOperator`.
Replacing the operator and inputs with `Operation::set` clears the field.
The checker records the result on each visited operation and clears it
on failure. Inserted casts carry their target signature immediately.
During traversal, temporary vectors supply the [current input signatures](#looking-up-an-operand-signature)
even when a producer folds away. See [storage and writeback](implementation-details.md#operand-cache-storage).

When a direct variable changes type ID or an expression input changes
type during the current traversal, the checker selects the numeric result
afresh. Folding and
runtime evaluation [copy checked signatures](evaluation.md#input-encodings)
onto each temporary argument before dispatch.

## Operation coverage

| Expression | What checking does |
| --- | --- |
| Literals, resolved named values and variables | Read a stored signature, infer a scalar kind or look up a UID. |
| Identity, gates, comparisons and arithmetic | Apply the [operator rules](#inferring-one-operation) below. |
| [Digit selection](numeric-inference.md#scalar-digit-selection) | Check the numeric encoding, integer position and known bounds. Resolve one unsigned digit in the input radix. |
| [Shifts](numeric-inference.md#shifts) | Preserve the concrete numeric input encoding. Require a scalar integer count and reject known negative counts after folding. |
| [Ternary selection](types.md#infer-a-ternary-result) | Require a scalar Boolean condition and check both branches before folding. |
| [Member](types.md#resolve-a-member-of-a-known-type) | Fold [declarations](types.md#select-a-declaration-through-a-type) through type identifiers, cache named field positions or check constant anonymous positions. |
| [Anonymous structure](evaluation.md#structure-construction) | Infer the ordered layout from concrete fields. |
| [Named structure](types.md#construct-a-named-structure) | Resolve the type, check arity and bind fields in declaration order. |
| [Typed array](types.md#construct-a-homogeneous-array) | Take the first operand as a type identifier and check each remaining operand against it. |
| [Index](types.md#index-an-array-signature) or [slice](types.md#slice-an-array-signature) | Check integer indices and known bounds. A slice requires a constant length. |
| [Cast](#casts) | Resolve the target and select an intrinsic conversion or a constructor. |
| [Invocation or call](#graph-resolution) | Specialize a type or select a term and check its ordered outputs. |

**Limits.** Mixed arithmetic needs
[known bounds and spacing](numeric-inference.md#mixed-arithmetic). See [TODO](../TODO) for
remaining work.

## Inferring one operation

`Operation::getSignature(func, args, types)` takes operand signatures
in operation order. The member overload `op.getSignature(variables,
expressions, types)` gathers them through `Operand::getSignature` and
calls the same dispatcher. Pass named vectors or explicit
`std::vector<Signature>{}` for empty inputs to the member overload
because a bare `{}` can select the static overload's integer parameter.

| Operation | Operand count | Result |
| --- | --- | --- |
| `IDENTITY` | One | The complete input signature |
| `TRUTHINESS` | One scalar Boolean or wire | Scalar wire using the same encoding rule as `VALIDITY` |
| `SYNC` | Two operands with validity | First operand’s signature, without a writable location |
| `VALIDITY`, `WIRE_NOT` | One | Scalar wire |
| `WIRE_AND`, `WIRE_OR`, `WIRE_XOR` | One or more | Scalar wire |
| `BOOLEAN_NOT` | One | Scalar Boolean |
| `BOOLEAN_AND`, `BOOLEAN_OR`, `BOOLEAN_XOR` | One or more | Scalar Boolean |
| `EQUAL`, `NOT_EQUAL` | Two compatible data operands | Unconstrained `BOOL` for two unconstrained operands, registered `bool` otherwise |
| `LESS`, `LESS_EQUAL`, `GREATER`, `GREATER_EQUAL` | Two compatible numeric scalars | Unconstrained `BOOL` for two unconstrained inputs, registered `bool` otherwise |
| `NEGATIVE` (sign test) | One integer or real scalar | Unconstrained `BOOL` for an unconstrained input, registered `bool` otherwise |
| `INVERSE` | One concrete fixed-point scalar | [Reflected grid](numeric-inference.md#fixed-point-inverse) with one extra digit |
| `NEGATION` | One numeric scalar | Preserve the unconstrained kind or infer a [signed encoding](numeric-inference.md#negation) |
| `ADD` | One or more compatible numeric scalars | [Width for the whole sum](numeric-inference.md#addition) or the common unconstrained kind |
| `SUBTRACT` | Same inputs as `ADD` | [Signed difference](numeric-inference.md#subtraction) for multiple inputs with a concrete operand, input signature for one input, or the common unconstrained kind |
| `MULTIPLY` | Same inputs as `ADD` | [Summed widths and offsets](numeric-inference.md#multiplication) or the common unconstrained kind |
| `INTDIV` | Two compatible numeric scalars | [Integer or fixed-point quotient](numeric-inference.md#division-and-remainder), ordinary real division for unconstrained reals |
| `INTMOD` | Two compatible integers | Integer remainder with the dividend's sign |

Ordering compares values directly. For an eight-bit unsigned `x`,
`x < 1000` keeps the full literal and still waits for `x` to become valid.
Concrete numeric operands may differ in family, width, signedness and
offset. Different radices require an explicit cast. Two unconstrained
inputs must have the same numeric kind. An unconstrained integer can
also compare with concrete fixed point. An unconstrained real needs
an explicit cast to compare with an integer.

Boolean operations require scalar Boolean operands. Unconstrained inputs alone
yield unconstrained `BOOL`. Mixing those operands with registered
`bool` inputs yields registered `bool`. A wire input is a type error.

Validity and wire operations accept mixed data types and reject terms.
Unconstrained inputs alone yield unconstrained `WIRE` without a registry lookup.
Any concrete data operand requires the registered scalar `wire` type.
Identity needs no registry and preserves term signatures as well as data.

An incorrect operand count produces an internal failure. A failed
operand propagates an empty signature without another diagnostic.
This checks one operation independently of graph traversal.

## Casts

See [cast operand layouts](implementation-details.md#casts-before-and-after-checking) for a worked example with both registry IDs.

Use `cast(member(module, "Buffer8"), source)` for a qualified alias.
For a template, supply arguments through `INVOKE` or omit the invocation
to use defaults. The checker resolves the target before selecting a
[constructor by type ID](call-resolution.md#conversions-and-operators).

```cpp
Expression target = invoke(member(module, "Buffer"), {width});
Expression expr = cast(target, source);
```

The [builder](../arithmetic/expression.cpp) stores
`cast("Buffer", source, {width})` as `[Buffer, width, source]` with
`numParams == 1`. The checker folds parameters before resolving the
target. Exact matches keep the intrinsic `[type, source]` layout.
They copy the value without exposing the source's writable location.

When the types differ and either is user-defined, the checker selects the target's
[constructor](call-resolution.md) and verifies one matching output.
The operation remains `CAST` with operands `[type, term, source]` and
zero template operands. Rechecking reuses the IDs. Both evaluators pass
only the source to the caller by term ID. Constant folding also requires
a constant input, an eligible constructor and a constant caller.

Intrinsic casts retain `[type, source]`. Both evaluators read the checked
target signature, including for aliases. Numeric casts with an encoding
use `convertNumeric` to floor and wrap without warning. For example,
`cast("fixed", Expression::realOf(-1.75), {Expression::intOf(8)})`
folds to −2. An implicit binding of the same literal warns about precision
loss. Runtime evaluation needs no registry. A concrete numeric
conversion requires positive width and radix of at least two. Missing
encoding details indicate an internal error regardless of the target
name. Boolean and wire casts use the [value conversions](../arithmetic/value.cpp)
selected by signature kind. [Boolean rewrites](../arithmetic/rewrite.cpp)
still use labels for matching. Run `checkTypes` after a rewrite introduces
a label cast and before evaluating it.
[Implicit cast insertion](contextual-inference.md#explicit-conversions-at-each-use)
covers equality, inequality, ternary branches, typed array elements
and structure fields. Use `checkRoot` for a
statement destination.

## Checking a root in the sublanguage

The sublanguage checks writability, guards and return types. For example,
`checkTypes` folds `1 + 2` to `3` and returns an unconstrained `INTEGER`.
Only the assignment tells us that the destination is `fixed<8>`.

For an assignment, infer both sides and validate the updated destination
before any cleanup. For example, given two roots in one graph:

```cpp
auto inferred = checkTypes(operations, roots, variables, types);
if (inferred[0].empty() || inferred[1].empty()) return false;
if (!checkWritable(operations, roots[0])) return false;
return !checkRoot(operations, roots[1], inferred[1], inferred[0], types).empty();
```

`checkWritable` follows identity, member and array selections back to a
variable. For an anonymous constructor it checks every required field
recursively. A positional selection requires only the selected subtree.
It reports a compiler error for a computed destination, even
when the same root is a legal source. For example, `x * 1 := y` must fail
before simplification can expose `x`. A bound template parameter has
already become a constant. Dynamic bounds still need runtime checks.

For a wire guard, check against the declared wire signature. Use
`isTrue(p)` when Boolean truth controls the guard. For a return, check
against the declared output type. For separate positional roots, the host
checks arity, validates every destination and binds each source in order
before allowing any writes. Use [positional selections](call-resolution.md#result-arity) to read multiple outputs. For one [unpacking action](actions.md#unpacking), compare the complete ordered layouts with `checkRoot`.

Pass the updated root and its inferred signature to `checkRoot` once the
sublanguage knows the concrete destination type.

```cpp
Signature checkRoot(OperationSet operations, Operand &root, Signature inferred,
                    Signature target, TypeSet types = TypeSet());
```

Skip this step if inference failed. To use one result in two assignments,
copy the operand for each destination. Both copies can share a runtime
producer.

```cpp
Operand narrowUse = roots[i];
Operand wideUse = roots[i];
Signature a = checkRoot(operations, narrowUse, results[i], narrow, types);
Signature b = checkRoot(operations, wideUse, results[i], wide, types);
```

An exact data match preserves the operand and any writable reference.
The helper accepts compatible unconstrained results and converts between
concrete numeric scalars of the same radix. It converts known values in
place, warning on established precision loss or overflow. For runtime
values it appends a resolved cast and updates only the supplied operand.
It returns the destination signature.

For example, adding two `uint<8>` values of 200 gives a nine-bit sum of
400. Assigning it to `uint<8>` yields 144. Other uses still see 400.
A concrete fixed-point value can convert to an integer here. An
unconstrained real literal still requires an explicit cast to integer.

Cross-radix and user-defined conversions require explicit casts. An incompatible type or array shape produces a
compiler error and an empty signature, leaving the operand unchanged.
Missing signatures or an unconstrained target indicate a compiler bug.

## Constant arithmetic and precision

Unconstrained arithmetic requires numeric operands of the same kind. The
checker rejects `1 + 2.5` and `1 == 1.0` before folding. Mixing these
literal kinds requires an explicit cast. A concrete fixed-point target can accept either literal
independently under the [binding rules](contextual-inference.md#numeric-compatibility-and-diagnostics).

Checked folding passes the converted copies to the evaluator. Two
operands bound to the same fixed-point type may still have different
payload tags. Equality compares those values exactly.

For both `T<1 + 2.5>` and `T<2.5 + 1>`, ordinary `tidy()` leaves the
mixed pair in place. The checker reports the error before registry lookup,
whether or not cleanup has run.

The checker rejects a [known zero divisor](decisions.md#arithmetic) in
division, remainder and inverse after remapping folded operands.
The dividend can still depend on runtime data.

**Temporary precision limit.** Checked folding uses the existing
`int64_t` and `double` payloads. Integer overflow, division by zero and
non-finite arithmetic results can prevent an otherwise valid enclosing
expression from folding. Finite real operations and conversion of large
integers to `double` can silently round. For example, adding one to the
real value 2⁵³ and subtracting 2⁵³ can yield zero. The intended exact
result is one. Unlimited precision from literal input through registry
arguments remains deferred (see [TODO](../TODO) under Deferred work).

## Graph resolution

The graph checker handles `INVOKE` directly because the registry needs
the parameter values. A selected template uses `specializeType` with its
declaration ID. Unqualified targets use [contextual lookup](types.md#resolve-an-unqualified-type). The checker returns the resolved kind and ID
and replaces the operation with its resolved value. A missing registry,
unresolved argument or failed lookup reports an internal failure and
replaces the invocation with `UNDEF`. Failed dependencies suppress outer
lookups and duplicate diagnostics. For partial specialization use
[`tidy` in partial mode](types.md#partial-and-final-resolution).

A term target stays symbolic during partial cleanup and fails final
checking. Use `CALL` to represent a parameterized call.
The checker folds template operands and passes their values and the
explicit input signatures to `specializeTerm` for `CALL`. The overload ID
comes from contextual lookup or a selected declaration. An instance
selection supplies the first runtime operand after specialization.
A failed selection skips the term signature query and suppresses enclosing lookups.

For example, `call("foo", {x}, {width})` with `width = 7 + 1` and a
Boolean variable `x` can resolve to term 17. If `termSignature(17)`
lists one output, the checker stores `[TERM(17), x]` and clears
`numParams`. A member receiver stays first among the runtime operands.
The checker [binds runtime arguments](call-resolution.md#resolve-a-call-and-query-its-outputs)
using the same record’s `inputs`. Rechecking queries inputs and outputs by ID
without selecting an overload again.

A zero-input call such as `ready()` can produce a value. Using a term
with zero outputs in an expression is a compiler error. Multiple outputs form an
[ordered anonymous signature](call-resolution.md#result-arity).

### Folding eligible calls

Pass a `CallerConstExpr` as the last argument to either `checkTypes`
overload to enable call folding. For example, given a registry and caller,
`checkTypes(expr, {}, types, caller)` can resolve `fixed<increment(7)>`
in one pass. The checker selects `increment`, checks the record’s `isConstExpr` flag,
and calls the host with `7` only if the host permits constant execution.
The returned `8` keeps the selected output signature and feeds the
enclosing type lookup. A shared call executes once per checking pass.

Without a caller, with a variable input or with a runtime-only term,
the selected call stays in the graph. Such a call cannot supply a required
constant template argument. Direct [constant evaluation](evaluation.md#calls-and-type-services)
also checks eligibility. Runtime dispatch is unaffected.

A folded named structure retains its registry ID. On subsequent checks,
`Operand::getSignature` returns `TYPE` with that ID without a registry
lookup. A folded tuple retains its concrete anonymous signature, so
rechecking it needs neither a registry lookup nor another call. An
untyped structure constant still reports an internal failure.

### Inline folding during traversal

Consider `Channel<Buffer<W + 1>>` after substituting `W = 7`.

1. The checker infers `INTEGER` for the addition and folds it to `8`.
2. The registry receives `Buffer` and the value `8`. The checker replaces
   that invocation with the resolved type value.
3. The registry receives `Channel` and the resolved buffer type. The
   caller gets the updated root and its signature.

One dependency walk handles all three steps. No separate cleanup pass is needed.

Internally, `UpIterator` visits dependencies first. A temporary vector
holds signatures by original operation index. A separate mapping tells
each consumer which operand now supplies the value. Keeping these
separate lets one shared result feed [several encodings](contextual-inference.md).
See [implementation details](implementation-details.md) for the mutation
order and operand layouts.

A folded concrete value carries its signature into the next check, even
for an empty slice with bounds `{0, 8}`. A checked operation also returns
its signature with its runtime result. Values stored in simulator state
can still carry stale signatures.
