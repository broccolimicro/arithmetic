# Working on arithmetic

This is Bok's data-level expression library for CHP, Flow, and GC. HSE and
PRS are wire-level languages using the sibling Boolean library. In a Bok
checkout, also consult `../../AGENTS.md` for project conventions.

After each change, suggest a very short Git commit message. The maintainer reviews and commits the changes.

## Resuming after the architecture review

All six sections of [the review](proposals/questions.md) have answers.
Read [decisions](docs/decisions.md) for the accepted rules. Check **Pending**
items against the code before assuming implementation. For synchronization
consult the [implementation plan](proposals/synchronization.md) and review W01 and
W04 in [BUGS](BUGS) before enabling rewrites.

Follow [TODO](TODO) under Active work for the current order.

The review baseline was 361 passing unit tests and 26 standalone examples
compiled and run separately. The documentation test target is still pending.
For later work check R05 against `Rewrite.RuleCleanupKeepsSingleInputPatterns`
and T15 against the `RuntimeBinding` fixture in [check.cpp](tests/check.cpp).
Update or remove this checkpoint as the work lands.

Keep library headers and implementations paired by basename in
`arithmetic/`. Include the matching header first in each implementation.
The `tests/` directory is exempt and may use shared headers.

## Readability and reuse

Keep each algorithm's control flow easy to follow. A little duplication
is worthwhile when a shared helper would force readers to trace callbacks
or switch between functions to understand the order of edits. For example,
keep the dependency walks in `extract` and `substituteInputs` local so
readers can see when each operation changes and how invalidation propagates.

Before extracting common code, identify the responsibility the helper
would own. Prefer a helper when its name and contract let readers
understand each caller without opening the implementation.

## Start with the relevant contract

[docs/decisions.md](docs/decisions.md) is the single source of truth for
all arithmetic design decisions and invariants. Read the relevant section
first. Record every new or revised decision there as one simple line per
rule, including agreed work awaiting implementation. Then update the
guides, plans and trackers that depend on it. If code disagrees, record
the discrepancy in BUGS. If the rule is missing, ask before deciding.
Keep accepted rules in place when retiring a proposal.

[Design concepts](docs/concepts.md) explains the physical motivation.
[Architecture](docs/architecture.md) maps the modules.

- Keep [SEMANTICS](SEMANTICS) current with observable changes since
  `develop`, including migration examples for incompatible changes.
- [BUGS](BUGS) tracks observed discrepancies and open investigations.
  [TODO](TODO) describes planned work. Recheck the current code and callers
  before assuming an entry is still open. Keep design decisions, observed
  behavior, and proposals distinct when updating docs. Keep open proposals
  in [proposals](proposals/README.md). Retire completed plans after
  recording the resulting behavior in the guides.
- For a simulation question, trace `enabled()` and `fire()` in
  `../chp/chp/simulator.cpp` and compare `../hse/hse/simulator.cpp`.
  HSE is a useful physical reference with different assumptions about
  state insertion. Check `../boolean/boolean/cube.cpp` and `cover.cpp`
  for the actual Boolean operations.

## Where to look before making a decision

Use [docs](docs/README.md) for implemented behavior and
[proposals](proposals/README.md) for pending designs. Read both relevant
sections before answering a design question or changing code. Distinguish
agreed rules from open questions. Move verified behavior into its guide
and remove the corresponding proposal text. Keep this file focused on
workflow, navigation and verification. If the docs are silent or conflict
with the code, flag the gap and distinguish proposals from agreed behavior.

- For simulation and physical semantics, start with [concepts](docs/concepts.md),
  then follow [values](docs/values.md), [state](docs/state.md) and
  [actions](docs/actions.md).
- For graph edits and evaluation, read [expressions](docs/expressions.md),
  [evaluation](docs/evaluation.md) and [integration](docs/integration.md).
  Before diagnosing cleanup, read [When to check types](docs/rewriting.md#when-to-check-types)
  and trace the caller's pass order. Identify whether the input is a typed
  expression, a symbolic graph or a rewrite pattern. Compare the existing
  `tidy` and `replace` paths before changing traversal.
- For type checking, read [types](docs/types.md), the
  [checker guide](docs/type-checker.md) and
  [implementation details](docs/implementation-details.md).
  Check [operation coverage](docs/type-checker.md#operation-coverage)
  against the current dispatch and the operator checks in [TODO](TODO).
- For signature ownership, review the
  [ownership and invalidation](docs/type-checker.md#signature-ownership),
  [storage and writeback](docs/implementation-details.md#operand-cache-storage) and
  [input encodings](docs/evaluation.md#input-encodings).
  See [TODO](TODO) for bottom-up narrowing and regression checks.
- For registry and call changes, compare the [call resolution guide](docs/call-resolution.md)
  with [the current interface](arithmetic/type.h).
- For numeric operators, operand storage, evaluation or rewriting, reread
  [numeric inference](docs/numeric-inference.md) and
  [contextual inference](docs/contextual-inference.md). For pending work,
  check [numeric folding](proposals/numeric-folding.md),
  [numeric operators](proposals/numeric-operators.md) and
  [lowering](proposals/numeric-lowering.md) before generalizing from another operation.
- For transformations, also read [rewriting](docs/rewriting.md) and
  [symbolic equivalence and synchronization](docs/concepts.md#symbolic-equivalence-and-synchronization).

## Review checkpoints

- Keep regression tests enabled even when a known bug or TODO causes a failure. Report the failure and retain the intended expectation.

- For graph changes, verify all live roots after remapping and cleanup.
  Exercise nested writable references as well as evaluated payloads.
- For numeric changes, compare folding with runtime evaluation and check
  encoding fields explicitly. For operand caches, test replacement,
  remapping and rechecking after edits.
- For rewrites, test arrival and return-to-spacer traces as well as valid
  payloads.
- Check both graph INVOKE and declaration evaluation in template.cpp.
  Passing graph tests alone does not verify parameters, defaults or bounds.
- Equality, inequality, ternary branches, typed arrays and `checkRoot`
  share `bindOperand` in [check.cpp](arithmetic/check.cpp). Test a shared producer with two
  destination encodings and a bare root. Recheck after cleanup and verify
  that a runtime call executes once per graph evaluation.
- For registry integration tests use stable specialization IDs. The
  ArithmeticType fixture records type lookups with fresh IDs. Its
  TermRegistry subclass supplies stable term IDs for concrete overloads.

## Verification

Use [Development](docs/development.md) for compiler checks, test filters
and coverage. From this directory the normal sequence is

```sh
make -C ../common
make
make tests
./test
```

Bok's general guidance specifies C++20. The arithmetic Makefile currently
selects C++17. Verify arithmetic with its own build flags. The sibling
Boolean sources use C++20. Google Test defaults to `../../googletest`.

Use a forced rebuild (`make -B tests`) if the archive may be stale.
If blocked, isolate
translation units and run focused checks. Report any archived objects
used and distinguish source checks from a full test run. For semantic
changes, test downstream callers and update the relevant guide and issue
entry as appropriate.
