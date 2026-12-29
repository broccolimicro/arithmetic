# States and regions

A [`State`](../arithmetic/state.h) maps variable IDs to [values](values.md).
The simulator uses the same representation for a snapshot of current inputs,
a set of pending writes, and constraints on possible inputs. A `Region` keeps
several states as alternatives.

## From inputs to writes

Suppose two variables exchange values. Read both from the same snapshot,
accumulate the writes separately, and apply them together.

```cpp
#include <arithmetic/state.h>
#include <cassert>

int main() {
    using namespace arithmetic;
    State current(0, Value::intOf(2));
    current.push_back(Value::intOf(7));

    State writes;
    writes.svIntersect(0, current.get(1));
    writes.svIntersect(1, current.get(0));

    State next = localAssign(current, writes, true);
    assert(sameData(next.get(0), Value::intOf(7)));
    assert(sameData(next.get(1), Value::intOf(2)));
    assert(sameData(current.get(0), Value::intOf(2)));
}
```

This is the pattern behind [parallel assignments](architecture.md#assignments-and-alternatives).
The choice of operation determines what happens when two writes target the
same location.

| Operation | Effect |
| --- | --- |
| `s.set(ref, v)` | Replaces the selected value in `s`. A later write replaces it again. |
| `s.svIntersect(ref, v)` | Intersects the existing selection with `v` and stores the result in `s`. Conflicting valid integers yield an unstable value. |
| `localAssign(current, writes, stable)` | Returns a new state with local writes applied. |
| `remoteAssign(current, writes, stable)` | Returns a new state reflecting uncertainty about remote changes. |

## Storage and missing variables

A UID is an index into `State::values`. `State(3, Value::intOf(8))` has
four slots. Slots 0 through 2 are undefined and slot 3 holds 8. A write
to a higher UID grows the vector and fills intervening slots with default
values. `size()` counts every slot, including gaps.

The four direct setters (`set`, `setUndef`, `setU` and `setX`) use
`writableSlot` to check the reference and grow the vector. A missing or
grouped reference produces a diagnostic and leaves storage unchanged.
Reads never grow the vector. The `define` flag controls creation of a path
inside the slot, independently of UID growth.

| Method | Effect on storage |
| --- | --- |
| `push_back(v)` | Appends one value. |
| `extendU(n)` | Appends `n` unknown wires. |
| `extendX(n)` | Appends `n` unstable wires. |
| `extendN(n)` | Appends `n` valid Boolean false values in the current implementation. Use `Value::gnd()` explicitly for a neutral wire. |
| `trunk(n)` | Resizes to exactly `n` slots. Growth creates undefined entries. |
| `clear()` | Removes all slots. |

`get(ref)` and `operator[]` return a value by copy. Use `set` to change
the stored value. The distinction between an absent slot and a present
slot containing an unknown matters when diagnosing a lookup.

| Input | `State::get` | Runtime evaluation of a variable |
| --- | --- | --- |
| UID in range | Stored value or selected portion | Stored value and UID |
| UID beyond the vector | Diagnostic and unknown wire | Undefined value and the requested UID |

An undefined `Reference` passed to `get` produces a diagnostic and an
unstable wire. See [evaluation](evaluation.md#read-a-value-or-use-its-location)
for how a reference survives a missing variable.

`setUndef` writes an undefined value. `setU` and `setX` construct an unknown
or unstable value using the **outer slot's kind**. For a nested element
with its own kind, use `set(ref, Value::U(Value::INT))` or the corresponding
typed unstable value.

## Partial writes

Use `svIntersect` to accumulate [grouped writes](actions.md#unpacking).
It checks the entire reference tree against the returned tuple before
updating any slot. Direct `get` and `set` operations still require a UID.

Array slices intersect element by element. For example, writing
`[1, 2]` at start 0 and `[1, 2]` at start 1 gives `[1, X, 2]` in either
order. Only the two writes at index 1 disagree.

A direct `Reference` selects a UID and optionally a path through members, array
indices, or bit ranges. A write into an existing array can replace one
element without touching its neighbors. To describe that same write in
an empty assignment state, pass `define = true` so the path can be created.

```cpp
#include <arithmetic/state.h>
#include <cassert>

int main() {
    using namespace arithmetic;
    State current(0, Value::arrOf({10, 20, 30}));
    Reference middle(0);
    bool indexed = middle.slice.index(1);
    assert(indexed);

    State writes;
    writes.set(middle, Value::intOf(99), true);
    assert(writes.get(0).isUnknown());
    State next = localAssign(current, writes, true);
    assert(sameData(next.get(0), Value::arrOf({10, 99, 30})));
}
```

Here `Value::set` creates an unknown array with an undefined first element
and a write at index 1. Local assignment sees an unknown array paired with
an existing array and visits the overlapping elements. The undefined entry
leaves 10 alone, index 1 changes to 99, and index 2 lies outside the write.

This element-wise path requires matching aggregate kinds and an unknown
incoming container. A valid array made with `Value::arrOf` is a whole-value
write. For range length and integer bit constraints, see the
[slice implementation](../arithmetic/value.cpp).

## Stability and visibility

The tables below describe current assignment functions. For the intended
[stability and interference semantics](concepts.md#stability-and-interference),
see the design guide and [known issues](../BUGS).

See [Local and remote assignment](concepts.md#local-and-remote-assignment)
for isochronic regions, net ends, and how a passing guard resolves U.

Both assignment functions copy the current state. If the writes extend
beyond it, they first add unknown wires to cover the new UIDs. Slots beyond
the end of the writes keep their previous values.

The table describes a scalar write of 7 to a slot currently holding 2.

| Function | `stable = true` | `stable = false` |
| --- | --- | --- |
| `localAssign` | Valid integer 7 | Unstable wire |
| `remoteAssign` | Unknown wire | Unstable wire |

An incoming X reaches every affected end immediately, even when the
remote update uses `stable = true`.

Undefined and unknown scalar writes leave the slot alone. Both local and
remote assignments preserve an unchanged slot even when another slot in
the same write becomes unstable. See [value-level assignment](values.md#applying-assignments).

### Vacuity

`vacuousAssign(current, writes, stable)` checks every driven location,
including UIDs and elements beyond the current state. Undefined slots and
unknown scalar writes supply no drive. For a sparse aggregate, only the
driven leaves count.

A stable drive from X to V or N must fire to restore the slot. Repeating
that stable drive is vacuous. An unstable drive is always nonvacuous
because another glitch can propagate even when the stored value stays X.

## Combining states and detecting interference

State operators align entries by UID. Their result lengths differ.

| Operation | Overlapping slots | Remaining slots |
| --- | --- | --- |
| `a & b`, `a &= b` | Apply `intersect` | Keep the longer tail |
| `a \| b`, `a \|= b` | Apply `unionOf` | Drop the longer tail |
| `a.isSubsetOf(b)` | Require each value in `a` to be a subset of its counterpart | Extra slots in `b` must be undefined or unknown. Extra slots in `a` are ignored. |

For example, intersecting `[3, 8]` with `[4]` yields `[X, 8]`. Their union
is `[U]`. The [value rules](values.md#combining-information) explain how
aggregates and mixed encoding states combine.

`areInterfering(a, b)` looks for a shared UID where both values are defined,
neither is unknown, and `sameData` reports a difference. `interfere(a, b)`
returns a copy of `a` with each conflicting slot replaced by an unstable wire.
It checks whole slots, so a disagreement in a valid array can invalidate
the entire slot. Intersection can preserve the other elements.

Equality and ordering ignore trailing UNDEF and U slots without elements.
For example, `[7]`, `[7, UNDEF]` and `[7, U]` compare equal. An interior
hole still has a UID, and an unknown aggregate with a partial write still
occupies a slot. Ordering uses `orderData`, reading past the shorter state
as U. Equality uses the same comparison for retained UNDEF and U slots,
so it distinguishes partial writes such as `U[7]` and `U[8]`. Other slots
use `sameData`. To require the same stored length, compare `size()` first.

## Masks

Masks use unstable wires (X) and unknown wires (U). The three operations
have different conventions.

| Method | Rule | Result length |
| --- | --- | --- |
| `s.mask()` | Emit X for an unstable slot and U otherwise. Undefined values also satisfy `isUnstable()`. | Length of `s` |
| `s.mask(m)` | Replace a slot with U where `m` is unstable. Keep all other slots, including any unmatched tail of `s`. | Length of `s` |
| `s.combineMask(m)` | Emit U if either input is unstable and X otherwise. | Shorter length |

For `s = [3, X, 5]`, `s.mask()` gives `[U, X, U]` and `s.mask(s.mask())`
gives `[3, U, 5]`. Combining the mask with itself gives `[X, U, X]`.

## UID mapping and remote groups

`s.apply(uidMap)` rebuilds the state in place. Entry `uidMap[i]` gives the
destination of old UID `i`. For example, applying `{2, -1, 0}` to
`[10, 20, 30]` yields `[30, undefined, 10]`.

- A negative destination drops the slot. A nonempty map also drops source
  slots beyond the map's length. An empty map leaves the state unchanged.
- Gaps in the destination are undefined. When two sources share a
  destination, the higher source UID writes last.
- When changing layouts, update the [expression UIDs](expressions.md#transform-an-expression)
  that refer to those slots as well.

`s.remote(groups)` works on a copy. For each group it intersects the
constraints at all present ends, then writes the result to every end.
For example, `State(0, 7).remote({{0, 1}})` places 7 at both UIDs.
A wire group containing N, V and U resolves to X at all three ends
regardless of UID order. A group with no defined ends leaves the copy
unchanged.

Groups run once in the supplied order. Overlapping groups see earlier
results. This operation resolves constraints on one net. Use
`remoteAssign` to model delayed knowledge after a write.

## Regions of alternatives

A `Region` stores an ordered vector of states. Use it to preserve alternatives
when a pointwise union would lose the relationship between variables.
For instance, keeping `[0, 1]` and `[1, 0]` as separate states records that
exactly one slot is 1. Their union `[U, U]` loses that relationship.

```cpp
#include <arithmetic/state.h>
#include <cassert>

int main() {
    using namespace arithmetic;
    State current(0, Value::intOf(3));
    Region choices{State(0, 3), State(0, 9)};
    Region results = localAssign(current, choices, true);

    assert(results.states.size() == 2);
    assert(sameData(results[0].get(0), Value::intOf(3)));
    assert(sameData(results[1].get(0), Value::intOf(9)));
    assert(vacuousAssign(current, choices, true));
}
```

Each alternative starts from the same input. The first write is vacuous,
which is enough for the region-level test to return true.

- `State::isTautology()` accepts a state containing only undefined or unknown
  slots, including an empty state.
- `Region::isTautology()` checks whether **any** stored state passes that
  test. It does not search for complementary alternatives.
- An empty region has no alternatives, so its tautology and vacuity checks
  both return false. A region containing one empty state passes both.
- `Region::apply` remaps every state in place. `Region::remote` returns
  the corresponding propagated copies.
