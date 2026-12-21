# Unified lookup and calls

[Decisions](../docs/decisions.md#specialization-calls-and-conversions) records
the agreed behavior. This proposal describes the arithmetic side of the
change. The companion in Bok is `lib/bok/proposals/modules-as-types.md`.

## Capture an instance receiver

[Free and static calls](../docs/call-resolution.md) already specialize
selected overloads by ID. Extend that path to instance methods.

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
