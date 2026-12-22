# Unified lookup and calls

[Decisions](../docs/decisions.md#specialization-calls-and-conversions) records
the agreed behavior. This proposal describes the arithmetic side of the
change. The companion in Bok is `lib/bok/proposals/modules-as-types.md`.

## Named casts

Route `cast("Buffer", source, {width})` through the same declaration lookup
and [constructor selection](../docs/call-resolution.md#conversions-and-operators)
as expression targets. Verify that both forms select the same type and term
IDs, fold eligible conversions and dispatch the same runtime call.
