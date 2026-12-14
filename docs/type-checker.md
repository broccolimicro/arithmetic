# Proposed expression type checker

**Agreed result contract.** After checking, invocation and resolution,
return only the signatures of the requested roots. Intermediate signatures
and operand constraints are temporary. The graph must contain everything
needed to execute the resolved operations without consulting a typing table.

**Proposed API.** Update the caller's graph and roots in place. The C++17
declarations below illustrate the interface. They are not implemented.

## Entry points

```cpp
#include <arithmetic/algorithm.h>

namespace arithmetic {

std::vector<Signature> checkTypes(
    OperationSet operations, std::vector<Operand> &roots,
    const std::vector<Signature> &variables, TypeSet types = TypeSet());

Signature checkTypes(
    Expression &expression, const std::vector<Signature> &variables,
    TypeSet types = TypeSet());

} // namespace arithmetic
```

The single-expression overload checks one root and updates `expression.top`.
The graph overload replaces each `roots[i]` as needed and returns its
signature at position `i`. Preserve the order and multiplicity of requests.
A root can be a variable or literal with no stored operations.

Both overloads infer the expression's own result. Neither accepts an
expected root type. A constant root can therefore return `INTEGER`,
`REAL`, `BOOL` or `WIRE`. The sublanguage decides whether that result
is legal in its enclosing statement. Operations inside the expression
still impose their own operand constraints.

An empty signature indicates failure. The proposed recovery policy
returns an empty signature for each failed root, reports the underlying
diagnostic once and continues checking independent roots. Callers must
discard failed roots. This proposal makes no rollback guarantee on failure.

The free function checks expressions. The current `TypeSet::checkTypes`
hook concerns calls only. The variable vector is indexed directly by UID.
Use a registry when required by a reachable operation.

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

## What survives checking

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

## Applying constraints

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

Start with bare scalar literals, variable roots and identity. Test a
standalone expression and a multi-root graph, including repeated roots,
no stored operations, invalid UIDs and preservation of term identity.
Then infer a Boolean constant and bind one copy with the root helper.
Verify that a second copy stays unconstrained.
Verify that a later consumer can use the resolved graph after the checker
and its working data have gone out of scope.

General numeric folding needs an exact representation beyond today's
finite machine numbers. Multiple outputs need a root representation
for anonymous tuples. These remain separate tasks. See the
[inference contract](contextual-inference.md) for further verification cases.
