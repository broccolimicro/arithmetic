# Proposal for TypeSet and call resolution

**Status: design proposal.** The [current registry interface](types.md#provide-a-typeset)
remains in use. The responsibilities below reflect the agreed direction.
The C++ method names and return types are suggestions for review.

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

## Resolve a call in one request

Today's `checkTypes(func, args)` was intended to check **function calls**.
Its Boolean result cannot identify the selected overload or describe its
outputs. Today's `resolveTerm(name, params)` lacks the runtime argument
signatures needed to disambiguate overloaded functions.

Replace those two steps for calls with one host query. A possible interface
is shown below, omitting the library's interface macros.

```cpp
struct ResolvedCall {
    int termId = -1;
    std::vector<Signature> outputs;
};

struct TypeSet {
    int resolveType(std::string name, std::vector<Value> params);
    ResolvedCall resolveTerm(std::string name, std::vector<Value> params,
                             std::vector<Signature> args, bool member);

    int resolveMember(int type, std::string name) const;
    Signature memberType(int type, int member) const;
    Signature::Kind builtinKind(int type) const;
};
```

- `params` holds concrete template **values**. `args` holds the **signatures**
  of the runtime inputs. Resolution never needs their runtime payloads.
- For an explicit member call, put the receiver first in `args`, following
  the [current calling convention](evaluation.md#calls-and-type-services).
  The proposed `member` flag preserves the distinction from a free call.
- The request can use the existing `INTEGER`, `REAL`, `BOOL` and `WIRE`
  signature kinds for unconstrained arguments. A selected parameter
  supplies context for a [numeric literal](types.md#contextual-numeric-literals)
  or literal-only expression. For example, a `fixed<8>` parameter accepts
  `1.5`. The example response above still lacks a way to return selected
  parameter signatures to the checker. That interface remains open.
- Match concrete arguments exactly by kind, registry ID, rank and ordered bounds. Aliases
  already share IDs. No implicit casts, widening or reshaping.
- A successful ID identifies one concrete specialization and overload.
  Repeating the same lookup returns the same ID. A negative ID indicates
  failure. An empty output list alone cannot indicate failure.
- Report missing or ambiguous overloads to the user with the name,
  template arguments and input signatures. Decide which side formats
  diagnostics so each failure is reported once.

For example, suppose the host provides the following two implementations.

| Call | Template values | Input signatures | Selected ID | Outputs |
| --- | --- | --- | --- | --- |
| `foo<8>(flag)` | `8` | `bool` | 17 | `bool` |
| `foo<8>(word)` | `8` | `fixed<8>` | 23 | `fixed<8>`, `bool` |

The IDs are illustrative. If `word` has type `fixed<16>`, neither row
matches. Arithmetic must not silently narrow it to select ID 23.

### Interaction with substitution and cleanup

For `foo<W>(x)`, substituting `W = 8` makes the template argument concrete.
The call still needs the signature of `x`. In particular, an unknown input
list is different from the known empty input list in `foo<8>()`.

1. Keep folding type invocations such as `fixed<8>` as soon as their
   template arguments are concrete.
2. Preserve the name and template values of a term invocation until the
   call site supplies the input signatures. Do not allocate an overload-set
   ID. Two calls sharing the same `foo<8>` expression can select different
   implementations.
3. Resolve each call with the complete request. Associate the concrete
   term ID and output signatures with that call. Carry the ID through
   runtime and constant dispatch so the host can execute the chosen circuit.

This requires revisiting [invocation folding](../arithmetic/algorithm.cpp),
the type-to-term fallback in [signature evaluation](../arithmetic/template.cpp)
and the name-based [caller interfaces](../arithmetic/value.h).
Schedule final `requireConcrete` checks after the call has had access to its
input signatures. How to handle a standalone overloaded term reference
without a call site remains open.

## Represent multiple outputs

A term describes circuit behavior. Its ID identifies what runs. The output
signatures describe the data produced by that circuit.

- One output gives the call expression that output's signature.
- Multiple outputs form an anonymous structure (tuple) in declaration
  order. Preserve a separate signature for each position, including bounds.
  Unpacking checks arity and each destination's signature.

For example, unpacking the second call above into `(data, ready)` binds
`data` to output 0 and `ready` to output 1. Evaluate the call once and
project both results from that evaluation. A tuple can contain different
types and must preserve the existing [anonymous structure identity
rules](types.md#structures-and-member-labels).

The current `Signature` describes a single kind, ID and shape. The proposed
`outputs` vector conveys tuple information across the interface. How the
graph stores and unpacks that information, and whether a zero-output term
can appear in a value expression, remain open.

## Operator typing now and later

**Current direction.** Until encoding support exists, arithmetic implements
operator typing intrinsically. For example, validity produces a scalar
wire for data and rejects terms. Truthiness should use an intrinsic rule
for supported operand types. Neither operation should use `checkTypes`.
If a rule needs to distinguish built-in families or inspect fixed-point
parameters, define a narrow query for those facts. The exact query and
numeric result rules still need design.

**Future direction.** Represent encodings as types and their custom
operators as ordinary terms with reserved names such as `operator+`.
Reuse unified call resolution for these implementations. There is no need
for a separate operator registry. Keep implicit conversions out of the
initial design and revisit them independently.

For structures, intrinsic member-wise equality is the default. A custom
`operator==` term will override that default once operator terms are
supported. Resolve it through the same host interface as other terms.

## Migration checks

- Resolve overloads with identical template values and different input
  signatures, including two uses of a shared term expression.
- Reject mismatched widths, dimensions and arities without converting
  inputs. Verify that aliases still select the same implementation.
- Verify that constant and runtime dispatch receive the same concrete ID.
- Unpack mixed scalar and array outputs in order, execute the call once,
  and diagnose incompatible destinations.
- Keep intrinsic operator tests independent of term lookup. Audit host
  callers before removing declaration structures or changing interfaces.
