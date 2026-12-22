# Actions, parallel assignments, and choices

The [action API](../arithmetic/action.h) describes what can be written in
one step. An `Action` pairs a destination with a source expression. A
`Parallel` groups writes that read the same inputs. A `Choice` keeps
alternative groups separate.

**Evaluation produces pending writes.** The caller decides which alternative
to take and how to apply its writes to the current [state](state.md).

## Swap two values in one step

```cpp
#include <arithmetic/action.h>
#include <cassert>

int main() {
    using namespace arithmetic;
    Expression x = Expression::varOf(0);
    Expression y = Expression::varOf(1);
    State current(0, Value::intOf(2));
    current.push_back(Value::intOf(7));
    current.push_back(Value::intOf(40));

    Parallel swap = Action(x, y) & Action(y, x);
    State writes = swap.evaluate(current);
    assert(writes.size() == 2);

    State next = localAssign(current, writes, true);
    assert(sameData(next.get(0), Value::intOf(7)));
    assert(sameData(next.get(1), Value::intOf(2)));
    assert(sameData(next.get(2), Value::intOf(40)));
}
```

Both actions read `current`. The second action still sees the original 2
at UID 0. The third variable appears only in the full state because neither
action targets it. The final `true` requests a stable local assignment.

## What each evaluator does

| Call | Reads | Output |
| --- | --- | --- |
| `a.evaluate(writes, current)` | Both expressions against `current` | Accumulates the action’s writes in the supplied `State` |
| `p.evaluate(current)` | Each action against `current` | A fresh assignment `State` |
| `c.evaluate(current)` | Each parallel term against `current` | A `Region` with one assignment state per term, in order |

All three accept optional `TypeSet` and `Caller` arguments, in that order.
They pass both services through to [expression evaluation](evaluation.md#calls-and-type-services).

### Evaluate synchronized assignments

For a source such as `sync(y, g)`, use [two-state evaluation](evaluation.md#evaluate-a-synchronized-source)
to collect observations alongside pending writes. The destination and its
indices still use the local snapshot.

```cpp
State observations, writes;
observations.extendU(local.size());
Action(x, sync(y, g)).evaluate(writes, local, global, &observations);
```

`group.evaluate(local, global, &observations)` returns a fresh write state
for a `Parallel`. Both an action and a parallel group add observations to
the supplied state. Keep that state separate from the inputs and writes.
Even when one action observes a transition, its siblings still read the
original snapshots.

```cpp
Region observationsByTerm;
Region writesByTerm = choice.evaluate(local, global, &observationsByTerm);
```

A choice replaces the observation region with one initially unknown state
per term. Pair `writesByTerm[i]` with `observationsByTerm[i]` when selecting
an alternative. Skip has one empty set of writes and no observations.
Deadlock has no alternatives. Pass `nullptr` to any overload to discard
observations. The caller remains responsible for enabling and firing.

### One action

`Action(destination, source)` stores two [expressions](expressions.md)
named `lvalue` and `rvalue`. The evaluator takes the destination's `ref`
and the source's `val`, then calls `writes.svIntersect(ref, val)`. A
destination can select an element or slice. Its index is computed from
the same input snapshot as the source.

Use a separate output state when calling `Action::evaluate` directly.
Reusing an existing output accumulates constraints from earlier calls.
Passing the input itself as the output would also change what later
actions read.

`Action(expr)` leaves the destination undefined. Evaluation returns
immediately, without evaluating `expr`. The expression can still contribute
to a parallel guard. A default `Action()` has an undefined destination and
`Expression::vdd()` as its source.

### Unpacking

For `{i, buffer[i]} := read()`, use one call expression and one anonymous
destination. Given declared variables, a registry and a runtime caller,
the host can check and evaluate the assignment as follows.

```cpp
Expression dest = construct({i, buffer(i)});
Expression source = call("read", {});
Signature target = checkTypes(dest, variables, types);
Signature output = checkTypes(source, variables, types);
if (target.empty() || output.empty() || !checkWritable(dest, dest.top)) return false;
if (checkRoot(source, source.top, output, target, types).empty()) return false;
Action(dest, source).evaluate(writes, current, types, caller);
```

The checker compares arity and field types recursively. Evaluation captures
the original index even when the first output changes `i`. The caller runs
once and supplies both outputs. Nested anonymous destinations work the same
way. A stored aggregate with a direct reference receives one whole value.

Before writing any member, `State::svIntersect` calls `Reference::canUnpack`
on the whole destination tree. Each tuple must be anonymous and match the
destination arity. Each slice must receive an array of the selected length.
Direct writes bypass this tuple check.

A missing location, failed call or malformed tuple leaves earlier pending
writes intact and contributes no writes from this action. Conflicting
writes to valid locations still intersect. Separate actions in a parallel
group each contribute independently.

### Conflicting writes

Two writes to one location must agree. Equal valid integer writes retain
that integer. Different valid integers intersect to an unstable wire.
Separate alternatives can each retain their own value.

```cpp
#include <arithmetic/action.h>
#include <cassert>

int main() {
    using namespace arithmetic;
    Expression x = Expression::varOf(0);
    Action one(x, Expression::intOf(1));
    Action two(x, Expression::intOf(2));
    State current(0, Value::intOf(0));

    State together = (one & two).evaluate(current);
    assert(together.get(0).isUnstable());

    Region alternatives = (one | two).evaluate(current);
    assert(alternatives.states.size() == 2);
    assert(sameData(alternatives[0].get(0), Value::intOf(1)));
    assert(sameData(alternatives[1].get(0), Value::intOf(2)));
}
```

The first group contains a conflict even though neither source is
individually infeasible. Inspect the writes for instability. For partial
writes, see [state intersection](state.md#combining-states-and-detecting-interference).

## Compose alternatives

The overloaded operators depend on the types of their operands. Between
expressions, `&` and `|` construct wire logic. Between actions or groups,
they construct parallel compositions and choices.

| Composition | Result |
| --- | --- |
| `a & b` for two actions | One `Parallel` containing both actions |
| `a \| b` for two actions | A `Choice` with one term for each action |
| `p & q` for two parallel groups | One group containing the actions of both |
| `p \| q` for two parallel groups | Two alternatives, subject to the vacuous-term rule below |
| `choice & a` | Adds `a` to every term |
| `choiceA & choiceB` | A term for every pair of alternatives, left terms outermost |

For example, `(a | b) & (c | d)` expands to four groups, in this order —
`a & c`, `a & d`, `b & c`, and `b & d`. This expansion happens during
construction. Combining choices with many terms can grow the result quickly.

For sequential behavior, apply the first group's writes and evaluate the
second group against the resulting state. The `&` operator always shares
the input snapshot within a group.

## Guards and selection

See [Guards and execution](concepts.md#guards-and-execution) for the intended
transfer conditions and the distinction between CHP and HSE.

The [implementation](../arithmetic/action.cpp) constructs guards separately
from writes. Neither evaluator checks a guard before collecting writes.

- `Parallel::guard()` starts with `vdd()` and combines every nonconstant
  right-hand expression using wire AND. This includes ordinary assignment
  sources and destination-free expressions. Constant sources are skipped.
- `Choice::guard()` combines term guards using wire OR. The empty choice
  has a special case described below.

The guard example below uses unchecked runtime evaluation.
[Checked truthiness](type-checker.md#inferring-one-operation) accepts only
scalar Boolean and wire inputs. Use an explicit comparison for numeric data.

Wire logic tests validity. A valid Boolean false can therefore assert a
guard. Wrap the Boolean expression in `isTrue` when the data bit should
control the guard. See [validity and truthiness](values.md#validity-and-truthiness).

```cpp
#include <arithmetic/action.h>
#include <arithmetic/algorithm.h>
#include <cassert>

int main() {
    using namespace arithmetic;
    Expression enabled = Expression::varOf(0);
    Expression out = Expression::varOf(1);
    State current(0, Value::boolOf(false));

    Parallel send = Action(isTrue(enabled)) & Action(out, Expression::intOf(1));
    Parallel idle = Action(isTrue(!enabled)) & Action(out, Expression::intOf(0));
    Choice options = send | idle;

    Region writes = options.evaluate(current);
    assert(writes.states.size() == 2);
    Expression first = options[0].guard();
    Expression second = options[1].guard();
    assert(evaluate(first, first.top, current).val.isNeutral());
    assert(evaluate(second, second.top, current).val.isValid());

    State next = localAssign(current, writes[1], true);
    assert(sameData(next.get(1), Value::intOf(0)));
}
```

Both terms produce writes. Here the caller chooses the second after
checking the guards. The aggregate guard alone cannot identify which term
was enabled. If several guards are valid, selection belongs to the caller.

## Classification and empty groups

The classification methods inspect stored expressions without an input
state. They answer different questions from [`vacuousAssign`](state.md#vacuity),
which compares pending writes with current values.

| Predicate | `Action` | `Parallel` | `Choice` |
| --- | --- | --- | --- |
| `isInfeasible()` | `rvalue.isNull()` | Any action is infeasible | All terms are infeasible |
| `isVacuous()` | Both expressions pass `isConstant()` | All actions are vacuous | Any term is vacuous |
| `isPassive()` | `lvalue.isConstant()` | All actions are passive | At least one term exists and all are passive |

Two consequences of the current [expression predicates](../arithmetic/expression.cpp)
are easy to miss. An undefined destination fails `isConstant()`, so
`Action(expr)` reports neither passive nor vacuous even though it writes
nothing. Also, `Action(x, x)` fails the structural vacuity test for a
variable `x`, even when writing the current value back would be vacuous.

| Construction | Evaluation | Guard | Infeasible | Vacuous | Passive |
| --- | --- | --- | --- | --- | --- |
| `Parallel()` | Empty state | VDD | No | Yes | Yes |
| `Choice()` or `Choice(false)` | Empty region | VDD | Yes | No | No |
| `Choice(true)` | One empty assignment state | VDD | No | Yes | Yes |

Use `Choice(true)` to represent a skip alternative. An empty choice has
no result to select, even though its guard is also `vdd()`.

## Construction and inspection details

- Constructing a `Parallel` from actions or appending one action with `&=`
  filters out structurally vacuous actions. Appending another `Parallel`
  concatenates its stored actions.
- The `Choice` initializer-list constructor retains at most one vacuous
  term. The `|=` operators avoid adding a second one. Repeated nonvacuous
  alternatives remain separate.
- `Parallel(state)` creates assignments for every defined slot, including
  unknown values. `Choice(state)` wraps one such group. `Choice(region)`
  creates a group for each state and preserves their order.
- `renumberVars` remaps the expressions in place. Keep their UIDs aligned
  with the [state layout](state.md#uid-mapping-and-remote-groups).
- `areSame` compares stored actions and terms in order. Swapping two
  independent actions can preserve their writes while changing the result
  of that structural comparison.
