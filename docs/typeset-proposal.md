# Proposal for TypeSet and call resolution

The [registry interface](types.md#provide-a-typeset) now exposes term
selection and output queries. The graph checker selects single-output calls.
Both evaluators dispatch by ID. Tuple results remain planned.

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
Avoid introducing an arithmetic-owned `Term` declaration. A result that
contains output signatures for one call is sufficient.

## Resolve a call and query its outputs

The host selects and validates an overload in `resolveTerm`. This replaces
the former name-only specialization step and the registry's Boolean
`TypeSet::checkTypes`. The graph checker `arithmetic::checkTypes` remains.

```cpp
struct TypeSet {
    Signature resolveType(std::string name, std::vector<Value> params);
    int resolveTerm(Signature receiver, std::string name,
                    std::vector<Value> params, std::vector<Signature> args);
    std::vector<Signature> termOutputs(int termId) const;
    bool isConstExpr(int termId) const;

    int resolveMember(int type, std::string name) const;
    Signature memberType(int type, int member) const;
};
```

`resolveType` returns the [canonical signature](types.md#provide-a-typeset)
including the built-in classification, specialization ID and numeric
encoding. Failure returns an empty signature. Term selection still returns an ID.

The `termOutputs` query returns signatures in declaration order.
Only query a successful ID. A negative ID signals failure. An empty output
list describes a successful call with no outputs. A later check of a
resolved call can recover its outputs directly from its ID.

`isConstExpr(id)` records permission to execute a specialization at
compile time. A host can provide a constant evaluator while withholding
permission for stateful terms. See [call folding](type-checker.md#folding-eligible-calls).

For free calls the receiver signature is empty. For member calls the
first runtime argument is the receiver. Both member builders use this
convention. Extract its signature for lookup and pass only the remaining
signatures in `args`. Keep the receiver first for execution. A member call
with no runtime arguments lacks a receiver.

| Call | Receiver | Template values | Arguments | ID | Outputs by ID |
| --- | --- | --- | --- | --- | --- |
| `foo<8>(flag)` | empty | `8` | `bool` | 17 | `bool` |
| `foo<8>(word)` | empty | `8` | `fixed<8>` | 23 | `fixed<8>`, `bool` |
| `channel.send<8>(word)` | `Channel` | `8` | `fixed<8>` | 31 | none |

The IDs are illustrative. The same specialization and overload always
return the same ID. Match concrete signatures exactly, including ordered
bounds. The host validates unconstrained arguments against the selected
parameters. Report missing or ambiguous matches once. No input signature
list comes back to arithmetic.

**Diagnostic boundary.** A signature alone cannot distinguish `1` from
`257` when both are unconstrained integers. For a call accepting
`ufixed<8>`, overload selection can accept both, but only the latter
overflows. Warn when the available value and target information establish
a loss. Skip the warning when lookup has only signatures. Keep the
ID-only return contract.

## Compile-time parameters

Keep the existing declarations for both `fixed` and `ufixed`. Width uses
`ufixed<16>`, offset uses `fixed<32>` and radix uses `ufixed<8>`. Offset
defaults to 0 and radix to 2. Apply ordinary fixed-point binding to these
parameters. For example, `8.0` is exact for width, while `8.5` warrants a
precision warning when binding to `ufixed<16>`. The warning does not
specify how to round the value.

## Interaction with substitution and cleanup

The [call builders](expressions.md) now store the name, template
expressions and runtime operands together in `CALL` or `MEMBER_CALL`.
`Operation::numParams` defaults to zero and counts template operands
immediately after the target. It excludes the receiver. Comparison and
graph copies preserve the distinction between `f<1>(2)` and `f(1, 2)`.
Any future canonical ordering must include the count.

`INVOKE` now specializes types only. The checker resolves calls by ID.

| Stage | Operands for `channel.send<W>(word)` | Parameter count |
| --- | --- | --- |
| Built | `[send, W, channel, word]` | 1 |
| After substitution and checked folding | `[send, 8, channel, word]` | 1 |
| Resolved | `[TERM(31), channel, word]` | 0 |

1. Fold template expressions to values and infer runtime signatures in
   the existing dependency walk. Preserve a deferred call during partial
   substitution. Keep nested type invocations eligible for folding.
2. Resolve the complete call and query outputs by ID. On success with
   one output, replace the target with the concrete term, erase the
   template operands and reset the count. Preserve shared dependencies
   that other roots still use.
3. Dispatch uses the same ID for constant and runtime
   evaluation and receive only runtime arguments, including any receiver.

`SignatureTemplate` uses only `resolveType`. The [caller interfaces](evaluation.md#calls-and-type-services)
consume the IDs produced by checked calls.
Passing terms as template parameters is deferred. If supported later,
term signatures will include argument types to identify the overload.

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

**Current direction.** Until encoding support exists, arithmetic implements
operator typing intrinsically. For example, validity produces a scalar
wire for data and rejects terms. Truthiness should use an intrinsic rule
for supported operand types. Neither operation needs registry call validation.
Read the built-in kind and fixed-point parameters from the resolved
signature. Intrinsic numeric casts use the same floor and wrap rules as
binding. Only implicit binding warns about precision loss and overflow.

**Constructor casts.** A conversion
between distinct types with a user-defined source or target requires an
explicit cast. This includes both directions across the built-in boundary.
Resolve an overloaded constructor on the target type. Use the target
signature as the member lookup receiver and the source signature as the
single input. Require one output exactly matching the target, including
its bounds. A missing overload or incompatible result is a compiler error.
The constructor has the same name and template parameters as its receiver
type. Lookup uses the receiver specialization's concrete template arguments
in declaration order. For example, a cast to `Buffer<8>` selects a member
named `Buffer` with template argument `8`. The source signature selects
the overload within that specialization.

The checker passes the same name and folded parameters to
`resolveType(name, params)` and `resolveTerm(target, name, params, {source})`.
Both lookups happen before the checker removes the template operands.
A host supporting aliases or default parameters must interpret the supplied
name and arguments consistently with the selected receiver ID.

Keep `CAST` in the checked graph. Retain the target signature and the
selected constructor ID separately. The target is lookup metadata and
has no instance to pass at runtime. Dispatch the source once through
`Caller` by term ID. Use `CallerConstExpr` only for eligible constructors
with constant inputs. Never perform overload lookup during simulation.
The resolved operands are `[type, term, source]`.

**Future direction.** Represent encodings as types and their custom
operators as ordinary terms with reserved names such as `operator+`.
Reuse unified call resolution for these implementations. There is no need
for a separate operator registry. Keep implicit conversions out of the
initial design and revisit them independently.

For structures, intrinsic member-wise equality is the default. A custom
`operator==` term will override that default once operator terms are
supported. Resolve it through the same host interface as other terms.

## First integration test

Use a recording host with stable IDs. Check `foo<8>(1)` with a single
`fixed<8>` parameter and Boolean output. Verify one selection, a separate
output query, removal of the template argument and identical dispatch IDs
in both evaluators. Recheck the resolved operation without repeating
selection. Reject an ambiguous literal call before querying outputs.

## Migration checks

- Resolve two calls with identical template values and different argument
  signatures. Share the template expression across both calls and a root.
- Test both member builders with the same receiver, including a method
  with no further arguments. Check that the receiver appears exactly once.
- Keep `f<1>(2)` distinct from `f(1, 2)` through graph cleanup.
- Reject mismatched widths, dimensions and arities without converting
  inputs. Verify that aliases still select the same implementation.
- Verify that constant and runtime dispatch receive the same concrete ID.
- Unpack mixed scalar and array outputs in order, execute the call once,
  and diagnose incompatible destinations.
- Keep intrinsic operator tests independent of term lookup. Audit host
  callers before removing declaration structures or changing interfaces.
