# Sharing evaluation logic

[Runtime evaluation and constant folding](../docs/evaluation.md) both
implement operator behavior in [evaluate.cpp](../arithmetic/evaluate.cpp).
When an operator has the same value semantics in both paths, changing
only one can make a folded expression disagree with the circuit simulation.

## Share one computation at a time

Start with TASK033 in [TODO](../TODO). Then use TASK004 to compare one
arithmetic reduction across both dispatch paths. For a variable number
of inputs, prototype reading each argument as a `const Value &` from
either a `Value` or a `ValRef`. Avoid building a second argument vector.
Keep the prototype only if the accumulation order and error paths remain
easy to follow. Leave reference forwarding and term dispatch in their
respective evaluators.

Follow `evaluateNegative` and `evaluateTernary`. Extract a helper that
takes the values needed by an operator and returns its result. Let each
entry point collect its own arguments. Keep the two dispatch paths where
they express different responsibilities.

- Two-state evaluation runs the runtime path once per snapshot. Preserve
  [observation propagation](../docs/evaluation.md#evaluate-a-synchronized-source)
  and check shared unknowns with both possible wire assignments.
- Runtime identity and selection can preserve a writable location in a
  `ValRef`. Test the location as well as the payload.
- A constant call requires explicit eligibility. Keep `CallerConstExpr`
  separate from runtime `Caller` dispatch.
- Compare both paths for valid values, N, U, X and UNDEF. Check error
  diagnostics and operand order before moving another case.

Use the [existing input encodings](../docs/evaluation.md#input-encodings)
when comparing paths. See [TODO](../TODO) under Evaluation refactoring.
