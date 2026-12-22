# Unified lookup and calls

[Decisions](../docs/decisions.md#specialization-calls-and-conversions) records
the agreed behavior. This proposal describes the arithmetic side of the
change. The companion in Bok is `lib/bok/proposals/modules-as-types.md`.

## Casts and construction

For `cast(invoke(member(geometry, "Vector"), {width}), x)`, resolve the
type expression first. Use the [constructor registry interface](../docs/call-resolution.md#conversions-and-operators)
to select the conversion. Preserve the checked layouts
`CAST(TYPE, source)` and `CAST(TYPE, TERM, source)`. An identity conversion
needs no constructor. Positional `STRUCT` continues to validate data fields.

The checker must distinguish a newly folded target from a previously
checked intrinsic cast. Both can look like `CAST(TYPE, source)` today.
A user conversion must never bypass constructor lookup because of that
similarity.
