# Arithmetic architecture

An expression describes **what to compute**. A state supplies **the
current inputs**. An action says **where to write the result**. Keeping
these separate lets several assignments read the same snapshot, even
when one assignment writes a variable that another reads.

## From expression to assignment

The [README example](../README.md#quick-start) computes `y = (x + 0) * 2`
with `x` at UID 0 and `y` at UID 1.

1. **Construct.** The right side contains addition and multiplication.
   The left side is a single `VAR(1)` operand.
2. **Simplify.** `minimized()` creates a copy. Removing the additive
   identity leaves `x * 2` and preserves the original expression.
3. **Evaluate.** Given `State(0, Value::intOf(5))`, the variable lookup
   supplies `5` and multiplication produces `10`.
4. **Assign.** `Action(y, simplified)` evaluates both sides against the
   input state. It writes `10` at UID 1 in the assignment state. The
   input state still holds `5` at UID 0.

The standalone evaluation in the example lets the caller inspect the
computed value. The action evaluates its own right side, so a caller that
only needs the assignment can skip the standalone evaluation.

## Component map

For a compiler, checking comes before general simplification. Both can
change the graph. The simulator can then reuse it with new inputs.

```mermaid
flowchart LR
    E[Expression] --> C[Check types and fold constants]
    T[Host registry] --> C
    C --> G[Checked graph]
    G --> M[Optional rewriting] --> C
    G --> Eval[Evaluate]
    S[Input state] --> Eval
    Eval --> V[Value and optional location]
    V --> A[Action] --> U[Pending writes]
```

| Module | Responsibility |
| --- | --- |
| [value](../arithmetic/value.h) | Represents data, signal states, and references into variables. |
| [state](../arithmetic/state.h) | Stores variable values and combines assignments. |
| [operand](../arithmetic/operand.h) | Reads constants and references, remaps indices and caches variable signatures. |
| [operation](../arithmetic/operation.cpp) | Defines operator properties, operand layouts, signature dispatch and formatting. |
| [evaluate](../arithmetic/evaluate.h) | Evaluates graphs and individual operations at runtime or during constant folding. |
| [operation_set](../arithmetic/operation_set.h) | Provides indexed access to operations and a default storage implementation. |
| [expression](../arithmetic/expression.h) | Builds a graph and tracks the operand that represents its result. |
| [algorithm](../arithmetic/algorithm.h) | Provides graph iterators and transformations. Includes the checking and evaluation APIs. |
| [rewrite](../arithmetic/rewrite.h) | Defines patterns and replacements for symbolic transformations. |
| [action](../arithmetic/action.h) | Composes expressions into assignments and alternatives. |
| [signature](../arithmetic/signature.h) | Defines the compile-time kind, ID and dimensions stored in a value. |
| [check](../arithmetic/check.h) | Checks the graph, binds uses, folds constants and updates roots. |
| [numeric](../arithmetic/numeric.h) | Infers arithmetic result encodings, converts values and diagnoses known losses. |
| [type](../arithmetic/type.h) | Provides signature helpers, the host registry interface, instances and types. |
| [template](../arithmetic/template.h) | Evaluates expressions embedded in type definitions. |

## Values, locations, and state

See [Values and signal states](values.md) for conversion rules, wire truth tables, and assignment examples.

A `Value` carries a data kind such as `WIRE`, `BOOL`, `INT`, `REAL`, `STRING`,
`ARRAY`, or `STRUCT`. Signal-bearing scalars also carry an encoding state.
The distinction matters in asynchronous circuits. A valid Boolean carrying
`false` has data available even though its truth value is false.

| Encoding state | Meaning |
| --- | --- |
| `VALID` | Data is present, or a dataless wire is asserted. |
| `NEUTRAL` | The encoding is in its neutral phase. |
| `UNSTABLE` | A signal is unstable or the encoding is illegal. |
| `UNKNOWN` | The value is unknown or only partially specified. |

`UNDEF` is a value kind. `UNKNOWN` is a state, so an unknown integer can
still retain its integer kind. Arrays and structures track validity through
their elements, allowing one member to be known while another is unknown.

A `State` indexes values by variable UID. A `Reference` pairs a UID with a
`Slice` that can select nested members, indices, or a range. A `ValRef`
carries the computed `val` and, when the result is addressable, its `ref`.

For example, selecting three elements starting at index 1 of a variable holding
`[10, 20, 30, 40]` yields `[20, 30, 40]`. Writing `[21, 31, 41]` through
the returned reference changes the original variable to `[10, 21, 31, 41]`.
The [slice tests](../tests/expression.cpp) exercise both directions.

## Expression graphs

See [Expressions](expressions.md) for examples of building, sharing, and transforming operations.

An `Expression` owns a `SimpleOperationSet` named `sub` and a root `Operand`
named `top`. Each `Operation` specifies a function and its input operands.
An `Operator` describes syntax and properties such as commutativity.

| Operand tag | How to interpret it |
| --- | --- |
| `CONST` | Read a literal `Value`. |
| `VAR` | Look up a variable UID in the input state. |
| `EXPR` | Follow an operation index in this operation set. |
| `UNDEF` | No operand was supplied. |

A variable UID and an operation index belong to separate numbering systems.
For example, if `x` has UID 0, a possible representation of `(x + 2) * (x + 2)`
shares the addition between the two inputs of the multiplication.

```text
sub[0] = ADD(VAR(0), CONST(2))
sub[1] = MULTIPLY(EXPR(0), EXPR(0))
top    = EXPR(1)
```

The root determines which operations contribute to the result. A literal
or variable can be the entire expression, with an empty `sub`. Algorithms
that accept multiple roots can process several results in one operation set.

Keep dependencies acyclic. In particular, `tidy()` assumes a directed
acyclic graph when propagating constants. When copying operations between
sets, use the mapping returned by `appendExpr()` to translate source indices
into destination indices. `Expression::append()` handles this translation
and returns the appended root.

## Type definitions and resolution

Templates use expressions wherever a definition depends on a parameter.
Each template produces a corresponding concrete description.

| Template | Result | Contents |
| --- | --- | --- |
| `SignatureTemplate` | `Signature` | Resolved type ID and array bounds |
| `InstanceTemplate` | `Instance` | Name, signature, and optional default value |
| `TypeTemplate` | `Type` | Name, parameter instances, and member instances |

For example, an array bound `n + 1` becomes `5` when the template is
evaluated with `n = 4`. [`SignatureTemplate::evaluate()`](../arithmetic/template.cpp)
evaluates parameters first, resolves the target expression through `TypeSet`,
then evaluates the bounds on success. Each bound must
be a valid nonnegative integer representable by C++ `int`. An invalid
bound produces a compiler error and an empty signature.

See [Types and templates](types.md) for a working registry example, bound
validation, and the built-in declarations.

## Expression type inference

After substitution, pass all live roots and the variable signatures to
[`checkTypes`](type-checker.md). The checker visits dependencies first,
resolves names and folds constants. For example, in `Buffer<7 + 1>` the
registry sees the value `8`. A folded root may now be a single operand.

The checker returns one signature per root. The sublanguage decides
whether each result fits its statement. Inside the graph, different
uses of a shared result can require [different encodings](contextual-inference.md).
Evaluation assumes those checks have already happened. For instance,
the evaluator can convert a number to a Boolean where checking would
reject the number.

For a typed version of the quick start, the checker combines concrete
numeric `x` with the literals `0` and `2` using [mixed arithmetic](numeric-inference.md#mixed-arithmetic). Consult the
[operator table](type-checker.md#inferring-one-operation) before adapting
an unchecked example. Once the result is known, the host can use
[`checkRoot`](type-checker.md#checking-a-root-in-the-sublanguage) to
convert it for `y`.

## Evaluation

See [Evaluating expressions](evaluation.md) for runtime and constant evaluation, references, and calls.

[`evaluate()`](../arithmetic/evaluate.cpp) takes an operation set, a root,
and an input state. A constant or variable root resolves directly. For an
operation root, the evaluator walks dependencies with `ConstUpIterator` and
stores intermediate `ValRef` results by operation index. Pass [several roots](evaluation.md#evaluate-several-roots-together)
together to share those results across outputs, including projections of
one function call.

For the [shared expression](#expression-graphs) `(x + 2) * (x + 2)`
with `x = 3`, unchecked evaluation stores `5` at operation
index 0. Both operands at index 1 read that result, producing `25`.
Changing the input state to `x = 4` produces `36` from the same graph.

[`Operation::evaluate()`](../arithmetic/evaluate.cpp) implements the behavior
of each operation. Indexing and member selection can preserve a reference.
Arithmetic results such as `x + 2` have no destination to write through.
This distinction lets assignments use the ordinary evaluator for both sides.

## Symbolic transformations

See [Rewriting expressions](rewriting.md) for rule syntax, matching, and termination.

Substitution replaces variable occurrences with expressions. For example,
a client can substitute a parameter definition before its final numeric value
is known. Variable remapping instead changes which UIDs the graph reads.

`tidy()` propagates constants, flattens compatible associative operations,
sorts commutative operands, merges duplicates and removes unreachable
operations.
A transformation can replace an operation with a literal or variable.
The returned `Mapping<Operand>` tells callers how to update their roots.
The `Expression` methods update `top` for the caller.

A `RuleSet` stores both sides of its rules as operands in a shared operation
set. Each `Rule` specifies whether the transformation is directed. The
[rule definitions](../arithmetic/rewrite.cpp) supply the patterns, while
the [algorithms](../arithmetic/algorithm.cpp) implement matching and replacement.

`Expression::minimize()` modifies the expression in place. `minimized()`
works on a copy. Both follow the same sequence.

1. Tidy the graph and update the roots.
2. Run the optional custom minimizer and apply its mapping.
3. Search for one matching rule. Stop if there is no match.
4. Replace the match and repeat from step 1.

An empty rule set selects `rewriteCanonical() + rewriteSimple()`.
Use `tidy()` after checking for cleanup without the rewrite loop. It can
fold compatible constants and resolve template invocations.
Choose custom rules carefully. If replacements repeatedly recreate an earlier
form, the loop can continue indefinitely. See the [rewrite tests](../tests/rewrite.cpp)
for examples of directed and undirected matching.

## Assignments and alternatives

See [Actions, parallel assignments, and choices](actions.md) for composition and guards,
and [States and regions](state.md) for partial writes, stability, interference, and masks.

The [action implementation](../arithmetic/action.cpp) separates reading the
current state from accumulating writes. This distinction determines what
simultaneous assignments mean.

| Construct | Evaluation |
| --- | --- |
| `Action` | Evaluates the destination reference and source value against the current state, then intersects the write into the output state with `svIntersect()`. An undefined destination produces no write. |
| `Parallel` | Starts with an empty output state and evaluates every action against the same input, accumulating writes into that output. |
| `Choice` | Evaluates each parallel alternative and returns a `Region` with one assignment state per alternative. |

For `x = 2` and `y = 7`, the parallel assignments `x = y` and `y = x`
produce writes of `7` to `x` and `2` to `y`. Neither action sees the
other's write. Writes to the same location accumulate by intersection,
so their order does not define a last writer.

The [two-state overloads](actions.md#evaluate-synchronized-assignments) also
collect observations. For `x := sync(y, g)`, the destination comes from
the local snapshot. Evaluating the source uses both local and global
snapshots. Each choice alternative keeps its own observations until the
simulator decides which transition fires.

The result describes assignments. Applying those assignments to a complete
simulation state is a separate step. The [state API](../arithmetic/state.h)
provides `localAssign` and `remoteAssign`. Likewise, `Choice::evaluate()`
collects alternatives. It leaves selection to the caller and exposes
`guard()` separately.

## Integration points

See the [integration guide](integration.md) for ownership rules and working host adapters.

| Interface | When to use it |
| --- | --- |
| [`ConstOperationSet` and `OperationSet`](../arithmetic/operation_set.h) | Expose operations stored in a host graph to read-only or mutating algorithms. Standalone expressions use `SimpleOperationSet`. |
| [`TypeSet`](../arithmetic/type.h) | Resolve types, look up members, select term IDs and report ordered outputs. |
| [`Caller` and `CallerConstExpr`](../arithmetic/value.h) | Provide function and member-call behavior for runtime or constant operation evaluation. |
| [`Minimizer`](../arithmetic/operation_set.h) | Run a custom graph transformation during minimization and return the operand mapping for its changes. |
