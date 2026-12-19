# Bind parameters during type checking

The [specialization model](../docs/types.md#specialization-with-bound-parameters)
defines what the host supplies. This proposal covers how to consume it in
[checkTypes](../arithmetic/check.cpp). See [TODO](../TODO) section 4.4 for
the implementation order.

## Use the existing traversal

Give both checker entry points optional, read-only parameter bindings.
The proposed last argument is `const State &parameters` with an empty
default. Existing callers keep supplying runtime declarations by UID.
Declaration evaluators pass their bindings directly, without a second
vector of parameter signatures.

Seed the checker's existing `Mapping<Operand>` with bound variables.
For `x + (W * 2)` the mapping evolves as follows.

| Point in the traversal | Replacement added | Effect |
| --- | --- | --- |
| Before checking | `VAR(W) → CONST(8)` | The multiplication sees both values. |
| After checking the product | `EXPR(0) → CONST(16)` | The addition sees the typed product. |
| After checking the sum | None | The sum still reads `VAR(x)`. |

Use the existing remapping of the local operation copy. Keep original
expression edges for producer signature lookup. Original variable edges
must see the bound value's signature too, including when selecting a term.
One option is to populate a local UID-indexed signature vector from the
runtime declarations and bound values only when bindings are supplied.
Handle a bare parameter root even when the iterator visits no operations.

Two details matter for correctness:

- `eraseFoldedOperations` currently assumes every mapping key identifies
  an operation. Only erase `EXPR` keys. A variable and an operation can
  both have index zero.
- Check fresh copies of declaration expressions. Checking rewrites roots,
  selects concrete IDs and can discard template operands. Never specialize
  the next instance from a previous instance's checked graph.

## Reuse declaration checking

Extend the existing `checkConstant` path in [template.cpp](../arithmetic/template.cpp)
to check bound roots as well as operations. Require a concrete result before
passing an argument to the enclosing registry lookup. Check bounds after
successful lookup and validate defaults against their resolved destinations.
Reuse the constant path with empty bindings. Keep the host responsible for
building the state in declaration order.

## Decisions before integration

- Define how sparse bindings distinguish runtime UIDs from missing or
  failed parameters. Using `UNDEF` for unused slots requires the host to
  reject missing or failed bindings before checking. Never infer a binding
  from a simulator's current value.
- State-dependent evaluation accepts `Caller`, while folding requires
  `CallerConstExpr`. Audit callers before choosing a migration. Require
  compile-time eligibility and test that runtime-only terms never execute
  during specialization.
