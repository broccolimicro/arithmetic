# Design concepts

Imagine sending zero over a bus. The receiver must distinguish “zero
has arrived” from “the bus is ready for the next transfer.” That
distinction affects how we represent a value, when a guard passes and
which algebraic simplifications are safe.

This guide explains the physical model behind the [design decisions](decisions.md). Compare
[implemented value operations](values.md) with [known discrepancies](../BUGS).
[Proposals](../proposals/README.md) cover extensions to the model and
agreed behaviors awaiting implementation.

| Question | Start here |
| --- | --- |
| What can a signal mean? | [The value lattice](#the-value-lattice) and [aggregates](#aggregate-values) |
| When is a result ready? | [Encoding](#delay-insensitive-encoding) and [wire logic](#wire-logic-and-boolean-logic) |
| How can two observers disagree? | [Local and remote assignment](#local-and-remote-assignment) |
| What happens when a guard changes? | [Stability](#stability-and-interference) and [execution](#guards-and-execution) |
| When is a rewrite safe? | [Equivalence and synchronization](#symbolic-equivalence-and-synchronization) |

## The value lattice

A scalar value describes which concrete states are possible. For a Boolean,
the concrete states are neutral (N), valid false, and valid true. Neutral
is a known state of the encoding, distinct from both data values.

| Abstract value | Possible concrete states for a Boolean |
| --- | --- |
| Unknown (U) | {N, false, true} |
| Neutral (N) | {N} |
| Valid false | {false} |
| Valid true | {true} |
| Unstable (X) | Empty set |

The ordering is **set inclusion**. A value lies below another when every
possibility it allows is also allowed by the other. U is the greatest
element and X is the least. The concrete states are mutually incomparable.

```mermaid
flowchart TD
    U["U · Unknown"] --- N["Neutral"]
    U --- F["Valid false"]
    U --- T["Valid true"]
    N --- X["X · Unstable"]
    F --- X
    T --- X
```

### Possibilities and information

Set inclusion and information content describe the same narrowing of
possibilities from opposite directions. If a guard resolves U to true,
the set shrinks from three possibilities to one. The observer has gained
information while moving down the diagram. An ordering that puts more
precise information higher would reverse the diagram.

At X, no legal concrete state satisfies the constraints. Reaching X
indicates a conflict or fault. It gives no usable data value.

### Intersection and union

Intersection (meet) combines simultaneous constraints. Union (join)
summarizes alternatives using the smallest value in the lattice that
covers both. For integers, the same rules give the following results.

| Inputs | Meet | Join |
| --- | --- | --- |
| U and 3 | 3 | U |
| X and 3 | X | 3 |
| 3 and 3 | 3 | 3 |
| 3 and 4 | X | U |
| N and 3 | X | U |
| N and N | N | N |

The distinction between a join and ordinary set union matters here.
The Boolean lattice has no element for exactly {false, true}. Joining
the two valid Boolean values yields U, which also allows neutral. The
result loses the knowledge that the signal was valid. Retaining selected
subsets of possibilities would require a richer representation of U.

### Physical meaning of U and X

**Unknown** means that some value is possible but the observer cannot
yet determine which one. A transition may be pending from neutral to
valid data, from valid data to neutral, or, in some encodings, between
two valid values. The observer does not know when the transition will
occur. A guard can resolve the uncertainty. U also covers missing
knowledge when no particular transition is known to be pending.

**Unstable** represents a physical fault such as a glitch on a wire,
a short, or an illegal encoding. A glitch or short can itself produce
an illegal encoding. The empty set captures the absence of a consistent
legal interpretation. It does not describe the fault's waveform or duration.

The current model treats U and X as largely universal across scalar
types. The data type supplies the context for interpreting the possible
payloads. The model assumes one neutral state. Future encodings may
require multiple distinguishable neutral states or finer distinctions
among the possibilities represented by U.

### Undefined lies outside the lattice

`UNDEF` records that a variable has not yet been assigned. There is no
value to constrain. Encountering it as user-visible simulation data
indicates an internal failure. A variable explicitly assigned U already
has a value in the lattice, even though its concrete state is unresolved.

## Aggregate values

Arrays and structures combine their constituent value spaces as a product.
Each position retains its own lattice value. For a pair of Booleans, all
of the following are meaningful and distinct.

```text
[true, false]    [true, U]    [true, X]    [true, N]
[U, U]           [X, X]       [N, N]
```

In particular, a fault in the second component of [true, X] leaves the
first component known. Treating the pair as a single set of legal tuples
would collapse every pair containing X to the empty set and lose the
location of the fault.

Aggregate validity is determined entirely by the components. A physical
circuit may take time to compute that validity after a component changes.
The delay affects when the aggregate validity can be observed. It adds
no independent state to the abstract aggregate.

## Delay-insensitive encoding

The current model assumes a single neutral codeword. It serves as the
**spacer** between successive data transmissions. A Boolean transmission
can therefore follow the sequence N → false → N → true → N. Each false
or true represents valid data, and each N separates transmissions.

### From wires to values

A dual-rail Boolean illustrates the distinction between a physical
codeword and the abstract state of a value. Here rail 0 asserts false
and rail 1 asserts true.

| Rail 0 | Rail 1 | Interpretation |
| --- | --- | --- |
| 0 | 0 | N, the spacer |
| 1 | 0 | Valid false |
| 0 | 1 | Valid true |
| 1 | 1 | Illegal codeword, represented by X |
| X | 0 | Unstable rail, represented by X |
| 1 | X | Unstable rail, represented by X |
| X | X | Both rails unstable, represented by X |

The last three rows are examples. An X in a rail column denotes a
physical instability on that wire. In the 1, 1 case both rails can be
individually stable while their combination violates the code. Both
situations map to the same abstract X. U describes the observer's
uncertainty and has no dedicated physical codeword.

### Why the model starts with one spacer

The broader design models legal transitions between codewords as a
bipartite graph. An edge represents an allowed transition. The two
partitions need not correspond to data and spacer phases.

For example, a two-bit Gray cycle can carry the successive values
0 → 1 → 2 → 3 → 0 using the codewords 00 → 01 → 11 → 10 → 00. Each
transition changes one wire. All four codewords carry data, including
00. No codeword is reserved for a spacer. Other protocols, including
variants of 2-of-5 encoding, can admit multiple spacers.

The single N in the value lattice deliberately limits the initial scope.
It cannot express which of several spacers was observed or which
transitions a particular code permits.

### Arithmetic and indication

The current design assumes **strong indication** for data arrival. An
operation waits for all required inputs to become valid before producing
valid data. This conservative default lets a specification omit the
circuit decisions needed to produce a result early.

For addition, the results for a snapshot of the inputs are
symmetric in the two operands.

| Left | Right | Result |
| --- | --- | --- |
| 3 | 4 | 7 |
| 3 | N | N |
| N | N | N |
| 3 | U | U |
| N | U | N |
| 3 | X | X |
| N | X | X |
| U | X | X |

Instability takes precedence, followed by the spacer and then uncertainty.
For example, N plus U stays neutral because a required input is still a
spacer. N plus X exposes the instability. Multiplication also requires
both inputs. Zero is not a controlling input, so 0 times X yields X.
This matters when [checking arithmetic rewrites](rewriting.md#check-a-rule-against-its-input-domain).

### Early output and arrival order

A valid true input determines the Boolean result of OR. Whether a circuit
may assert that result before the other input arrives is a separate
design decision. Early output can introduce instability unless the
specification accounts for the order of events.

Consider Boolean AND with one input at N. If the other input glitches
first, the operation observes `N && X`, which yields X. A later valid
false on the first input cannot establish that the earlier output was
stable. If false arrives first, a circuit designed for early output may
be able to mask the glitch. A table of final input values alone cannot
distinguish these histories.

The [Boolean operators](values.md#wire-and-boolean-logic) wait for both
inputs. To express early output, combine wires directly. For example,
`isTrue(a) | isTrue(b)` can assert as soon as either Boolean is true,
even while the other is neutral. In contrast, `isTrue(a || b)` waits
for both. The wire expression gives a truth signal. It cannot distinguish
valid false from a spacer. Design the completion and reset conditions
explicitly when the consumer needs that distinction.

## Wire logic and Boolean logic

A wire is a dataless value. Its two concrete states are asserted (V)
and neutral (N). The arithmetic and Boolean libraries are intended to
agree on wire semantics. Wire operators are exempt from the strong
indication assumption for encoded data.

```mermaid
flowchart TD
    U["U · {V, N}"] --- V["V · {V}"]
    U --- N["N · {N}"]
    V --- X["X · Empty set"]
    N --- X
```

### Wire constraints and gate operations

A wire has two concrete levels. Its lattice contains all four subsets
of {N, V}. Encoded data uses a different lattice because a datum can span
multiple wires. For example, a dual-rail Boolean has three legal concrete
codewords. Its lattice represents each singleton, the empty set, and the
full set. It cannot represent every subset of the legal codewords.

The sibling Boolean library distinguishes two operations that both have
an informal reading of “AND”. Intersecting two constraints asks which
levels are allowed by both. Evaluating a gate asks which output levels
can result from its inputs. The distinction also applies to OR.

In `boolean/cube.h` and `boolean/cube.cpp`, each wire occupies two
membership bits. The low bit allows N and the high bit allows V.
These bits encode a set of possibilities for **one** wire. They are
unrelated to the two physical rails of a Boolean datum.

| Arithmetic wire | Boolean literal | Stored bits | `cube::get` |
| --- | --- | --- | --- |
| X | X | 00 | -1 |
| N | 0 | 01 | 0 |
| V | 1 | 10 | 1 |
| U | - | 11 | 2 |

Use the operand type to distinguish gate evaluation from constraints.

| Operation on wire values | Arithmetic API | Boolean reference |
| --- | --- | --- |
| Physical AND gate | `a & b` | `cube::sv_and` |
| Physical OR gate | `a \| b` | `cube::sv_or` |
| Intersect constraints | `intersect(a, b)` | `cube::sv_intersect` |
| Join alternatives | `unionOf(a, b)` | `cube::sv_union` |

For example, a high input forces an OR gate high when the other input
is unknown. Joining the alternatives V and U leaves both levels possible.
The table gives the Boolean library's results.

| Inputs | Intersection | Union | Gate AND | Gate OR |
| --- | --- | --- | --- | --- |
| V, U | V | U | U | V |
| N, U | N | U | N | U |
| V, N | X | U | N | V |
| N, X | X | N | X | X |
| V, X | X | V | X | X |

The [arithmetic wire gates](values.md#wire-and-boolean-logic) mask X
when the other input controls the result. In either order, AND with N
gives N and OR with V gives V. The Boolean library tracks the difference
in its unused `sv_and` and `sv_or` methods as B01 in its BUGS file.
These arithmetic gate conventions also apply to symbolic
wire expressions. The [state operators](state.md#combining-states-and-detecting-interference)
combine constraints across UIDs, and [action operators](actions.md#compose-alternatives)
compose writes and choices.

### Converting data to wires

Both conversions return a wire. Validity tests whether data is present.
Truthiness also tests the payload. For example, a transmitted zero
asserts the validity wire while leaving the truth wire neutral.

| Encoded input | `isValid(x)` | `isTrue(x)` |
| --- | --- | --- |
| Valid false or numeric zero | V | N |
| Valid true or nonzero number | V | V |
| N | N | N |
| U | U | U |
| X | X | X |

### Aggregate completion

`wireOf` reads the supplied container state. The simulator owns completion
history, so reading validity never advances the completion detector.
See the [completion proposal](../proposals/synchronization.md#aggregate-completion)
for the agreed phase trace and handling of U and X.

## Local and remote assignment

The simulator assigns each operation to an **isochronic region**. When an
operation depends on an assignment in another region, the connecting net
has an end in each region. A single net can span any number of regions.
The ends are electrically connected, but the delay between regions is
arbitrary. Modeling each end separately makes the isochronic fork assumption
explicit in a quasi-delay-insensitive (QDI) circuit.

A variable ID identifies one end of the net. Every use of that ID sees
the transition at the same time, even along paths that later reconverge.
To model a fork with independent arrival times, give its ends distinct
IDs and use remote assignment. Repeating an ID never creates another end.
This timing assumption concerns the inputs to gates. It does not specify
the delay through a sequence of gates.

Here “region” describes circuit locality. The C++ type
[`arithmetic::Region`](state.md#regions-of-alternatives) represents a
collection of alternative states. Its entries do not designate physical
regions.

### One assignment, several observations

The global state records the current value from the simulator's perspective.
Each end records what its region knows about that net. Write `x'0` and
`x'1` for the ends of net `x` in regions 0 and 1.

This example compares settled observations before and after a transfer.
It omits the intermediate spacer required by the single-spacer encoding.
The [transfer rules](#enabling-a-data-transfer) cover individual transitions.

A completed change from 3 to 4 in region 0 has two effects. The local
assignment sets `x'0` to 4. The remote assignment sets `x'1` to U because
region 1 cannot yet establish whether the change has arrived. Considering only
the settled endpoints gives the possibilities 3 and 4. U conservatively includes other
values because the scalar lattice cannot represent just that pair.

Neither U nor UNDEF can be physically driven onto the net. U describes a
region's lack of knowledge. UNDEF indicates a missing assignment and
usually points to a compiler error if it reaches simulation. An unknown
slot in a pending write therefore differs from a remote end becoming
unknown as a consequence of a concrete write.

### What a passing guard establishes

Only a guard in the observing region resolves that end's uncertainty.
The following two guards are alternative observations starting from the
same state after the write.

| Event | Global x | End x'0 | End x'1 |
| --- | --- | --- | --- |
| Initially | 3 | 3 | 3 |
| Region 0 assigns 4 | 4 | 4 | U |
| Region 1 tests `x'1 == 7` and fails | 4 | 4 | U |
| Alternatively, region 1 tests `x'1 != 7` and passes | 4 | 4 | 4 |

Both 3 and 4 satisfy the inequality. The guard's truth alone cannot
identify which value arrived. Passing the guard establishes that the
region has waited for the relevant transition, so the simulator can
copy the actual value 4 from global state. A failed guard leaves the
end unresolved. Resolving one end does not acknowledge a transition
on behalf of other regions.

### Groups of net ends

Each group passed to [`State::remote`](state.md#uid-mapping-and-remote-groups)
lists the UIDs of ends of one net. Intersection combines constraints
from those ends. For example, intersecting U with the assigned value 4
recovers 4. This computation can reconstruct the global value while
the observing end remains U until its guard passes.

Competing assignments to the same net from different regions must
produce interference. Detecting that competition requires accounting
for the shared net even when the destination UIDs differ.

## Stability and interference

The simulator distinguishes enabling an assignment from firing it.
For a normal data transfer the preceding guards must be satisfied and
the destination and source must be in opposite phases.

| Destination | Source | Enabled transition |
| --- | --- | --- |
| Neutral | Valid | Receive data |
| Valid | Neutral | Return to spacer |

Firing updates the local and global states. If an enabled, nonvacuous
assignment loses its enabling condition before it fires, the pending
transition can glitch. The simulator represents that instability with X.
A stable request that leaves the driven value unchanged is vacuous.
An unstable assignment can produce another glitch even if the net
already reads X. It must count as nonvacuous. The current helpers
still miss some repeated drives (S08).

### When a guard counts as passed

The simulation stage determines what event can record a guard observation.

- **CHP precedes state variable insertion.** A guard can stand for a
  transition if a state variable is later synthesized at that point.
- **HSE follows state variable insertion.** A guard alone has no transition
  to record its satisfaction. If it becomes false before the dependent
  assignment fires, the simulator cannot retain the earlier observation
  as a completed guard passage.

In HSE, enabling carries guard information forward. A previously enabled
nonvacuous transition that loses its guard remains a candidate with
unstable readiness. Firing reports the instability. The simulator commits
guard information only on a stable, nonvacuous firing. This distinguishes
a transient observation from the [passing guard](#what-a-passing-guard-establishes)
that resolves a remote end.

The CHP distinction describes the intended model. Both current simulator
implementations carry guards through vacuous transitions and restrict
state on stable, nonvacuous firings. That shared implementation alone
does not establish independent guard events in CHP.

### Competing assignments

Interference requires incompatible writes to the same net. This applies
within one isochronic region and across regions. Two requests for the
same level agree. Competing requests for opposite levels interfere.

HSE checks a firing against the history of assignments that fired while
it was pending. For a detected conflict, the group of net ends receives
X in the same simulated update. This is a stronger effect than the loss
of knowledge caused by an ordinary remote change.

### Recovery and masking

A guard can resolve U but cannot repair X. A stable drive can restore a
concrete value. For a three-end net, the Boolean operations used by HSE
give the following trace when the recovering assignment drives end 0.

| Event | Global ends | Regional observations |
| --- | --- | --- |
| Incompatible writes interfere | X X X | X X X |
| Stable drive to V at end 0 | V V V | V U U |

A separate controlling input can prevent instability from propagating
to a dependent output. A passing OR guard with one asserted input can
leave an unstable input untouched. Masking the fault and repairing the
net are different events.

Instability and interference are both diagnostic events and physical
conditions. Some circuits tolerate instability on specific nets during
particular phases. Preserving unaffected signals lets the simulator
determine whether a glitch reaches an observable output.

### Implementation boundaries

The relevant sibling sources are `hse/hse/simulator.cpp` and
`chp/chp/simulator.cpp` in `simulator::enabled` and `simulator::fire`.
HSE uses Boolean cubes and covers. CHP uses arithmetic states and regions.
The trace above checks the update operations after a conflict has been
identified. It does not establish that scheduling detects every conflict.
See [BUGS](../BUGS) for the single-spacer transfer issue (W06) and the
HSE guard preprocessing investigation (H01).

## Guards and execution

A guard describes the condition for proceeding. What records that the
condition held depends on the circuit represented by the simulator.

### HSE and CHP

In HSE, a guard describes part of the transistor stack driving a
transition. The model assumes a single gate. There is no intermediate
gate output to remember a momentary assertion of the guard.

CHP guards can compute conditions over complex data. Evaluating one may
require several gates and produce real internal wire transitions. CHP
also precedes state variable insertion. A later synthesis step can add a
state variable to remember that a guard passed.

Consider `[x]; [y]; z+`. Suppose x asserts, returns to neutral, and
only then y asserts.

| Model | Intended interpretation |
| --- | --- |
| CHP before insertion | A future state variable could record the observation of x, allowing z to rise later. |
| HSE without intervening storage | The earlier assertion of x cannot enable z. Both conditions must hold through the firing. |

This is the working interpretation. The aim is for wire-level CHP and
HSE specifications to agree wherever state insertion makes no difference.
See [guard equivalence](../proposals/synchronization.md#guard-equivalence)
for an open question about CHP observations.

### Enabling a data transfer

The current [action guard builder](actions.md#guards-and-selection)
combines nonconstant source expressions. A simulator needs the destination
state and the preceding guards as well to make the full decision. See
[the transfer proposal](../proposals/guards.md#enabling-a-data-transfer).

### How the simulators check a guard

Both simulators call a guard helper during `enabled()`. Arithmetic returns
1 for a valid result, −1 for neutral and 0 for any other state, including
a pending U or an unstable X. During `fire()`, a
stable, nonvacuous transition intersects the guard action with both the
local and global states.

* HSE calls `boolean::passes_guard` with the stripped local encoding.
  In `../boolean/boolean/cube.cpp`, each variable ID occupies one slot
  per cube. The helper checks local, global, assumption and guard
  constraints together. In `cover.cpp`, it takes the highest result
  over assumption and guard cube pairs and intersects the constraints
  of tied nonblocked pairs, clearing conflicting slots with `xoutnulls()`.
  A passing cube can therefore outweigh an unstable alternative.
* CHP calls `arithmetic::passesGuard` in `arithmetic/expression.cpp`.
  It delegates to [two-state evaluation](evaluation.md#evaluate-a-synchronized-source),
  which evaluates each operation locally and globally, marking the local
  result X for instability, opposite concrete phases or different valid
  payloads. A pending controlling input can mask instability at a wire
  gate during this forward walk. A globally valid root can resolve a
  local U. On a valid result, `Operation::propagate` walks back through the graph to record
  observations. For an asserted wire OR it copies globally asserted
  inputs. This walk happens after the pass decision and cannot recover
  correlations already lost in intermediate values.

For a concrete comparison see [wire distribution](rewriting.md#wire-distribution-and-shared-inputs).
The helpers operate on different representations. The Boolean helper
receives a cover that already expresses the alternatives.

### What an OR guard tells the observer

Suppose the local ends of x and y are U and both global values are V.
Either input suffices for `[x | y]`. The Boolean guard helper used by HSE
combines the constraints from both passing terms. It returns both x and
y asserted in the guard action. HSE applies that information at a stable,
nonvacuous firing.

Arithmetic follows the [same observation policy](decisions.md#net-ends-and-guards).
If global x is V and global y is N, only x passes. The action records
x as V and leaves local y unknown. In `[x | (x & y)]` the second branch
also fails in this case, so it contributes no observation of y.

For a bare guard `[x]`, a pass records the assigned value of x directly.
For a compound guard the reverse walk starts at the root and marks the
operations needed by each participating path. A shared operation only
needs one such path. Each observed variable contributes its global value,
so repeated observations of the same end agree.

An asserted wire OR follows every asserted input. A neutral wire AND
follows every neutral input. In the opposite phases both gates require
all inputs. Wire NOT observes the opposite phase, and a conditional
observes its condition and the selected branch. A masked unstable input
contributes nothing. For example, when x is locally U and globally V,
`[x | ~x]` records V through x and skips the negated branch.

### Passive, vacuous, and infeasible

These concepts answer different questions about a specification.

- **Passive** describes an observation that drives no net.
- **Vacuous** describes a stable action that produces no change. For
  example, stably assigning 1 to a variable already holding 1 is vacuous.
  A claim of unconditional vacuity must hold for every admissible state.
- **Infeasible** means that no admissible state lets the guard pass.
  The wire expression `V & N` always produces N. A guard `[x]` with x
  currently neutral is merely blocked if x may later assert.

The [classification methods](actions.md#classification-and-empty-groups)
inspect expression structure. A complete feasibility check may require
reasoning about constraints beyond the expression itself.

### Choice and mutual exclusion

The arithmetic library represents alternative outcomes. The simulator
selects among enabled alternatives according to the specification.

- **Deterministic selection** requires mutually exclusive guards. If
  competing guards are enabled together, the simulator reports a mutual
  exclusion error.
- **Nondeterministic selection** permits simultaneous requests. An
  arbiter or synchronizer implements the exclusive selection of one
  winner. Exclusivity applies to the grant even when requests overlap.

An empty choice has no possible continuation and represents deadlock.
A choice containing one empty parallel group has a continuation that
performs no writes and represents skip. Both currently produce an
asserted aggregate guard, so inspect the alternatives to tell them apart.

## Symbolic equivalence and synchronization

CHP, Flow, and GC share the arithmetic library's data-level rewrite
semantics. HSE and PRS operate at the wire level and do not use this
library. HSE provides a useful comparison for circuit behavior, but its
simulation rules do not define a second arithmetic rewrite policy.

### What a rewrite must preserve

A local rewrite must preserve both the mathematical result on the
applicable domain and the synchronization behavior. It may remove a
glitch and must never introduce one. Only static or dynamic analysis of
the surrounding program can justify changing synchronization.

A dependency can serve two purposes. The consumer may need the payload
to compute its answer, and it may need to observe the producer's
transition before it can proceed. Simplification can eliminate the first
need while leaving the second intact. In that case, retain a wire
expression for the eliminated dependency's validity.

For example, replacing `x * 0` with an unconditional zero lets a consumer
observe valid data before x arrives. It also leaves the result valid
when x returns to the spacer. Both changes break synchronization even
though every valid integer input produces the right number.

### Representing a synchronized zero today

Compare the integer payload and state directly using the
[value conversions](values.md#conversions). This example evaluates
snapshots without building an expression graph.

```cpp
#include <arithmetic/value.h>
#include <cassert>

int main() {
    using namespace arithmetic;
    for (Value x : {Value::intOf(7), Value::intOf(0),
                    Value::gnd(Value::INT), Value::U(Value::INT),
                    Value::X(Value::INT)}) {
        Value product = x * Value::intOf(0);
        Value zero = sync(Value::intOf(0), x);
        assert(product.type == zero.type && sameData(product, zero));
    }
}
```

The same operation builds an expression with `sync(Expression::intOf(0), x)`.
The [default rules](rewriting.md) apply this rewrite during minimization.
The replacement uses an integer literal. Recheck the result before using
it in a graph that requires a specific encoding.

The [sync operation](decisions.md#synchronization) gates
only the source validity. A wire guard gives `x := sync(y, g)`. A Boolean
predicate needs `x := sync(y, isTrue(p))` because valid false has asserted
validity. See the [implementation plan](../proposals/synchronization.md).

### Mathematical model and optimization goals

Symbolic reasoning currently assumes mathematical integers and reals.
Concrete evaluation uses finite machine representations. Division by
zero lies outside the mathematical domain, so cancellation of `x / x`
does not require proof that `x` is nonzero. The rewrite still needs to
preserve synchronization with `x`. The [numeric checker](numeric-inference.md) models
concrete encodings. Proving that a rewrite preserves a particular encoding
and its rounding behavior remains [deferred](../TODO).

Canonicalization aims to make equivalent expressions comparable. Keeping
a common form helps structural comparison without guaranteeing that every
equivalence can be decided. Minimization is intended to let the caller
choose an objective. The current [minimizer callback](integration.md#add-a-custom-minimizer)
can perform custom transformations. The built-in search applies one
match at a time without comparing scores for alternative results.
