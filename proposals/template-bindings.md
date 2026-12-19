# Bind parameters during type checking

The [specialization model](../docs/types.md#specialization-with-bound-parameters)
defines what the host supplies. This proposal covers how to consume it in
[checkTypes](../arithmetic/check.cpp). See [TODO](../TODO) section 4.4 for
the implementation order.

## Verify nested resolution

[Both checker entry points](../docs/type-checker.md) now accept bindings.
Verify that overload selection sees their signatures and that nested
invocations consume the folded values. Use fresh copies for each
specialization because checking can discard template operands.

## Reuse declaration checking

Extend the existing `checkConstant` path in [template.cpp](../arithmetic/template.cpp)
to check bound roots as well as operations. Require a concrete result before
passing an argument to the enclosing registry lookup. Check bounds after
successful lookup and validate defaults against their resolved destinations.
Reuse the constant path with empty bindings. Keep the host responsible for
building the state in declaration order.

## Decisions before integration

- State-dependent evaluation accepts `Caller`, while folding requires
  `CallerConstExpr`. Audit callers before choosing a migration. Require
  compile-time eligibility and test that runtime-only terms never execute
  during specialization.
