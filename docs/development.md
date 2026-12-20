# Developing arithmetic

Use the [component map](architecture.md#component-map) to locate the code
that owns a behavior. The public declarations and implementations live in
[arithmetic/](../arithmetic/), with Google Test cases in [tests/](../tests/).
Run the commands below from the library root.

Start with [the decisions](decisions.md). Record each new or revised
decision or invariant there in one line, then update the affected guides.
Use [BUGS](../BUGS) for discrepancies and [TODO](../TODO) for planned work.

## Build and test

The [Makefile](../Makefile) builds a C++17 static archive. It discovers
`.cpp` files in the source and test directories and writes objects and
dependency files under `build/`. A new source or test file in the corresponding
directory joins the build automatically.

Pair each library header with a same-named implementation, such as
[check.h](../arithmetic/check.h) and [check.cpp](../arithmetic/check.cpp).
Include the matching header first so the compiler checks its dependencies.
Tests may share headers such as [type_fixtures.h](../tests/type_fixtures.h)
and use standalone test files.

```sh
make -C ../common
make
make tests
./test
```

`make tests` builds the executable. Run `./test` separately to see failures.
The default Google Test checkout is `../../googletest`. To use a different
checkout with headers under `googletest/include` and libraries under
`build/lib`, pass `GTEST=/path/to/googletest` to `make tests`.

Once the executable builds, list the available cases or run a subset.

```sh
./test --gtest_list_tests
./test --gtest_filter='Expression.ArraySliceReadAndWrite:Rewrite.Unbundle'
```

| Target | Effect |
| --- | --- |
| `make lib` | Builds `libarithmetic.a`. This is also the default build. |
| `make clean-test` | Removes test objects and the test executable. |
| `make clean` | Removes build output, the archive, test executable, and coverage artifacts. |
| `make coverage` | Cleans, rebuilds with coverage instrumentation, runs tests, and generates HTML under `coverage_report/` using `lcov` and `genhtml`. |

The coverage recipe continues after a failing test run. Check the test
output even when HTML generation succeeds. Clean before switching back
to an ordinary build because compiler flags are not part of the object
filenames.

## Troubleshooting builds

The [shared fixtures](../tests/type_fixtures.h) record registry lookups and verify the
returned signature IDs and bounds. Run `./test --gtest_filter=MemberResolution.*` for
[member resolution](evaluation.md#member-selection) and nested writes.
The [expression tests](../tests/expression.cpp) also cover evaluation
with a manually resolved label.

To isolate a compile error without replacing an existing archive, check
one translation unit at a time.

```sh
c++ -std=c++17 -I. -I../common -fsyntax-only arithmetic/algorithm.cpp
c++ -std=c++17 -I. -I../common -I../../googletest/googletest/include -fsyntax-only tests/type.cpp
```

An existing archive can differ from the sources beside it. A successful
example linked against that archive verifies the linked implementation.
After changing public interfaces, rebuild all consumers before treating
test results as evidence about the new implementation.

## Decide where a change belongs

| Change | Start here | Check alongside it |
| --- | --- | --- |
| A scalar operation or conversion | [value.cpp](../arithmetic/value.cpp) | Signal propagation, diagnostics, and result kind |
| A symbolic operator | [operation.h](../arithmetic/operation.h) and [operation.cpp](../arithmetic/operation.cpp) | Expression builders, formatting, runtime and constant evaluation |
| A graph transformation | [algorithm.cpp](../arithmetic/algorithm.cpp) | Root mappings, shared nodes, and unreachable storage |
| A pattern or replacement | [rewrite.cpp](../arithmetic/rewrite.cpp) | Direction, variable bindings, termination, and input domain |
| A parameterized declaration | [template.cpp](../arithmetic/template.cpp) | Registry lookups, defaults, and bounds |
| A simulation update | [state.cpp](../arithmetic/state.cpp) and [action.cpp](../arithmetic/action.cpp) | Current inputs, pending writes, and selected next state |

### Add an operator

1. Define the operation ID in `Operation::OpType` and register its syntax
   in `Operation::loadOperators()`. Check existing consumers before changing
   the numeric values of existing IDs.
2. Choose flags deliberately. Commutativity permits reordering and flattening.
   Structured operations preserve argument boundaries during cleanup.
   Verify that these transformations preserve the intended data semantics.
3. Implement argument-count checks and behavior in `Operation::evaluate`
   and `Operation::evaluateConstExpr` where supported. Decide whether the
   result should preserve an input reference. Put reusable concrete
   calculations in the value layer.
4. Add the public builder to [expression.h](../arithmetic/expression.h)
   and [expression.cpp](../arithmetic/expression.cpp). When combining graphs,
   translate incoming roots with `append`.
5. Exercise the builder, printed form, both evaluation paths, invalid
   argument counts, and behavior after cleanup.

### Follow multiplication through the library

Start with two signed eight-bit inputs. The product of −128 and −128 is
16,384, one more than a signed fifteen-bit result can represent.

1. In [expression.cpp](../arithmetic/expression.cpp), `operator*` appends
   the right graph and pushes MULTIPLY with both operand references.
2. [Operation::getSignature](../arithmetic/operation.cpp) dispatches to
   [multiply](../arithmetic/numeric.cpp). It sums the widths and requests
   the signed sixteen-bit result from the first input's numeric family.
   See the [multiplication rule](numeric-inference.md#multiplication).
3. The [checker](../arithmetic/check.cpp) can infer this result from the
   input signatures alone. Use ordinary dispatch for such operators. Add
   special handling when a rule needs operand values, metadata or graph
   edits, as with a slice length or a cast at a particular use.
4. For constant inputs the checker can fold the product. For runtime
   inputs it retains the operation. Both [evaluation paths](../arithmetic/evaluate.cpp)
   use [value multiplication](../arithmetic/value.cpp).
5. Review [cleanup](../arithmetic/algorithm.cpp) and [rewrite rules](../arithmetic/rewrite.cpp).
   Swapping factors before checking can change the selected family. Replacing `x * 0`
   with zero can lose the dependency on the arrival of `x`.

Run `./test --gtest_filter='ArithmeticRegistry.Multiplication*'` to exercise
the [numeric tests](../tests/numeric.cpp).

### Find a type system test

| Behavior | Test file |
| --- | --- |
| Identity, comparison and classification | [signature.cpp](../tests/signature.cpp) |
| Gates, comparisons, arrays and selections | [type.cpp](../tests/type.cpp) |
| Arithmetic, conversion and loss diagnostics | [numeric.cpp](../tests/numeric.cpp) |
| Declaration defaults, bounds and invocation | [template.cpp](../tests/template.cpp) |
| Calls, constructors and constant dispatch | [call.cpp](../tests/call.cpp) |
| Graph traversal, root binding and members | [check.cpp](../tests/check.cpp) |
| Producer signatures and graph transformations | [cache.cpp](../tests/cache.cpp) |

Keep fixtures shared across files in [type_fixtures.h](../tests/type_fixtures.h)
inside `arithmetic_test`. Google Test needs the same fixture type in every
file that contributes to a suite.

### Extend a value kind or type declaration

For a new `Value::ValType`, review construction, payload storage, predicates,
formatting, casts, `areSame`, ordering, and the operations that accept the
kind. Check how intersection, union, and assignment treat unknown or
unstable inputs. For an aggregate, test reads and writes through a nested
reference as well as whole-value replacement.

A named type can often use the existing value kinds. For a new built-in
declaration, define its signature and type helpers in
[template.h](../arithmetic/template.h) and the implementation. Verify the
parameter order, omitted defaults, and values passed to the host registry.
Use the [registry example](types.md#resolve-a-parameterized-array) to test
constant and state-dependent arguments separately.

### Change a rewrite

Start with [one explicit match](rewriting.md#find-and-apply-one-match).
Inspect the captured variables and operand positions before replacement.
After cleanup, remap all live roots and evaluate the original and transformed
graphs on the same inputs. Include zero, boundary values, and nonvalid
signals where relevant. Check for a reverse transformation in the same
rule set before adding the rule to the default loop.

## Debug a failing result

1. Check the [variable layout](integration.md#keep-identifiers-separate).
   Compare the input UID with the state slot and inspect its kind and
   encoding state. A missing variable and an unknown value take different
   paths through evaluation.
2. Print `expr.to_string(true)` and inspect `expr.top`. Enumerate live
   operations with `exprIndex()`. A root can be a literal or variable even
   when the graph stores no operations.
3. Evaluate an intermediate operand with `evaluate(expr, operand, inputs)`.
   Inspect both `val` and `ref` if the computation selects a location.
4. Compare a copy before and after `tidy()`. If cleanup preserves the result,
   try one rewrite at a time. Keep every live root when testing shared graphs.
5. For simulation failures, inspect each [guard](actions.md#guards-and-selection)
   and pending assignment before applying it. A choice returns every
   alternative, including ones the host may decide to skip.

## Write a regression test

Choose an observable result that distinguishes the intended behavior from
the failure. For example, a slice test can check both the selected data and
the surrounding elements after writing through the returned reference.

- Use `sameData` for simulator payloads and `areSame` for typed values
  or expression structure. Check width, offset, radix and signedness
  separately when testing an encoding. Overloaded
  `==` on expressions constructs another expression. Assert the value kind
  separately when nonvalid results must preserve it.
- For a graph transformation, check the new root and the evaluated result.
  Include a shared dependency if the change can remove operations.
- For an expected diagnostic, inspect the diagnostic state and restore it
  before the next test. The bound checks in [tests/template.cpp](../tests/template.cpp)
  illustrate the use of `is_clean()` and `flag_errors(-1)`.
- Update the relevant [guide](README.md) when behavior changes. Run its
  examples with the [documented link command](integration.md#build-and-ownership)
  against a rebuilt archive.

## Regression checks on main

Branch protection requires an up-to-date pull request with a passing
**Arithmetic regressions** check, including for administrators.
The check builds the base and proposed merge separately against identical
pinned dependencies. On pushes to `main`, it compares the previous and
new tips.

The comparison uses Google Test suite and case names. A previously passing
test must pass. Removing or skipping a previously executed test also blocks
the change. A failing test may remain failing or start passing. Once it
passes on main, the next comparison protects it. Build errors, crashes and
incomplete results fail the check. Logs show new and existing failures.

The first merge from feature/typecheck replaces six develop test names.
Review the mappings in `.github/scripts/regressions.py` alongside the
tests. Two array-bound tests now share a single table of invalid cases.
Retire the mappings after the first merge. To compare two built trees locally,
run `python3 .github/scripts/regressions.py path/to/base path/to/candidate`.

## Tracker issues

Give every entry a permanent ID followed by two spaces and a title.
Indent continuation lines and keep blank lines between unrelated sections.

```text
R16  A short bug title
     Describe the observed result and reproduction steps.
```

```text
[ ] TASK013  A short task title
    Describe the work and acceptance checks.
```

Use the same ID in both files when a task directly addresses a bug.
Never recycle IDs. Run `python3 .github/scripts/issues.py` for a read-only
preview and `python3 -B .github/scripts/test_ci.py` for the CI unit tests.

The first workflow merge and subsequent tracker changes on main sync
active and deferred entries. The workflow uses the built-in GitHub token.
It recognizes issues created by github-actions[bot] using a hidden ID in
the description. Keep that marker intact. Edit titles and descriptions
in the trackers. Use issue comments for discussion. Sync reopens closed
issues still listed. Remove completed entries from both files and close
their issues manually. Removing an entry alone leaves the issue untouched.
