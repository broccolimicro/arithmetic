# Unified lookup and calls

[Decisions](../docs/decisions.md#specialization-calls-and-conversions) records
the agreed behavior. This proposal describes the arithmetic side of the
change. The companion in Bok is `lib/bok/proposals/modules-as-types.md`.

## What changes

Today [TypeSet](../arithmetic/type.h) resolves types and terms by name,
and named field lookup returns a signature and position. [Call checking](../arithmetic/check.cpp)
distinguishes `CALL` from `MEMBER_CALL`. Selected type templates already
survive `MEMBER` and specialize by ID in `INVOKE`. The current module tests
use constant structures containing identifiers.

Under the proposed design, `geometry` is a `Value::TYPE` identifying a
registered namespace. It has no array of declaration values. Arithmetic
asks the host what a name denotes. This keeps namespace search, aliases,
template defaults and overload matching in the registry.

## Proposed TypeSet boundary

Extend [named field lookup](../docs/types.md#resolve-a-member-of-a-known-type)
to return declarations with index −1. Keep the existing specialization
path for types and add one for terms.

```cpp
Member resolveMember(int receiver, string name) const;
Signature specializeType(int templateId, vector<Value> params);
int specializeTerm(int overloadId, bool hasReceiver, vector<Value> params, vector<Signature> args);
```

A receiver of -1 requests unqualified lookup. Bok searches the referring
module and tries global only for an absent name. An explicit type ID fixes
the namespace. A failed match in that namespace ends the search. Bok
distinguishes absence from invalid or ambiguous matches internally. On
final failure it reports the error once and returns an empty signature
with index -1. Arithmetic propagates the failure. A local declaration
called `bool` shadows the global name in source, while intrinsic requests
for `bool` and `wire` explicitly select the global module.

| Selection | What the checker receives | What survives |
| --- | --- | --- |
| `point.x` | Field signature and position | An indexed data access with its reference |
| `geometry.Point` | Concrete type ID | A type identifier |
| `geometry.Vector` | Type template ID | A declaration for specialization |
| `Vector<8>.Element` | Resolved alias signature | The underlying type identity |
| `geometry.distance` | Overload set ID | A compile-time call target |
| `point.distance` | Overload set ID | The selection and its object until call checking |

Only a field has a nonnegative position. Keep `memberCount` and `memberType`
for positional layouts. Declaration selection must never read a field,
forward a writable reference or affect aggregate validity. Numeric family
resolution and concrete term input, output and folding queries stay separate.

## When to apply defaults

Selecting `geometry.Vector` preserves its template ID even if the width
defaults to 8. In `geometry.Vector<16>`, the explicit invocation supplies
16. In a declaration requiring a concrete `geometry.Vector`, the host
applies defaults at that use. Neither use changes the shared selection.

The host must distinguish a bare use from an explicit invocation when
checking for an independent concrete declaration with the same name.
If both match a bare use, diagnose ambiguity there. A cached specialization
of the template counts only once.

## Follow a call through the graph

Use `CALL(target, params..., args...)` with the existing `numParams`
boundary. The target can be a bare name or an expression. Keep template
values together with the call until argument signatures are available.
A candidate set with one ordinary function takes the same path as an
overloaded template. Use [`Value::overload(id)`](../docs/values.md) for a
standalone compile-time target.

| Source | Before checking | After checking |
| --- | --- | --- |
| `f<8>(x)` | `CALL(f, 8, x)` | `CALL(TERM(12), x)` |
| `geometry.distance(a,b)` | `CALL(MEMBER(geometry,distance), a, b)` | `CALL(TERM(23), a, b)` |
| `point.distance(b)` | `CALL(MEMBER(point,distance), b)` | `CALL(TERM(34), point, b)` |

Lookup of `point.distance` uses the concrete type of `point` and returns
a different set from `geometry.distance`. The overload ID already identifies
the owner. Pass only the explicit argument signatures to `specializeTerm`.

`Point.distance` and `point.distance` share an owner and name. The sketch
uses `hasReceiver` to tell Bok whether the selection carries an object.
Bok filters candidates before matching arguments. A failed match never
retries the other form.

| Call | `hasReceiver` | Eligible candidates | Explicit arguments |
| --- | --- | --- | --- |
| `Point.distance(a, b)` | false | Static methods | `a, b` |
| `point.distance(b)` | true | Instance methods | `b` |

Free functions, module functions and constructors pass false.

For an instance method, keep the object operand on the selection. The
call reads that operand from the producer after remapping. Copy its graph
reference into the first runtime input without evaluating the producer twice.
An identity wrapper must preserve access to the original selection. Preserve
a shared selection until every consumer has been checked. Two calls can
select different terms from that same set. Never overwrite the shared
selection with the first call's chosen term.

Use the selected ID to validate and bind inputs in execution order.
Remove template operands and reset `numParams`. Rechecking, folding and
runtime evaluation use the concrete ID. An unresolved method cannot escape
as a runtime value. No bound-method object is needed. Existing builders
could lower to the new graph during migration.

## Casts and construction

For `cast(invoke(member(geometry, "Vector"), {width}), x)`, resolve the
type expression first. Ask the host for the concrete type's constructor
set and specialize against the source alone. The host recovers the target
bindings even if width was defaulted. An alias such as `Vec8` for
`Vector<8>` selects the same constructors as `Vector<8>`. Preserve the checked layouts
`CAST(TYPE, source)` and `CAST(TYPE, TERM, source)`. An identity conversion
needs no constructor. Positional `STRUCT` continues to validate data fields.

The checker must distinguish a newly folded target from a previously
checked intrinsic cast. Both can look like `CAST(TYPE, source)` today.
A user conversion must never bypass constructor lookup because of that
similarity.

## What to validate

Compare checking before and after partial cleanup, including a shared
receiver produced by a runtime call. Check failed overloads, rechecking,
argument order and identical folded and runtime results. Exercise a
zero-input static function and a method with no explicit arguments.
Verify that selecting a type or method leaves the data layout unchanged.

Test static and instance methods with identical explicit argument
signatures under one owner and name. Verify that each selection picks
its own method and fails when only the other form matches.
