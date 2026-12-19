# Multiple outputs and custom operators

## Bind template parameters

The host specializes one declaration at a time. Consider
`Buffer<W, D = W * 2, initial: fixed<W> = 0>` with a member
`fixed<W> data[D]`. For `Buffer<8>` the host:

1. Checks the supplied width against its declaration and binds 8 to W's UID.
2. Checks and evaluates the omitted depth's default using that binding,
   then binds 16 to D's UID.
3. Requests `fixed<8>` from the registry, binds the default 0 to that
   concrete signature and records the typed value for `initial`.
4. Evaluates the members with the completed bindings. The member `data`
   has the ID of `fixed<8>` and bounds `{16}`.

Each nested lookup receives evaluated arguments. The host binds them to
the nested declaration's own UIDs. It can reuse an existing specialization
or register the completed result under a stable ID. The original template
remains available for other bindings.

Validate supplied argument counts and diagnose missing or circular
bindings before registering the result. Compare with the [test registry](../docs/types.md#specialization-with-bound-parameters).

## Substitution compatibility

Enforce the [substitution contract](../docs/decisions.md#graph-ownership-and-checking)
at the replaced operand. Checking only the consumer misses bare roots
and consumers that accept several incompatible types. Both substitution
overloads currently replace edges and clear dependent signatures without
checking compatibility. A new variable may have no cached declaration.
Plan how to compare the original and replacement signatures before the
original information is lost, including when checking must be deferred.

Exercise T14 in [BUGS](../BUGS), constructor arguments, free calls and
member receivers. Keep the selected target and term IDs. An incompatible
compiler substitution requires an internal diagnostic. A user writing
an invalid cast or call still gets a compiler error at initial resolution.
Verify compatible substitutions and symbolic template binding as well.

## Represent multiple outputs

Build on the [existing output query](../docs/call-resolution.md#result-arity).
Represent multiple results as an anonymous tuple in declaration order.
Preserve each position's signature and bounds. Check unpacking arity and
each destination signature.

For example, unpacking the result of `foo<8>(word)` into `(data, ready)` binds
`data` to output 0 and `ready` to output 1. Evaluate the call once and
project both results from that evaluation. A tuple can contain different
types and must preserve the existing [anonymous structure identity
rules](../docs/types.md#structures-and-member-labels).

**Agreed layout.** The registry owns the anonymous structure and its
temporary layout ID. Keep the ID valid throughout checking and all graph
uses. Reuse `memberCount` and `memberType` for positional queries. Decide
how the host supplies the ID and distinguishes anonymous layouts from
named types. Current structure checking requires a name, and simply
assigning a concrete ID would affect typed equality and deduplication.

**Agreed execution.** Add a multi-root `evaluate` overload. Traverse the
union of reachable operations once with a shared vector of intermediate
`ValRef` results. Collect roots in request order, including repeated
roots, bare variables and constants. Check that a shared call executes
once per invocation even when several outputs are selected.

### References during unpacking

**Agreed.** Extend `Reference` recursively for anonymous structure
construction. Keep locations in `ValRef::ref` alongside the value snapshot.
Retain a slot for every member, including computed values with no
reference. Named structure and array construction produce values only.
A stored structure or array still has its usual direct reference.

For `{buffer[i], ready} := foo(x)`, evaluate the destination against one
snapshot. Capture the selected index and the reference to `ready`. Match
the ordered outputs to those references. Check the complete shape,
types and writability before accumulating any writes. Test repeated
and overlapping destinations through the existing intersection path.

Member selection must distinguish a direct reference, where it extends
the path, from an aggregate reference, where it selects a child.
A missing reference and a partially writable aggregate are different.
For `{{x, y}, z + 1}`, the first pair and its leaves remain writable,
but the outer structure cannot receive a whole assignment.

Audit [state access](../arithmetic/state.cpp) before passing aggregate
references to it. The current implementation uses one UID and slice.
Verify whole writes, rejected writes with no partial effects, and
selection from mixed aggregates. Keep independently requested graph
roots separate from the members of one aggregate destination.

## Term parameters

Defer term-valued template parameters until term
signatures can describe their input types.

## Custom operators

Represent encodings as types and their custom
operators as ordinary terms with reserved names such as `operator+`.
Reuse unified call resolution for these implementations. There is no need
for a separate operator registry. Keep user-defined conversions explicit.

For structures, a custom `operator==` term will override
[intrinsic equality](../docs/types.md#infer-equality-and-inequality). Resolve it through the same host interface as other terms.

See [TODO](../TODO) sections 4.3 and 4.4 for implementation and host tests.
