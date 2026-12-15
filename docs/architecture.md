# Arithmetic architecture

The library represents computations as graphs of operations. A client can
simplify a graph before any inputs are known, evaluate it against several
states, or use it inside an assignment or a type definition. The same evaluator
handles an array bound, a computed value, and the destination of a write.

For build instructions and a runnable example, see the [README](../README.md#quick-start).

## Component map

The arrows show how data flows through the library. Rewriting is optional.

```mermaid
flowchart LR
    E[Expression] --> G[Operations and root operand]
    R[Rewrite rules] --> M[Minimize]
    G --> M
    M --> G
    G --> Eval[Evaluate]
    S[State] --> Eval
    Eval --> V[ValRef]
    V --> A[Action]
    A --> U[Assignment state]
    V --> T[Template evaluation]
    T --> D[Resolved type description]
```

| Module | Responsibility |
| --- | --- |
| [value](../arithmetic/value.h) | Represents data, signal states, and references into variables. |
| [state](../arithmetic/state.h) | Stores variable values and combines assignments. |
| [operation](../arithmetic/operation.h) | Defines operands, operator properties, and how to evaluate one operation. |
| [operation_set](../arithmetic/operation_set.h) | Provides indexed access to operations and a default storage implementation. |
| [expression](../arithmetic/expression.h) | Builds a graph and tracks the operand that represents its result. |
| [algorithm](../arithmetic/algorithm.h) | Traverses, evaluates, and transforms graphs. |
| [rewrite](../arithmetic/rewrite.h) | Defines patterns and replacements for symbolic transformations. |
| [action](../arithmetic/action.h) | Composes expressions into assignments and alternatives. |
| [signature](../arithmetic/signature.h) | Defines the compile-time kind, ID and dimensions stored in a value. |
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

## Evaluation

See [Evaluating expressions](evaluation.md) for runtime and constant evaluation, references, and calls.

[`evaluate()`](../arithmetic/algorithm.cpp) takes an operation set, a root,
and an input state. A constant or variable root resolves directly. For an
operation root, the evaluator walks dependencies with `ConstUpIterator` and
stores intermediate `ValRef` results by operation index.

For the graph above and `x = 3`, the evaluator stores `5` at operation
index 0. Both operands at index 1 read that result, producing `25`.
Changing the input state to `x = 4` produces `36` from the same graph.

[`Operation::evaluate()`](../arithmetic/operation.cpp) implements the behavior
of each operation. Indexing and member selection can preserve a reference.
Arithmetic results such as `x + 2` have no destination to write through.
This distinction lets assignments use the ordinary evaluator for both sides.

## Symbolic transformations

See [Rewriting expressions](rewriting.md) for rule syntax, matching, and termination.

Substitution replaces variable occurrences with expressions. For example,
a client can substitute a parameter definition before its final numeric value
is known. Variable remapping instead changes which UIDs the graph reads.

`tidy()` propagates constants, flattens compatible commutative operations,
orders operands, merges duplicates, and removes unreachable operations.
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
Use `tidy()` after checking for cleanup without the rewrite loop. It also
evaluates constants and can change unchecked template arguments (T02).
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

The result describes assignments. Applying those assignments to a complete
simulation state is a separate step. The [state API](../arithmetic/state.h)
provides `localAssign` and `remoteAssign`. Likewise, `Choice::evaluate()`
collects alternatives. It leaves selection to the caller and exposes
`guard()` separately.

## Type definitions and resolution

Templates use expressions wherever a definition depends on a parameter.
Each template produces a corresponding concrete description.

| Template | Result | Contents |
| --- | --- | --- |
| `SignatureTemplate` | `Signature` | Type or term kind, resolved ID, and array bounds |
| `InstanceTemplate` | `Instance` | Name, signature, and optional default value |
| `TypeTemplate` | `Type` | Name, parameter instances, and member instances |

For example, an array bound `n + 1` becomes `5` when the template is
evaluated with `n = 4`. [`SignatureTemplate::evaluate()`](../arithmetic/template.cpp)
evaluates parameters first, asks `TypeSet` to resolve the name as a type
and then as a term if needed, and evaluates the bounds. Each bound must
be a valid nonnegative integer representable by C++ `int`. An invalid
bound produces a compiler error and an empty signature.

See [Types and templates](types.md) for a working registry example, bound
validation, and the built-in declarations.

## Expression type inference

Today callers can use the [signature helpers](types.md#implementation-status)
to check individual operations. The evaluator consumes values and can
run without those checks. For example, it accepts an integer in a Boolean
gate even though the corresponding signature rule rejects that operand.

The checker traverses reachable operations in dependency order and reads
variable signatures by UID. It resolves member positions against each
receiver type. Binding exact constant results is planned. Each use can impose a different constraint. If a shared
`1 + 2` feeds comparisons with both `fixed<8>` and `fixed<16>`, recording
one concrete signature on the shared node would lose one of those uses.
The checker will [duplicate the evaluated constant](contextual-inference.md#shared-expressions)
for distinct target signatures. Each comparison receives its own typed
copy of `3`. Unlimited intermediate precision remains a design goal.

The checker [folds checked constants inline](type-checker.md#inline-folding-during-traversal)
and remaps roots and surviving consumers. This includes constant
arithmetic and nested invocations after substitution. See the
[current precision limits](type-checker.md#constant-arithmetic-and-precision).
General simplification can follow checking. Calling unrestricted cleanup
first can erase operand types. See [BUGS](../BUGS) T01–T03.

The [checker](type-checker.md) currently supports scalar literals,
variables, identity, validity, wire and Boolean operations, constant
arithmetic and template invocations. It returns root signatures without
taking expected root types. The sublanguage checks each root in its
statement context. A separate [root helper](type-checker.md#checking-a-root-in-the-sublanguage)
is planned. Intermediate signatures
and constraints live for the duration of the check.

## Integration points

See the [integration guide](integration.md) for ownership rules and working host adapters.

| Interface | When to use it |
| --- | --- |
| [`ConstOperationSet` and `OperationSet`](../arithmetic/operation_set.h) | Expose operations stored in a host graph to read-only or mutating algorithms. Standalone expressions use `SimpleOperationSet`. |
| [`TypeSet`](../arithmetic/type.h) | Supply name resolution and member lookup. The existing `checkTypes` hook concerns calls only and is unused by the evaluator. |
| [`Caller` and `CallerConstExpr`](../arithmetic/value.h) | Provide function and member-call behavior for runtime or constant operation evaluation. |
| [`Minimizer`](../arithmetic/operation_set.h) | Run a custom graph transformation during minimization and return the operand mapping for its changes. |

## Worked example · From expression to assignment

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
