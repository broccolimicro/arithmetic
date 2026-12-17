# Extending the host registry

Today [call resolution](../docs/call-resolution.md) selects an overload
and asks the host for its outputs. Two problems remain at that boundary.
The checker needs the selected input encodings to convert arguments, and
it needs a way to represent more than one output. Keep declarations in
the host and preserve stable IDs across both steps.

## Queries after resolution

These additions are planned for [TypeSet](../arithmetic/type.h).

```cpp
std::vector<Signature> termInputs(int termId) const;
int memberCount(int typeId) const;
```

- `termInputs` gives the parameter signatures in execution order after
  overload selection. Use them to bind literals or insert casts on
  runtime arguments without repeating lookup. Include a member receiver
  once. A constructor's target type is lookup metadata, so its runtime
  input list contains only the source. Template parameters stay in the ID.
- `memberCount` gives the number of fields in a concrete structure.
  Check positional construction against that count, then query
  `memberType(typeId, i)` in declaration order.

For example, two calls can pass unconstrained integers `1` and `257`
to the same unsigned eight-bit parameter. Lookup sees the same signature
in both cases. Once the checker has the parameter signature it can warn
about the second value and bind a copy at that use. For a runtime value,
insert the conversion on the edge without duplicating its producer.

## Represent multiple outputs

A term describes circuit behavior. Its ID identifies what runs. The output
signatures describe the data produced by that circuit.

- Zero outputs produce a compiler error in an expression. Zero inputs are allowed.
- One output gives the call expression that output's signature.
- Multiple outputs form an anonymous structure (tuple) in declaration
  order. Preserve a separate signature for each position, including bounds.
  Unpacking checks arity and each destination's signature.

For example, unpacking the result of `foo<8>(word)` into `(data, ready)` binds
`data` to output 0 and `ready` to output 1. Evaluate the call once and
project both results from that evaluation. A tuple can contain different
types and must preserve the existing [anonymous structure identity
rules](../docs/types.md#structures-and-member-labels).

The current `Signature` describes a single kind, ID and shape.
`termOutputs(id)` carries the full output list. The checker diagnoses
multiple outputs as unsupported until the graph can store and unpack tuples.

## Custom operators

Represent encodings as types and their custom
operators as ordinary terms with reserved names such as `operator+`.
Reuse unified call resolution for these implementations. There is no need
for a separate operator registry. Keep user-defined conversions explicit.

For structures, intrinsic member-wise equality is the default. A custom
`operator==` term will override that default once operator terms are
supported. Resolve it through the same host interface as other terms.

See [TODO](../TODO) sections 4.3 and 4.4 for implementation and host tests.
