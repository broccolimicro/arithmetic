# Expression type checker

**Agreed result contract.** After checking, invocation and resolution,
return only the signatures of the requested roots. Intermediate signatures
and operand constraints are temporary. The graph must contain everything
needed to execute the resolved operations without consulting a typing table.

**Current scope.** Both overloads in [algorithm.h](../arithmetic/algorithm.h)
check scalar literals, variables, identity, validity, wire and Boolean operations.
They preserve the operands. In-place resolution
and the sublanguage helper below are planned. Undefined roots, unsupported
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

The free function checks expressions. The current `TypeSet::checkTypes`
hook concerns calls only. The variable vector is indexed directly by UID.
Use a registry when required by a reachable operation.

## Looking up an operand signature

[`Operand::getSignature(variables, expressions)`](../arithmetic/operation.h)
mirrors `Operand::get`. Both signature vectors are passed by const
reference and default to empty. Constants use `scalarLiteral`, variables
use their UID and expression references use the producing operation's
`exprIndex`. An expression result can still be unconstrained.

An out-of-range expression index reports an internal failure. An existing
empty result propagates an earlier failure without another diagnostic.
The checker uses `UpIterator` to visit reachable operations in dependency
order. It stores each operation's signature at its expression index for
the duration of the check. Shared dependencies and repeated operation
roots reuse the same result, including failures. Unreachable operations
are skipped. Missing operations and cycles report internal failures.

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

## Checking a root in the sublanguage

The sublanguage owns assignment, guard and return rules. When it needs
a specific concrete data type, it can call a separate arithmetic helper.
The proposed helper accepts the updated operand and its inferred
signature so it can bind a constant without traversing the graph again.

```cpp
namespace arithmetic {

Signature checkRoot(Operand &root, Signature inferred, Signature target,
                    TypeSet types = TypeSet());

} // namespace arithmetic
```

- An already concrete data signature must match the target exactly,
  including ordered bounds. Preserve the operand and its reference.
- For an unconstrained constant, validate compatibility using
  `bindConstant`. Materialize the binding on the caller's copy of the
  evaluated constant. Do not change another use of the same expression.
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
    return arithmetic::checkRoot(source.top, inferred, destination, types);
}
```

For `flag = true`, inference returns `BOOL`. The separate check binds
`true` to the registered Boolean destination. For `x = 1 + 2`, inference
returns `INTEGER` and leaves the evaluated `3` available for binding.
Numeric binding and unlimited-precision evaluation remain pending.
A sublanguage that needs only the inferred signature stops after
`checkTypes`.

## Planned graph resolution

The remaining sections describe the planned traversal.

### What survives checking

| Information | Lifetime |
| --- | --- |
| Root signatures | Returned to the caller |
| Updated root operands, bound constant copies and resolved operations | Caller-owned graph and roots |
| Member indices, selected callees and other identities needed by evaluation | Encoded in resolved operands or operations |
| Inferred intermediate signatures, expected operand types, lookup caches and traversal state | Local to the checking pass |

A selected term ID identifies executable behavior. A member position
identifies a field in a layout. These must survive resolution even though
the checker discards the signatures it used to select them. The current
label-based call and structure evaluators still need migration. See the
[call proposal](typeset-proposal.md) and [TODO](../TODO) section 4.4.

### Applying constraints

1. Walk reachable dependencies from every requested root. Keep variable
   UIDs, operation indices and registry IDs separate. Diagnose invalid
   references and cycles. Cache context-independent facts temporarily.
2. Check the original operands before folding. Evaluate unconstrained
   numeric constant expressions at unlimited precision. Resolve template
   dependencies when available. Preserve term arguments until overload
   selection has the required input signatures.
3. Let each operation rule determine its operand requirements and result
   separately. For `signal == gnd`, bind the constant to registered
   `wire` and return registered `bool`. For `signal & 1`, use the
   integer's validity without imposing a wire payload type.
4. Materialize the binding at each internal consumer. Duplicate evaluated
   constants for distinct targets. Resolve member positions and call
   targets in the graph. Preserve shared runtime operations and writable
   references. Remap all affected roots when replacing operations.
5. Collect root signatures and discard the working data. Later evaluation
   and cleanup must preserve resolved behavior without consulting that data.

For a shared `s = 1 + 2` requested through three roots, the checker can
replace uses of `s` with individual constant operands. The middle column
shows the binding decision made during checking.

| Requested root | Constant at that use | Returned signature |
| --- | --- | --- |
| `x == s` | Copy of exact `3` bound to the type of `x` | Registered `bool` |
| `y == s` | Copy of exact `3` bound to the type of `y` | Registered `bool` |
| Standalone `s` | Unconstrained `3` | `INTEGER` |

If `x` and `y` have different widths, the binding of one copy must never
change the other. Where a type affects execution, materialize that effect
in the resolved value or operation before discarding the signature.
Today's `Value` and `Operand` comparisons alone cannot distinguish every
specialization with an identical payload. How to encode any such remaining
distinction is open. A permanent table of intermediate types is unnecessary.

## First implementation and checks

Extend the dispatcher to additional operations as their rules become
available. Once the root helper exists, infer a Boolean constant and bind one copy.
Verify that a second copy stays unconstrained.
Verify that a later consumer can use the resolved graph after the checker
and its working data have gone out of scope.

General numeric folding needs an exact representation beyond today's
finite machine numbers. Multiple outputs need a root representation
for anonymous tuples. These remain separate tasks. See the
[inference contract](contextual-inference.md) for further verification cases.
