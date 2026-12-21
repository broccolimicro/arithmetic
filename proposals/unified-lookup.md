# Unified lookup and calls

[Decisions](../docs/decisions.md#specialization-calls-and-conversions) records
the agreed behavior. This proposal describes the arithmetic side of the
change. The companion in Bok is `lib/bok/proposals/modules-as-types.md`.

## What changes

Today [TypeSet](../arithmetic/type.h) resolves types and terms by name,
and named field lookup returns a position. [Call checking](../arithmetic/check.cpp)
distinguishes `CALL` from `MEMBER_CALL`. Selected type templates already
survive `MEMBER` and specialize by ID in `INVOKE`. The current module tests
use constant structures containing identifiers.

Under the proposed design, `geometry` is a `Value::TYPE` identifying a
registered namespace. It has no array of declaration values. Arithmetic
asks the host what a name denotes. This keeps namespace search, aliases,
template defaults and overload matching in the registry.

## Proposed TypeSet boundary

The following sketches replace the name-based paths. Exact C++ spelling
and error reporting remain open.

```cpp
struct Member {
	Signature type;
	int index = -1;
};

Member resolveMember(int receiver, string name);
Signature specializeType(int templateId, vector<Value> params);
int specializeTerm(int overloadId, vector<Value> params, vector<Signature> args);
```

A receiver of -1 requests unqualified lookup. Bok searches the referring
module and tries global only for an absent name. An explicit type ID fixes
the namespace. A failed match in that namespace ends the search.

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

## Follow a call through the graph

Use `CALL(target, params..., args...)` with the existing `numParams`
boundary. The target can be a bare name or an expression. Keep template
values together with the call until argument signatures are available.
A candidate set with one ordinary function takes the same path as an
overloaded template. A possible representation is `Value::TERM` carrying
`Signature::OVERLOAD` for a standalone compile-time target.

| Source | Before checking | After checking |
| --- | --- | --- |
| `f<8>(x)` | `CALL(f, 8, x)` | `CALL(TERM(12), x)` |
| `geometry.distance(a,b)` | `CALL(MEMBER(geometry,distance), a, b)` | `CALL(TERM(23), a, b)` |
| `point.distance(b)` | `CALL(MEMBER(point,distance), b)` | `CALL(TERM(34), point, b)` |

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
bindings even if width was defaulted. Preserve the checked layouts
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

The representation of a bare type name with both a defaulted template
and a concrete candidate still needs a host contract. Preserve the
ambiguity diagnostic without losing explicit specialization by ID.
Also settle how the checker learns whether a selected callable needs an
object and how constructors are located through aliases.
