# Expression type checker

**Agreed result contract.** After checking, invocation and resolution,
return only the signatures of the requested roots. Intermediate signatures
and operand constraints are temporary. The graph must contain everything
needed to execute the resolved operations without consulting a typing table.

**Current scope.** Both overloads in [algorithm.h](../arithmetic/algorithm.h)
check scalar literals, resolved named structures, variables, identity, validity, wire and Boolean
operations, equality, inequality, member selections, typed arrays, indexing, slicing, constant
arithmetic and concrete template invocations.
They fold checked constants in place. Pass all live roots together and
use the updated operands in `roots` or `expression.top` afterward.
The sublanguage helper below is planned. Undefined roots, unsupported
constant kinds and unsupported operations report internal failures.

## Entry points

```cpp
#include <arithmetic/algorithm.h>
#include <cassert>

void checkRoots() {
    using namespace arithmetic;
    std::vector<Signature> variables = {{Signature::TYPE, 17, {4}}};
    Expression source = Expression::varOf(0);
    Signature result = checkTypes(source, variables);
    assert(result == variables[0]);

    SimpleOperationSet operations;
    std::vector<Operand> roots = {Operand::intOf(3), source.top};
    auto results = checkTypes(operations, roots, variables);
    assert(results[0].kind == Signature::INTEGER);
    assert(results[1] == variables[0]);
}
```

The single-expression overload checks `expression.top`. The graph overload
returns the signature of each `roots[i]` at position `i`, preserving order
and repeated requests. Pass resolved variable signatures indexed by UID.
An invalid UID, empty signature or unconstrained variable declaration
reports an internal failure. The checker returns an empty signature for
that root and continues checking independent roots.

Both overloads infer the expression's own result. Neither accepts an
expected root type. A constant root can therefore return `INTEGER`,
`REAL`, `BOOL` or `WIRE`. The sublanguage decides whether that result
is legal in its enclosing statement. Operations inside the expression
still impose their own operand constraints.

The free function checks expressions. The registry exposes `resolveTerm`
and `termOutputs` for single-output call checking.
The variable vector is indexed directly by UID.
Use a registry when required by a reachable operation.

## Looking up an operand signature

[`Operand::getSignature(variables, expressions)`](../arithmetic/operation.h)
mirrors `Operand::get`. Both signature vectors are passed by const
reference and default to empty. Bound constants use `Value::signature`. Unbound scalar constants use
`scalarLiteral`, variables
use their UID and expression references use the producing operation's
`exprIndex`. An expression result can still be unconstrained. Resolved
type and term values keep their registry IDs on subsequent checks.

An out-of-range expression index reports an internal failure. An existing
empty result propagates an earlier failure without another diagnostic.
The checker uses `UpIterator` to visit reachable operations in dependency
order. It stores each operation's signature at its expression index for
the duration of the check. Shared dependencies and repeated operation
roots reuse the same result, including failures. Unreachable operations
are skipped. Missing operations and cycles report internal failures.

## Operation coverage

| Path | What works today |
| --- | --- |
| Signature dispatch | The operations in the table below. Arithmetic accepts only unconstrained numeric constants. |
| Graph-specific resolution | `INVOKE` uses the remapped target and parameter values. `MEMBER` resolves the label against the receiver signature. Two-operand `INDEX` checks [array indices](types.md#index-an-array-signature) against the current outer dimension. Three-operand `INDEX` checks a [start and constant length](types.md#slice-an-array-signature). |
| Array construction | `TYPED_ARRAY` [binds literals and checks homogeneous elements](types.md#construct-a-homogeneous-array). |
| Explicit casts | [Constructor and supported intrinsic casts](#casts-today-and-planned-work) |
| Standalone helpers only | Ternary signature inference. The graph checker does not yet handle `TERNARY`. |
| Calls | `CALL` and `MEMBER_CALL` resolve a concrete term with one output. |
| Remaining work | Concrete arithmetic, shifts, ordering, sign tests, truthiness, inverse, structure construction and multiple call outputs. |

The checker must distinguish a type identifier from a data instance
even when both have the same `TYPE` signature. It currently rejects a
type identifier in ordinary data positions. In `TYPED_ARRAY`, only the
first operand takes a type identifier. The checker uses the original
edges for signatures and the remapped operands for binding. For `MEMBER`,
the checker writes the refreshed position back explicitly because labels
with the same name compare equal regardless of index. A failed lookup
clears the position. An invalid receiver in a chain produces one diagnostic.

A constant field can supply its value to an enclosing template invocation.
Checked folding stores the concrete result signature on the replacement
value. A folded field, index or slice can therefore replace a requested
root directly. Rechecking the constant reads `Value::signature` without
another registry lookup, even for an empty slice with bounds `{0, 8}`.
Simulation may leave that metadata stale.

## Inferring one operation

`Operation::getSignature(func, args, types)` takes operand signatures
in operation order. The member overload `op.getSignature(variables,
expressions, types)` gathers them through `Operand::getSignature` and
calls the same dispatcher. Pass named vectors or explicit
`std::vector<Signature>{}` for empty inputs to the member overload
because a bare `{}` can select the static overload's integer parameter.

| Operation | Operand count | Result |
| --- | --- | --- |
| `IDENTITY` | One | The complete input signature |
| `VALIDITY`, `WIRE_NOT` | One | Scalar wire |
| `WIRE_AND`, `WIRE_OR`, `WIRE_XOR` | One or more | Scalar wire |
| `BOOLEAN_NOT` | One | Scalar Boolean |
| `BOOLEAN_AND`, `BOOLEAN_OR`, `BOOLEAN_XOR` | One or more | Scalar Boolean |
| `EQUAL`, `NOT_EQUAL` | Two compatible data operands | Unconstrained `BOOL` for two unconstrained constants, registered `bool` otherwise |
| `NEGATION` | One numeric constant | Same numeric kind |
| `ADD`, `SUBTRACT`, `MULTIPLY` | One or more constants of one numeric kind | Same numeric kind |
| `INTDIV` | Two constants of one numeric kind | Integer division for integers, real division for reals |
| `INTMOD` | Two integer constants | `INTEGER` |

Boolean operations require scalar Boolean operands. Constants alone
yield unconstrained `BOOL`. Mixing those constants with registered
`bool` inputs yields registered `bool`. A wire input is a type error.

Validity and wire operations accept mixed data types and reject terms.
All-constant inputs yield unconstrained `WIRE` without a registry lookup.
Any concrete data operand requires the registered scalar `wire` type.
Identity needs no registry and preserves term signatures as well as data.

An incorrect operand count produces an internal failure. A failed
operand propagates an empty signature without another diagnostic.
This checks one operation independently of graph traversal.

## Casts today and planned work

See [cast operand layouts](implementation-details.md#casts-before-and-after-checking) for a worked example with both registry IDs.

The [builder](../arithmetic/expression.cpp) stores
`cast("Buffer", source, {width})` as `[Buffer, width, source]` with
`numParams == 1`. The checker folds parameters before resolving the
target. Exact matches reduce to the source.

When either type is user-defined, the checker selects the target's
[constructor](typeset-proposal.md) and verifies one matching output.
The operation remains `CAST` with operands `[type, term, source]` and
zero template operands. Rechecking reuses the IDs. Both evaluators pass
only the source to the caller by term ID. Constant folding also requires
a constant input, an eligible constructor and a constant caller.

Intrinsic casts retain `[type, source]`. Both evaluators read the checked
target signature, including for aliases. Numeric casts with an encoding
use `convertNumeric` to floor and wrap without warning. For example,
`cast("fixed", Expression::realOf(-1.75), {Expression::intOf(8)})`
folds to −2. An implicit binding of the same literal warns about precision
loss. Runtime evaluation needs no registry. A concrete numeric
conversion requires positive width and radix of at least two. Missing
encoding details indicate an internal error regardless of the target
name. Boolean and wire casts use the [value conversions](../arithmetic/value.cpp)
selected by signature kind. Only unchecked label casts use name dispatch.
[Boolean rewrites](../arithmetic/rewrite.cpp) still use labels.
[Implicit cast insertion](contextual-inference.md#explicit-conversions-at-each-use)
covers equality, inequality and typed array elements. Ternary and root
conversions remain pending.

## Checking a root in the sublanguage

The sublanguage owns assignment, guard and return rules. When it needs
a specific concrete data type, it can call a separate arithmetic helper.
The proposed helper borrows the mutable operation set so it can append a
cast and replace only the supplied root. It uses the inferred signature
without revisiting the producer or changing other roots.

```cpp
namespace arithmetic {

Signature checkRoot(OperationSet operations, Operand &root, Signature inferred,
                    Signature target, TypeSet types = TypeSet());

} // namespace arithmetic
```

- An already concrete data signature must match the target exactly,
  including ordered bounds. Preserve the operand and its reference.
- For an unconstrained constant, validate compatibility using
  `bindConstant`. Materialize the binding on the caller's copy of the
  evaluated constant. Do not change another use of the same expression.
- For a compatible unconstrained runtime expression, wrap this use in
  `CAST` with the resolved target. Preserve the shared source.
- Return the concrete signature on success. Diagnose an incompatible
  use and return an empty signature on failure. Skip the helper if
  inference already failed.
- Leave statement-specific decisions such as writability, guard
  semantics and tuple unpacking to the sublanguage.

For example, a sublanguage checking an assignment first validates the
destination and obtains its type. It then checks the source as follows.

```cpp
arithmetic::Signature checkAssignmentSource(
    arithmetic::Expression &source, arithmetic::Signature destination,
    const std::vector<arithmetic::Signature> &variables,
    arithmetic::TypeSet types) {
    auto inferred = arithmetic::checkTypes(source, variables, types);
    if (inferred.empty()) {
        return inferred;
    }
    return arithmetic::checkRoot(source, source.top, inferred, destination, types);
}
```

For `flag = true`, inference returns `BOOL`. The separate check binds
`true` to the registered Boolean destination. For `x = 1 + 2`, inference
returns `INTEGER` and leaves the evaluated `3` available for binding.
`bindConstant` can check the numeric result against a target signature.
Materializing that binding in the graph and unlimited-precision
evaluation remain pending.
A sublanguage that needs only the inferred signature stops after
`checkTypes`.

## Constant arithmetic and precision

Checked arithmetic requires numeric operands of the same kind. The
checker rejects `1 + 2.5` and `1 == 1.0` before folding. Mixing these
literal kinds requires an explicit cast. A concrete fixed-point target can accept either literal
independently under the [binding rules](contextual-inference.md#numeric-compatibility-and-diagnostics).

Checked folding passes the converted copies to the evaluator. Two
operands bound to the same fixed-point type may still have different
payload tags. Equality compares those values exactly.

Check before cleanup. For `T<1 + 2.5>`, checking the original graph
reports a compiler error and skips the registry lookup. Running `tidy`
first can pass integer `3` to the registry and erase the error (T02).

**Temporary precision limit.** Checked folding uses the existing
`int64_t` and `double` payloads. Integer overflow, division by zero and
non-finite arithmetic results can prevent an otherwise valid enclosing
expression from folding. Finite real operations and conversion of large
integers to `double` can silently round. For example, adding one to the
real value 2⁵³ and subtracting 2⁵³ can yield zero. The intended exact
result is one. Unlimited precision from literal input through registry
arguments remains deferred (see [TODO](../TODO) section 4.6).

## Graph resolution

The graph checker handles `INVOKE` directly because the registry needs
the parameter values. It resolves concrete type and structure invocations
through the current host interface. It returns the resolved kind and ID
and replaces the operation with its resolved value. A missing registry,
unresolved argument or failed lookup reports an internal failure and
replaces the invocation with `UNDEF`. Failed dependencies suppress outer
lookups and duplicate diagnostics. For partial specialization use
[`tidy` in partial mode](types.md#partial-and-final-resolution).

A term target stays symbolic during partial cleanup and fails final
checking. Use `CALL` or `MEMBER_CALL` to represent a parameterized call.
The checker folds template operands and passes their values, the
receiver signature and the remaining runtime argument signatures to
`resolveTerm`. A free call has an empty receiver. A negative ID produces
a compiler error and skips the output query. Failed dependencies also
suppress selection of the enclosing call.

For example, `call("foo", {x}, {width})` with `width = 7 + 1` and a
Boolean variable `x` can resolve to term 17. After `termOutputs(17)`
returns one signature, the checker stores `[TERM(17), x]` and clears
`numParams`. A member receiver stays first among the runtime operands.
Rechecking queries the outputs by ID without selecting an overload again.

A zero-input call such as `ready()` can produce a value. Using a term
with zero outputs in an expression is a compiler error. Tuple results
are currently unsupported.

### Folding eligible calls

Pass a `CallerConstExpr` as the last argument to either `checkTypes`
overload to enable call folding. For example, given a registry and caller,
`checkTypes(expr, {}, types, caller)` can resolve `fixed<increment(7)>`
in one pass. The checker selects `increment`, asks `types.isConstExpr(id)`,
and calls the host with `7` only if the host permits constant execution.
The returned `8` keeps the selected output signature and feeds the
enclosing type lookup. A shared call executes once per checking pass.

Without a caller, with a variable input or with a runtime-only term,
the selected call stays in the graph. Such a call cannot supply a required
constant template argument. Direct [constant evaluation](evaluation.md#calls-and-type-services)
also checks eligibility. Runtime dispatch is unaffected.

A folded named structure retains its registry ID. On subsequent checks,
`Operand::getSignature` returns `TYPE` with that ID without a registry
lookup. Anonymous structures and named structures without a resolved ID
still report an internal failure. Checking the `STRUCT` construction
operation and validating its fields remain separate work.

### What survives checking

The table describes the intended lifetime of each result. Contextual
copies remain planned.

| Information | Lifetime |
| --- | --- |
| Root signatures | Returned to the caller |
| Updated root operands, bound constant copies and resolved operations | Caller-owned graph and roots |
| Member indices, selected callees and other identities needed by evaluation | Encoded in resolved operands or operations |
| Inferred intermediate signatures, expected operand types, lookup caches and traversal state | Local to the checking pass |

A selected term ID identifies executable behavior. A member position
identifies a field in a layout. These must survive resolution even though
the checker discards the signatures it used to select them. Structure
construction still needs to retain the selected type ID. See the
[call proposal](typeset-proposal.md) and [TODO](../TODO) section 4.4.

### Inline folding during traversal

After substitution, one call to `checkTypes()` must check operands, fold
constant expressions and resolve nested invocations. Callers should never
have to alternate between `tidy()` and `checkTypes()`. The current checker
uses `UpIterator` and the mutation pattern
used by [graph cleanup](../arithmetic/algorithm.cpp).

Maintain the temporary signature vector and checked flags, plus an
identity-by-default `Mapping<Operand>` from operation references to
replacements. These answer different questions. A signature says the
width expression is an integer. Its replacement supplies the value `8`.

1. Start one `UpIterator` over all live roots. At each operation, keep
   the original index and copy the operation before modifying it.
   Skip repeated visits and propagate failed dependencies only once.
2. Infer the signature from the original edges before folding. Apply
   accumulated replacements to a checked copy with `Operation::apply`.
   This preserves information that a replacement value alone could lose.
   For example, an empty array cannot identify its element type.
3. When adding resolution, read labels and
   invocation targets as metadata in their designated slots. Do not
   send them through `scalarLiteral`. Check operand constraints separately
   from the result. For `signal == gnd`, bind the constant to registered
   `wire` and return registered `bool`. For `signal & 1`, validity suffices.
4. Evaluate a checked constant operation immediately. Record its
   replacement under the original operation reference so the next
   consumer sees the value. A concrete type invocation can now resolve
   to a type value. The [call proposal](typeset-proposal.md) keeps
   template arguments on the call until selection, then discards them
   and queries the output signatures by concrete term ID.
5. For a surviving operation, write the checked copy back with
   `setExpr`, including remapped operands and resolved member positions.
   Preserve writable references and shared runtime calls. Record results
   by original operation index. Avoid keeping pointers across mutations.
6. After the walk, collect signatures in original root order and apply
   the mapping to the roots, including repeated or fully folded roots.
   Defer erasing replaced operations until all live references have been
   redirected. Keep operations still referenced by unchecked or failed
   consumers. Discard temporary signatures and mappings.

For example, after substituting `W = 7` into `chan<fixed<W + 1>>`, the
following work happens during the same traversal.

| Visited operation | Inputs after remapping | Replacement visible to consumers |
| --- | --- | --- |
| Addition | `7`, `1` | Integer constant `8` |
| Inner type invocation | `fixed`, `8` | Resolved `fixed<8>` type value |
| Outer type invocation | `chan`, resolved inner type value | Resolved channel type value |

Avoid calling `Operation::tidy()` on unchecked operands. It can coerce
an integer to Boolean or truncate a numeric intermediate. Commutative
flattening, duplicate elimination and general rewriting are separate
optimizations. See [BUGS](../BUGS) T01–T03.

Typed arrays, equality and inequality use `bindOperand` on each
unconstrained input with a concrete target. For constants it binds a
remapped copy. For runtime inputs it checks the same compatibility rules
using the source signature and records the operand position and target.
After validating the entire consumer, the checker inserts a resolved
`CAST` at each recorded position and writes the local operation back.
A failed check leaves no new cast nodes. Rechecking sees a concrete input
and leaves the conversion in place.

Equality checks the resulting
operand signatures to infer the Boolean result. For a shared `s = 1 + 2`, each comparison checks compatibility
and records the concrete operand signature on its own copy of `3`.
The result is independent of the order in which the roots are supplied.

| Requested root | Constant at that use | Returned signature |
| --- | --- | --- |
| `x == s` | Copy of exact `3` bound to the type of `x` | Registered `bool` |
| `y == s` | Copy of exact `3` bound to the type of `y` | Registered `bool` |
| Standalone `s` | Unconstrained `3` | `INTEGER` |

If `x` and `y` have different widths, the binding of one copy must never
change the other. Where a type affects execution, materialize that effect
in the resolved value or operation before discarding the signature.
`areSame` distinguishes the bound copies by signature during cleanup.
The evaluator compares the numeric payloads without consulting those
signatures.

## First implementation and checks

The [type tests](../tests/type.cpp) cover a folded Boolean child shared
by a runtime gate and a root, repeated roots, nested constants and
rejection of `true && 1` before evaluation. They also verify the nested
channel example without intervening cleanup, the order of registry
lookups and suppression of an outer lookup after a failed inner one.

Once the root helper exists, infer a Boolean constant and bind one copy.
Verify that a second copy stays unconstrained.
Verify that a later consumer can use the resolved graph after the checker
and its working data have gone out of scope.

General numeric folding needs an exact representation beyond today's
finite machine numbers. Multiple outputs need a root representation
for anonymous tuples. These remain separate tasks. See the
[inference contract](contextual-inference.md) for further verification cases.
