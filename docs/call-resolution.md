# How the host resolves calls

For `foo<8>(flag)`, the checker knows the name, the value `8` and the
signature of `flag`. The host knows which overload implements that call.
Once selected, its ID is enough to execute it.

See the [registry interface](types.md#provide-a-typeset) for the required
methods and [integration example](integration.md#execute-a-host-function)
for a working caller.

## Argument access

For a compatible input type, `f(3)`, `f(x + 1)` and `f(buffer[i])` all
pass values. No argument needs a writable location. The same rule applies
to a method receiver. A function returns its non-channel outputs as
[read-only results](decisions.md#term-selection).

Only channel arguments can carry outputs back to the caller. A process
runs indefinitely and communicates through `send` and `recv`. Neither
operation grants permission to assign to the caller's variable.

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
The registry interface exposes signatures and IDs while these structures
remain available to declaration consumers.

## Build a call with an expression target

`call(target, args, params)` accepts a name or an expression. Both forms
store the target first, then the optional template parameters counted by
`numParams`, then the explicit inputs. For example, the following builds
`geometry.distance<8>(a, b)`.

```cpp
auto target = member(Expression(Value::typeOf("geometry", moduleId)), "distance");
auto expr = call(target, {a, b}, {Expression::intOf(8)});
```

The module expression must resolve to a type identifier.

## Resolve a call and query its outputs

For a bare name the checker requests `resolveMember(-1, name)`. A qualified
selection such as `geometry.distance` already supplies an overload ID.
The checker passes that ID to `specializeTerm(id, false, params, args)`
even for a single function. The host matches static candidates, applies
defaults and diagnoses missing or ambiguous matches once. A negative ID
ends lookup. The module or type contributes no runtime input.

For `call(member(point, "distance"), {other})`, the checker looks up
`distance` on the concrete type of `point`. The host receives the same
overload ID as for `Point.distance`, with `hasReceiver=true`. It filters
for instance methods before matching the signature of `other`. A failed
match never retries static methods.

The checker keeps the remapped object on the selection, even for a
constant object. Each call copies the object edge into its first input.
Two calls sharing a selection can choose different terms while sharing
one evaluation of the object. Identity wrappers forward the selection.

Each use is checked independently. If the roots are `point.distance` and
`point.distance(other)`, the first receives a compiler error and an empty
signature. The second still captures `point` and resolves normally.
A static selection such as `geometry.distance` can remain a compile-time
overload identifier because it carries no object.

On success the checker fetches `termSignature(id)` once. It validates the
ordered `outputs`, binds `inputs` and uses `isConstExpr` to decide whether
the host may fold the call. Rechecking fetches a fresh record by ID.

| Call | Receiver | Template values | Arguments | ID | Outputs by ID |
| --- | --- | --- | --- | --- | --- |
| `foo<8>(flag)` | empty | `8` | `bool` | 17 | `bool` |
| `foo<8>(word)` | empty | `8` | `fixed<8>` | 23 | `fixed<8>`, `bool` |
| `channel.peek<8>(word)` | `Channel` | `8` | `fixed<8>` | 31 | `bool` |

A bound variable contributes different information depending on where
it appears. In `foo<W>(x)`, the registry receives the typed value of `W`
as a template argument and the signature of `x` as an input. In `foo(W)`,
the input signature of `W` selects the overload. Two bindings with the
same payload but different widths can select different terms.

The IDs are illustrative. The same specialization and overload always
return the same ID. Match concrete signatures exactly, including ordered
bounds. The host validates unconstrained arguments against the selected
parameters. Report missing or ambiguous matches once.

The [registry contract](decisions.md#term-selection) requires concrete
input and output signatures for a specialized term. A caller can supply
an unconstrained literal or a runtime choice between literals. The checker
reports an internal error if the registry supplies an open signature.

The `inputs` vector lists the selected parameter
signatures in the order the caller receives values. For the examples above,
term 17 returns `[bool]`, term 23 returns `[fixed<8>]`, and term 31 returns
`[Channel, fixed<8>]`. Include a method receiver exactly once, first.
A constructor takes only its source value because the target type is lookup
metadata. A free call with no arguments returns an empty list. Template
parameters are already captured by the ID.

After validating the output, the checker uses `inputs` to bind each
argument before folding or executing the call. Exact matches pass through.
For an unconstrained argument and a compatible concrete parameter, the
checker converts a literal copy or inserts a [cast at that use](contextual-inference.md#explicit-conversions-at-each-use).
Rechecking uses the selected ID and checks the inputs again. A missing
signature or incorrect input count indicates a registry or graph error.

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
[subtraction](numeric-inference.md#subtraction) and [multiplication](numeric-inference.md#multiplication) use the leftmost concrete operand's
ID for the whole operation.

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

## Result arity

A zero-input call can supply a value. A zero-output call is a compiler
error in an expression. Every output must be concrete. A single output
supplies the result signature directly. Constructors must return exactly
one value of the target type.

For multiple outputs the checker stores the ordered signatures in
`Signature::ANONYMOUS`. In the [overload example](#resolve-a-call-and-query-its-outputs),
term 23 produces a pair with `fixed<8>` at position 0 and `bool` at
position 1. Rechecking queries the outputs by ID again. Both callers return
[one anonymous structure](evaluation.md#calls-and-type-services).

Use `member(result, 0)` to read the first output. For both outputs,
build two selections over the same call operand in one graph. Given
a call operand `result` in `ops`, use [multi-root evaluation](evaluation.md#evaluate-several-roots-together)
to execute it once.

```cpp
Operand data = ops.pushExpr(Operation(Operation::MEMBER, {result, Operand::intOf(0)}));
Operand ready = ops.pushExpr(Operation(Operation::MEMBER, {result, Operand::intOf(1)}));
vector<Operand> roots = {data, ready};
auto outputs = checkTypes(ops, roots, variables, types);
// After successful checking, both values are read-only.
auto values = evaluate(ops, roots, state, types, caller);
```

## Conversions and operators

The registry can select a constructor by concrete target ID. For example,
an alias for `Buffer<8>` and a `Buffer` with a default width of eight
share the same ID and constructor set.

```cpp
Member set = types.resolveMember(target.id, "");
if (set.type.kind == Signature::UNKNOWN) return -1;
if (set.type.kind != Signature::OVERLOAD || set.type.id < 0 || set.index != -1) {
    internal("", "invalid constructor overload set", __FILE__, __LINE__);
    return -1;
}
return types.specializeTerm(set.type.id, false, {}, {source});
```

Only cast checking requests an empty name. Object and type member
expressions reject it before lookup. The host rejects empty names on
receivers `-1` and `-2`. It diagnoses a missing set once and returns
`{}`. For a missing or ambiguous overload it diagnoses the failure in
`specializeTerm` and returns a negative ID.

The set already identifies the target specialization. Only the source
is passed at runtime. Both `cast(typeExpression, source)` and
`cast("Buffer", source, {width})` use this path. The named form looks up
`Buffer` with `resolveMember(-1, "Buffer")` and applies the width during
type specialization. Rechecking uses the stored type and term IDs.

Arithmetic checks built-in operators intrinsically. Explicit conversions
involving a user-defined type use a constructor on the target. The host
must interpret aliases and defaults consistently for both type and
constructor lookup. See the [worked cast example](implementation-details.md#casts-before-and-after-checking).

See [unpacking](actions.md#unpacking) for tuple assignment and [registry extensions](../proposals/registry.md) for custom operators.
