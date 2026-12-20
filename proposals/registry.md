# Template binding and custom operators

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

See [MIGRATION](../MIGRATION) for production registry tests and [TODO](../TODO) for deferred template arguments.
