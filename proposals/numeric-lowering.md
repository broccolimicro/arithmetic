# Numeric conversion and lowering

## Where to convert a value

Today [numeric.cpp](../arithmetic/numeric.cpp) converts known encodings
using the grid recorded in a signature. If user-defined numeric encodings
need different conversions, consider a separate encoder selected by
resolved type ID. Binding, folding and runtime evaluation should agree
on the numerical result. The sublanguage still chooses the physical
representation on wires.

## How far to propagate a destination width

Start with the [full-width graph](../docs/numeric-inference.md#why-the-carry-matters).
Suppose two uses share the sum of two eight-bit unsigned inputs.
One stores the sum in eight bits. The other divides it by two.

Backward precision analysis should combine the needs of all
consumers. With wrapping conversion, only the low eight bits of a sum
matter for an eight-bit assignment. The division needs
the carry too. If both uses share a sum, retain that carry and narrow
only the first use. Compare optimized implementations against the
full-width graph.
