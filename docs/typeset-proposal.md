# How the host resolves calls

For `foo<8>(flag)`, the checker knows the name, the value `8` and the
signature of `flag`. The host knows which overload implements that call.
Once selected, its ID is enough to execute it.

See the [registry interface](types.md#provide-a-typeset) for the seven
methods and [integration example](integration.md#execute-a-host-function)
for a working caller.

## Keep declarations in the host

Arithmetic needs to know which circuit a call selects and what signatures
its outputs have. The host can answer both questions without exposing the
declaration or the circuit implementation.

| Responsibility | Owner |
| --- | --- |
| Store declarations, bind template arguments and defaults, and allocate concrete IDs | Host registry |
| Select an overload and report its ordered output signatures | Host registry |
| Look up a member's position and signature in a particular layout | Host registry |
| Traverse expressions, infer operand signatures and check intrinsic operators | Arithmetic |
| Execute a selected function | Host through the caller interfaces |

Keep `Signature`, compile-time values and concrete registry IDs at the
interface. Avoid `getType(id)` and `getTerm(id)`. The host chooses how to
represent, store and cache declarations. Arithmetic retains the expressions
needed to compute arguments and bounds.

The current [Type and Instance definitions](../arithmetic/type.h) and
[declaration templates](../arithmetic/template.h) have existing consumers.
Move declaration processing to the host before removing those structures.
Keep term declarations in the host as the registry expands.

## Resolve a call and query its outputs

The checker asks `resolveTerm(receiver, name, params, args)` to validate
the inputs and select a term. A free call uses an empty receiver.
A member call takes its receiver from the first runtime argument and
excludes it from `args`. A negative ID ends lookup. On success
`termOutputs(id)` returns the ordered result signatures.

| Call | Receiver | Template values | Arguments | ID | Outputs by ID |
| --- | --- | --- | --- | --- | --- |
| `foo<8>(flag)` | empty | `8` | `bool` | 17 | `bool` |
| `foo<8>(word)` | empty | `8` | `fixed<8>` | 23 | `fixed<8>`, `bool` |
| `channel.peek<8>(word)` | `Channel` | `8` | `fixed<8>` | 31 | `bool` |

The IDs are illustrative. The same specialization and overload always
return the same ID. Match concrete signatures exactly, including ordered
bounds. The host validates unconstrained arguments against the selected
parameters. Report missing or ambiguous matches once. Today the checker receives only the selected
ID and queries its outputs separately.

**Diagnostic boundary.** A signature alone cannot distinguish `1` from
`257` when both are unconstrained integers. For a call accepting
`ufixed<8>`, overload selection can accept both, but only the latter
overflows. Warn when the available value and target information establish
a loss. Skip the warning when lookup has only signatures. Keep the
ID-only return contract.

## Numeric specialization

`Signature resolveNumeric(int typeId, Signature encoding) const` selects
a registered numeric type. The host takes the family from `typeId` and
the requested kind, width, offset, radix and signedness from `encoding`.
The request can have an unset ID. Return the complete scalar signature
with a stable ID, or an empty signature if no specialization matches.
A host without numeric types can always return an empty signature.

For example, two unsigned families can each have a signed nine-bit
counterpart. The same encoding request yields different IDs depending
on which family the caller selects. [Negation](numeric-inference.md#negation)
uses the input type ID when widening. [Addition](numeric-inference.md#addition),
[subtraction](numeric-inference.md#subtraction) and [multiplication](numeric-inference.md#multiplication) use the first operand's
ID for the whole operation.

## Planned registry queries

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

## Compile-time parameters

Template arguments carry values, so the host can detect precision loss
when it knows the parameter encoding. For example, `8.0` is exact for
the [width parameter](types.md#built-in-declarations) of `fixed`, while
`8.5` warrants a warning. Term-valued parameters remain deferred.

## Interaction with substitution and cleanup

Only types use `INVOKE`. A call keeps its template arguments alongside
its runtime arguments until selection. Suppose `W` becomes `8`.

| Stage | Operands for `channel.peek<W>(word)` | Parameter count |
| --- | --- | --- |
| Built | `[peek, W, channel, word]` | 1 |
| After substitution and checked folding | `[peek, 8, channel, word]` | 1 |
| Resolved | `[TERM(31), channel, word]` | 0 |

Both callers receive the selected ID and the runtime arguments,
including the receiver once. [Constant folding](type-checker.md#folding-eligible-calls)
also requires explicit approval from the registry. See the
[operand layouts](implementation-details.md#calls-and-template-arguments)
for how the graph distinguishes `f<1>(2)` from `f(1, 2)`.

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
rules](types.md#structures-and-member-labels).

The current `Signature` describes a single kind, ID and shape.
`termOutputs(id)` carries the full output list. The checker diagnoses
multiple outputs as unsupported until the graph can store and unpack tuples.

## Operator typing now and later

Arithmetic checks built-in operators intrinsically. Explicit conversions
involving a user-defined type use a constructor on the target. The host
must interpret aliases and defaults consistently for both type and
constructor lookup. See the [worked cast example](implementation-details.md#casts-before-and-after-checking).

**Future direction.** Represent encodings as types and their custom
operators as ordinary terms with reserved names such as `operator+`.
Reuse unified call resolution for these implementations. There is no need
for a separate operator registry. Keep user-defined conversions explicit.

For structures, intrinsic member-wise equality is the default. A custom
`operator==` term will override that default once operator terms are
supported. Resolve it through the same host interface as other terms.
