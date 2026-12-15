# Evaluating expressions

Evaluation answers two questions. What value does this [expression](expressions.md)
produce for the given inputs? If it selects a location, where is that location?
The runtime evaluator returns both answers in a `ValRef`. Constant evaluation
returns just a `Value`.

## Choose an entry point

| Inputs available | Entry point | Result |
| --- | --- | --- |
| Graph, root, and variable values | `evaluate(ops, top, state, types, caller)` | `ValRef` |
| Graph and root with no variable dependencies | `evaluateConstExpr(ops, top, types, caller)` | `Value` |
| One operation and its evaluated arguments | `Operation::evaluate(func, args, types, caller)` | `ValRef` |
| One operation and constant arguments | `Operation::evaluateConstExpr(func, args, types, caller)` | `Value` |

The [graph functions](../arithmetic/algorithm.h) accept a `ConstOperationSet`.
An `Expression` provides that interface directly. Pass `expr.top` for its
result or another operand from the same operation set to inspect an intermediate
result. The [operation functions](../arithmetic/operation.h) dispatch a single
operator when the caller already has its arguments.

The `types` and `caller` arguments are optional where shown. Supply a
`TypeSet` when a constant graph contains template invocations. Plain
arithmetic still works with `evaluateConstExpr(ops, top)`.

## Follow a runtime evaluation

Consider a buffer whose length is stored at UID 0 and whose used space is
stored at UID 1. The expression below computes how much space remains after
reserving another two units.

```cpp
#include <arithmetic/algorithm.h>
#include <arithmetic/expression.h>
#include <cassert>

int main() {
    using namespace arithmetic;
    Expression length = Expression::varOf(0);
    Expression used = Expression::varOf(1);
    Expression remaining = length - (used + Expression::intOf(2));

    State inputs(0, Value::intOf(20));
    inputs.push_back(Value::intOf(5));
    ValRef result = evaluate(remaining, remaining.top, inputs);

    assert(areSame(result.val, Value::intOf(13)));
    assert(result.ref.isUndef());
}
```

For this graph, the evaluator can compute the result in two steps.

| Operation | Resolved arguments | Stored result |
| --- | --- | --- |
| `ADD(VAR(1), CONST(2))` | 5 and 2 | 7 |
| `SUBTRACT(VAR(0), EXPR(0))` | 20 and 7 | 13 |

[`evaluate`](../arithmetic/algorithm.cpp) returns immediately for a literal
or variable root. For an operation root it walks the reachable graph with
`ConstUpIterator`. Dependencies are evaluated before their consumers. A
temporary vector indexed by operation ID holds each intermediate `ValRef`,
so several consumers can read a shared result. Each evaluation starts with
fresh intermediate storage.

At each node, [`Operand::get`](../arithmetic/operation.cpp) resolves inputs
in operand order. The operation then receives the resolved arguments.

| Operand | Value | Reference |
| --- | --- | --- |
| `CONST` | Embedded literal | Undefined |
| `VAR` within the state | Value at the UID | That UID |
| `VAR` outside the state | `Value::undef()` | Still that UID |
| `EXPR` | Previously computed value | Previously computed reference, if any |
| `UNDEF` | `Value::X()` | Undefined |

**Evaluation is eager.** A Boolean operation can have a determined result
even when one input is unstable, but the evaluator still visits the operations
that produce both inputs. A call or arithmetic error in the other input can
therefore still occur.

## Read a value or use its location

Read `result.val` for the data. Check `result.ref.isUndef()` separately
before writing. A variable can have a location even when it has no current
value. Conversely, a valid arithmetic result usually has no location.

Indexing extends the reference of an addressable base. The index can itself
depend on the input state.

```cpp
#include <arithmetic/algorithm.h>
#include <arithmetic/expression.h>
#include <cassert>

int main() {
    using namespace arithmetic;
    Expression data = Expression::varOf(0);
    Expression cursor = Expression::varOf(1);
    Expression item = data(cursor);

    State inputs(0, Value::arrOf({10, 20, 30}));
    inputs.push_back(Value::intOf(1));
    ValRef selected = evaluate(item, item.top, inputs);
    assert(areSame(selected.val, Value::intOf(20)));
    assert(!selected.ref.isUndef());

    inputs.set(selected.ref, Value::intOf(99));
    assert(areSame(inputs.get(0), Value::arrOf({10, 99, 30})));
    assert(areSame(selected.val, Value::intOf(20)));
}
```

The returned value is a snapshot. The reference records the selected index
at evaluation time. Use `inputs.get(selected.ref)` to read the same location
again, or reevaluate `item` to follow a changed cursor.

`lvalueBase(ops, top)` follows the first operand of each operation to find
a base UID. It does not validate that the chain describes a writable
location. For example, it can reach a variable through addition. Use the
evaluated reference to determine whether a location was returned.

### Member selection

The [member index](types.md#structures-and-member-labels) belongs to the
receiver's layout. Resolve the receiver's type before looking up a label.

`member(point, "x")` builds a
`MEMBER` operation with a label. The current evaluator requires a structure
and a label whose `memberIndex` already identifies a member. Run
`checkTypes(expression, variables, types)` to resolve selections in a graph.
For a standalone label, use [`resolveMember`](types.md#resolve-a-member-of-a-known-type) with a known
receiver signature to populate the label before evaluation. Passing a `TypeSet`
to evaluation alone does not fill in the missing index. An unresolved or out-of-range index
produces a diagnostic and an unstable result.

When the layout is already known, the low-level operation can consume a
resolved label. For example, the caller supplies index 1 for the second
member of a `Point`.

```cpp
#include <arithmetic/operation.h>
#include <cassert>

int main() {
    using namespace arithmetic;
    ValRef point(Value::structOf("Point", {3, 7}), Reference(0));
    Value label = Value::labelOf("y", 1);
    ValRef y = Operation::evaluate(Operation::MEMBER, {point, label});
    assert(areSame(y.val, Value::intOf(7)));
    assert(y.ref.uid == 0);
    assert(y.ref.slice.idx.at(0) == 1);
}
```

The [member helper](../arithmetic/value.cpp) selects by position and extends
the base reference when one exists. The caller is responsible for the
agreement between the label and the layout.

## Constant evaluation

Use `evaluateConstExpr` for an expression whose inputs are already known.
For example, specialize an expression by substituting fixed parameters
before asking for its value.

```cpp
#include <arithmetic/algorithm.h>
#include <arithmetic/expression.h>
#include <cassert>

int main() {
    using namespace arithmetic;
    Expression width = Expression::varOf(0);
    Expression bits = width * Expression::intOf(8);
    bits.substitute({0}, {Expression::intOf(4)});
    Value result = evaluateConstExpr(bits, bits.top);
    assert(areSame(result, Value::intOf(32)));
}
```

The traversal stores `Value` objects and resolves operands through
`Operand::getConst`. Encountering a variable reports a diagnostic and supplies
an unstable value at that operand. An empty runtime `State` behaves differently:
a variable lookup there retains its UID and yields an undefined value.

Evaluation leaves the graph intact. To replace constant operations in the
graph, use [structural cleanup or minimization](architecture.md#symbolic-transformations).

## Calls and type services

The [caller interfaces](../arithmetic/value.h) let the host execute named
functions. For a runtime `CALL` or `MEMBER_CALL`, the evaluator takes the
term name from the first label, removes the label from the argument list,
and calls `caller.evaluateCall(term, args, member)`.

- `call("f", {x})` passes the evaluated `x` and sets `member` to false.
- `memberCall(obj, "f", {x})` passes the receiver first, followed by `x`,
  and sets `member` to true.

Only execute label-based calls with `numParams == 0`. The graph checker
replaces a selected label with a concrete `TERM`. Neither evaluator
accepts that target yet. Both evaluators currently
forward every operand after the label as a runtime argument. Evaluating
an unresolved parameterized call would pass template values to the host
and shift the receiver position for member calls.

Runtime arguments and the return value are `ValRef` objects. The host can
inspect argument locations and decide whether to return a reference.
A missing caller produces a diagnostic and an unstable result.
For constant calls, the graph forwards the same `CallerConstExpr` to each
operation. Its `evaluateCallConstExpr` method receives plain values.
Use `evaluateConstExpr(expr, expr.top, TypeSet(), caller)` when the graph
calls a function without performing registry lookups.

`INVOKE` uses [`TypeSet`](../arithmetic/type.h) to resolve a parameterized
type or named structure. `CAST` dispatches a named [value conversion](values.md#conversions).
These are separate from function dispatch and member selection.

## Interpret a result

Check the property the consumer needs. A successful computation can produce
a neutral or unknown signal. An unstable result can originate in the inputs
or in an operation such as division by zero. Inspect diagnostics alongside
the [encoding state](values.md#validity-and-truthiness).

| Question | Check |
| --- | --- |
| Was a value supplied? | `!result.val.isUndef()` |
| Is a scalar payload ready to read? | Check `result.val.type` and `result.val.isValid()`. |
| Does a condition hold in C++? | `result.val.isTrue()` |
| Should unknown or unstable truth propagate? | Use `isTrue(result.val)` to obtain a wire. |
| Did evaluation identify a location? | `!result.ref.isUndef()` |

For simultaneous writes, see [assignments and alternatives](architecture.md#assignments-and-alternatives).
An action evaluates its destination and source against the same input state
and accumulates the write separately.
