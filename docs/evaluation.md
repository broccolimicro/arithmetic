# Evaluating expressions

Evaluation answers two questions. What value does this [expression](expressions.md)
produce for the given inputs? If it selects a location, where is that location?
The runtime evaluator returns both answers in a `ValRef`. Constant evaluation
returns just a `Value`.

## Choose an entry point

| Inputs available | Entry point | Result |
| --- | --- | --- |
| Graph, root, and variable values | `evaluate(ops, top, state, types, caller)` | `ValRef` |
| Graph, root, local and global values | `evaluate(ops, top, local, global, &observations)` | `ValRef` |
| Graph, ordered roots and variable values | `evaluate(ops, roots, state, types, caller)` | `vector<ValRef>` |
| Folded value, identity chain or resolved constant call | `evaluateConstExpr(ops, top, types, caller)` | `Value` |
| One operation and its evaluated arguments | `Operation::evaluate(func, args, types, caller)` | `ValRef` |
| One operation and constant arguments | `Operation::evaluateConstExpr(func, args, types, caller)` | `Value` |

The [graph functions](../arithmetic/evaluate.h) accept a `ConstOperationSet`.
An `Expression` provides that interface directly. Pass `expr.top` for its
result or another operand from the same operation set to inspect an intermediate
result. The [operation functions](../arithmetic/operation.h) dispatch a single
operator when the caller already has its arguments.

The `types` and `caller` arguments are optional where shown. Pass a
`TypeSet` to `checkTypes` to resolve template invocations.

## Evaluate a synchronized source

For `x := sync(y, g)`, evaluate the right-hand side against both the
local knowledge and the global assignment. Keep the destination writable.

```cpp
State observations;
observations.extendU(local.size());
ValRef source = evaluate(rhs, rhs.top, local, global, &observations);
```

The forward walk evaluates each operation once per state. A local U can
resolve to a valid global result. If a local wire AND or OR gives X,
check whether a local U has a controlling global assignment (N for AND,
V for OR). In that case the gate is pending (U). Every use of that ID
reads the same assignment. A local X cannot supply this evidence.
An unstable result or conflicting valid
payloads prevent a successful observation. Only a valid root starts the
[reverse walk](concepts.md#what-an-or-guard-tells-the-observer).
For example, if y and g are locally U and globally 42 and V, the source
returns 42 and records both inputs. A neutral gate in both states leaves
the observations unchanged.

Use a separate observation state. Pass `nullptr` to request only the result.
The caller can inspect `local & observations` without committing anything.
Commit observations only when the transition fires stably and nonvacuously.
If the graph contains calls, the host must support evaluating them for
both snapshots. The ordinary single-state evaluator remains unchanged.

`passesGuard` adapts this overload to the existing simulator status codes.
It returns 1 for valid, -1 for neutral and 0 otherwise.

Wire guard compatibility with Boolean is pending (G05 in [BUGS](../BUGS)).
For example, Boolean accepts a positive literal when both snapshots are
U and records V. Arithmetic currently returns 0. See the
[guard rules](decisions.md#net-ends-and-guards).

## Evaluate several roots together

If `total` and `remaining` depend on one call, request both operands from
the same graph in one evaluation. The call runs once, even if you also
request its result directly.

```cpp
vector<Operand> roots = {remaining, total, remaining};
vector<ValRef> results = evaluate(ops, roots, inputs, types, caller);
```

Results follow request order. Positions 0 and 2 hold the same snapshot
and retain the same location when `remaining` selects storage. A literal
or variable can appear alongside operation roots. An empty request
executes nothing. Each new evaluation starts with fresh intermediates.

If a call, cast, structure or array construction returns UNDEF, evaluation
stops and returns UNDEF for every requested root.

## Input encodings

`Operand::get` and `getConst` supply signatures with the values they
return. Runtime operators read `args[i].val.signature` and constant
operators read `args[i].signature`. Two inputs with the same payload can
therefore have different widths.

- A variable read copies the cached declaration onto the temporary value,
  replacing any stale signature from the state. Its writable reference is
  preserved. An unchecked variable without a cached declaration keeps the
  supplied signature, including the identity of a type parameter.
- A constant read copies its binding or derives the implicit literal kind.
  The stored literal stays unchanged.
- An expression read returns the entry at the producer's index in the
  evaluation vector. The member evaluator puts the
  [producer's checked signature](type-checker.md#signature-ownership) on
  the result before returning it. Shared consumers reuse it without a graph or registry lookup.

For example, an identity operation receiving the literal `1` sees an
unconstrained `INTEGER`. When folding stores that result as a literal,
the kind becomes implicit again so it compares equal to the original
`1`. Type invocation likewise passes unbound scalar parameters to the
registry in the same form as a direct template declaration. Concrete
bindings survive both steps.

When evaluating individual operations, store each member evaluator's
result in the expression vector at its operation index. The static
value-only entry points use the signatures supplied by their caller.

Both evaluators use the left operand’s width, offset and signedness for
[radix shifts](numeric-inference.md#shifts). Both floor a [fixed-point inverse](numeric-inference.md#fixed-point-inverse)
on the grid derived from its input. [Fixed-point division](numeric-inference.md#division-and-remainder)
uses the checked output spacing. For example, if a branch selects 1
from 1 and 0.125, dividing by a binary fixed-point 3 with unit spacing
still gives 0.25. The three fractional bits come from the other branch.
The static evaluators accept the output signature as their last argument.
Omitting it derives the grid from the supplied values alone.

Integer division and remainder use the
ordinary integer payload operations.

Checked casts already carry their target explicitly. Ordinary
addition, subtraction and multiplication can operate on payloads directly.
Their inferred widths matter when a later operation observes the encoding.

## Follow a runtime evaluation

This example evaluates an unchecked graph directly. Consider a buffer whose length is stored at UID 0 and whose used space is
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

    assert(sameData(result.val, Value::intOf(13)));
    assert(result.ref.isUndef());
}
```

For this graph, the evaluator can compute the result in two steps.

| Operation | Resolved arguments | Stored result |
| --- | --- | --- |
| `ADD(VAR(1), CONST(2))` | 5 and 2 | 7 |
| `SUBTRACT(VAR(0), EXPR(0))` | 20 and 7 | 13 |

[`evaluate`](../arithmetic/evaluate.cpp) returns immediately for a literal
or variable root. For an operation root it walks the reachable graph with
`ConstUpIterator`. Dependencies are evaluated before their consumers. A
temporary vector indexed by operation ID holds each intermediate `ValRef`,
so several consumers can read a shared result. Each evaluation starts with
fresh intermediate storage.

At each node, [`Operand::get`](../arithmetic/operand.cpp) resolves inputs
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

Read `result.val` for the data. Check `result.ref.isWritable()` separately
after validating the destination with `checkWritable`. A variable can have a location even when it has no current
value. The [reference rules](decisions.md#writable-references) give arithmetic
and casts value-only results. This includes unary arithmetic and same-type casts.
Only an explicit identity forwards the input location unchanged here.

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
    assert(sameData(selected.val, Value::intOf(20)));
    assert(!selected.ref.isUndef());

    inputs.set(selected.ref, Value::intOf(99));
    assert(sameData(inputs.get(0), Value::arrOf({10, 99, 30})));
    assert(sameData(selected.val, Value::intOf(20)));
}
```

The returned value is a snapshot. The reference records the selected index
at evaluation time. Use `inputs.get(selected.ref)` to read the same location
again, or reevaluate `item` to follow a changed cursor.

`lvalueBase(ops, top)` follows the first operand of each operation to find
a base UID. It does not validate that the chain describes a writable
location. For example, it can reach a variable through addition. Use the
[statement checker](type-checker.md#checking-a-root-in-the-sublanguage)
to validate the destination before optimization. Check the evaluated
reference at runtime because a dynamic index can still be out of bounds.

### Typed array construction

Both evaluators require a `TYPE` operand with a concrete element signature
at the start of `Operation::ARRAY`, even for an empty array. The element type
can itself have array dimensions. Only the remaining operands enter the
payload. [Type checking](types.md#construct-a-homogeneous-array) validates
each element before evaluation.

A missing or unresolved declaration reports an internal failure and
returns `UNDEF`. Runtime evaluation stops before a consumer reads the
failed array.

### Structure construction

Run [`checkTypes`](types.md#construct-a-named-structure) before evaluating
a structure. Both evaluators require `STRUCT [TYPE, fields…]` and copy the
resolved type ID into the value without querying the registry. A missing
target, an unresolved label or an invalid structure type reports an internal
failure and returns `UNDEF`. Runtime evaluation stops before a consuming
operation can use that result.

For an anonymous destination, use `construct({x, y})`. The checker
infers the layout from the fields without a registry lookup. Each field
needs a concrete data signature. Cast an unconstrained literal explicitly.

For example, given variables `x` and `y`, consider
`construct({construct({x, y}), y + 1})`. The outer reference has two
slots. The first contains the locations of `x` and `y`, and the second
has no location. Selecting the first slot returns the pair, so
`member(member(dest, 0), 1)` selects `y`. The whole destination fails
`checkWritable` because the sum has no location.

A named constructor, array constructor or function result supplies no
locations. A stored aggregate has one direct reference. Selecting a field
extends its slice. Pass a complete group to [State::svIntersect](state.md#partial-writes)
to accumulate its writes together.

### Member selection

The [member index](types.md#structures-and-member-labels) belongs to the
receiver's layout. Resolve the receiver's type before looking up a label.

`member(point, "x")` builds a
`MEMBER` operation with a label. For named structures, supply a label whose `memberIndex` already identifies a member. Run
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
    assert(sameData(y.val, Value::intOf(7)));
    assert(y.ref.uid == 0);
    assert(y.ref.slice.idx.at(0) == 1);
}
```

The [member helper](../arithmetic/value.cpp) selects by position and extends
the base reference when one exists. The caller is responsible for the
agreement between the label and the layout.

## Constant evaluation

After substitution, run `checkTypes` to fold constant computations.
`evaluateConstExpr` can read names through identity operations before
checking and dispatch resolved calls and constructor casts left by checking
without a caller.
Other reachable operations trigger an internal diagnostic and return
`UNDEF`. The evaluator has no record of earlier checking passes, so a
remaining computation must be folded even if it was previously checked.

```cpp
#include <arithmetic/algorithm.h>
#include <arithmetic/expression.h>
#include <cassert>

int main() {
    using namespace arithmetic;
    Expression width = Expression::varOf(0);
    Expression bits = width * Expression::intOf(8);
    bits.substitute({0}, {Expression::intOf(4)});
    if (checkTypes(bits, {}).empty()) return 1;
    Value result = evaluateConstExpr(bits, bits.top);
    assert(sameData(result, Value::intOf(32)));
}
```

The traversal stores `Value` objects and resolves operands through
`Operand::getConst`. Encountering a variable reports a diagnostic and supplies
an unstable value at that operand. An empty runtime `State` behaves differently:
a variable lookup there retains its UID and yields an undefined value.

Evaluation leaves the graph intact. Checking rewrites the graph and root.

## Calls and type services

Run [graph checking](type-checker.md#graph-resolution) before evaluating
a call. It replaces the label with a concrete term and consumes the
template parameters. Both [caller interfaces](../arithmetic/value.h)
receive that term's ID and only the runtime arguments.

- `Caller::evaluateCall(int termId, vector<ValRef> args)` receives values
  and any incidental locations. A location in an argument grants no write
  access. Use channel operations for communication. Return a value without
  a location. The evaluator discards any location returned by the host
  to keep [function results read-only](decisions.md#term-selection).
- `CallerConstExpr::evaluateCallConstExpr(int termId, vector<Value> args)`
  receives plain values and returns a `Value`.

For multiple outputs, both callers return one anonymous structure in
declaration order. For example, a function returning a word and a ready
flag supplies `Value::structOf("", {word, ready})`. A runtime caller wraps
that value in a `ValRef` without a location.

Folding, direct constant evaluation and runtime evaluation copy the
checked signature onto the result and each output, including nested
tuples and array bounds. Each tuple must be an unnamed structure with
the declared member count. A shape mismatch reports an internal failure
and returns `UNDEF`. A caller can return `UNDEF` directly to propagate
failure. The host remains responsible for the payload types.

For `memberCall(obj, "f", {x}, {width})` the host receives the selected
ID and the arguments `[obj, x]`. The ID identifies the method and its
specialization. Runtime dispatch needs no registry. Direct constant
evaluation requires a registry and checks `isConstExpr(termId)` before
dispatch. A missing registry is an internal failure. A term that requires
runtime execution produces a compiler error in a constant expression.
See the [host example](integration.md#execute-a-host-function).

An unresolved target, leftover template parameters, a missing member
receiver or a missing caller causes an internal failure and returns
`UNDEF`. A failed call stops graph evaluation before an enclosing call
can use its result.

`INVOKE` uses [`TypeSet`](../arithmetic/type.h) to resolve a parameterized
type or named structure.

Both forms of `CAST` require a concrete `TYPE` target. An unresolved
label or missing type ID reports an internal failure and returns `UNDEF`
before conversion or dispatch. Generated casts can omit the type name.
Intrinsic casts select the [value conversion](values.md#conversions)
from the target signature. A [constructor cast](type-checker.md#casts)
dispatches the selected term by ID with just the source value. Constant
dispatch requires the same eligibility check as a function call.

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
| Is there a direct UID and slice? | `result.ref.isDirect()` |
| Does every member have storage? | `result.ref.isWritable()` |
| Should unknown or unstable truth propagate? | Use `isTrue(result.val)` to obtain a wire. |

The value helper accepts numeric inputs. [Checked `TRUTHINESS`](type-checker.md#inferring-one-operation)
requires a scalar Boolean or wire and returns a wire.

For simultaneous writes, see [assignments and alternatives](architecture.md#assignments-and-alternatives).
An action evaluates its destination and source against the same input state
and accumulates the write separately.
