# Unified lookup and calls

[Decisions](../docs/decisions.md#specialization-calls-and-conversions) records
the agreed behavior. This proposal describes the arithmetic side of the
change. The companion in Bok is `lib/bok/proposals/modules-as-types.md`.

## Finish migrating instance calls

[Call resolution](../docs/call-resolution.md) captures the object when a
call consumes a method selection. Reject unconsumed instance selections
before runtime evaluation. Migrate the legacy builders and retire
`MEMBER_CALL` after callers use the unified layout.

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
