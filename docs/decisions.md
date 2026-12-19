# Design decisions and invariants

This is a reference for reviewing changes across the library. The linked
guides explain the implementation and examples. **Pending** marks agreed
behavior whose implementation is incomplete. [BUGS](../BUGS) records
known violations. [Review questions](../proposals/questions.md) separates
unresolved choices from these decisions.

## Scope and ownership

- Arithmetic represents data-level expressions for CHP, Flow and GC.
  HSE and PRS use the Boolean library for wire-level behavior. Arithmetic
  uses the same expression semantics across its host languages.
- The host owns declarations, specialization IDs, overload selection and
  physical lowering. Arithmetic checks intrinsic operations. The host
  executes selected terms through the caller interfaces.
- The sublanguage validates statements, destinations and guards.
  `checkTypes` infers root signatures without destination expectations.
  `checkRoot` applies a destination constraint to one use.
- Runtime execution consumes checked information. The simulator need
  not maintain type metadata in stored data or perform dynamic type
  checking. Checked evaluation can still use encodings for computation.

See [architecture](architecture.md), [integration](integration.md) and
[host responsibilities](call-resolution.md).

## Physical values and simulation

- Payload kind, encoding state and type signature answer separate
  questions. Check the state before reading data. Valid zero and valid
  false both carry data. Neutral is a known spacer.
- The scalar lattice orders possible states by inclusion. U includes
  neutral and valid states. A guard can resolve uncertainty. X represents
  instability or an illegal encoding. A guard cannot repair it. `UNDEF`
  lies outside the lattice and represents a missing value.
- Wire gates and constraint operations serve different purposes.
  `&` and `|` on wires model physical gates. Intersection combines
  constraints. Join covers alternatives. Data and wires have different
  lattices. Validity tests presence, while truthiness tests the payload.
- Strong indication is the default data-level model. Wire gates have
  their own controlling-input behavior. Do not infer arrival order from
  a snapshot. See W01–W05 in [BUGS](../BUGS).
- Aggregate elements retain independent states. **Pending.** Aggregate
  completion follows a Muller C-element. The simulator advances the
  previous phase. Reading a value must not advance time.
- A net can have ends in multiple isochronic regions. A local change can
  leave remote ends unknown until a passing guard resolves them. U and
  `UNDEF` are not physical writes. Incompatible concurrent writes
  interfere even within one region. A vacuous write cannot introduce
  instability. A stable write can recover an unstable location. See
  W06 and S02–S04 for implementation gaps.
- Parallel actions read one snapshot and accumulate pending writes.
  Choice returns alternatives. The simulator selects and commits them.
  Deterministic selection requires mutual exclusion. Arbitration handles
  nondeterministic selection. CHP precedes state insertion and HSE
  follows it, so guard observations need different interpretations.

See [concepts](concepts.md), [values](values.md), [state](state.md),
[actions](actions.md), [completion](../proposals/synchronization.md)
and [transfer conditions](../proposals/guards.md).

## Graph ownership and checking

- An expression is an acyclic operation graph plus a root operand.
  A root may be a literal or variable. Several roots can share a producer.
  Supply all live roots together, preserve their order and remap each
  external root after transformations.
- A constant carries its binding in `Value::signature` or derives its
  scalar literal kind. A variable gets its declaration by UID and may
  cache it. A computed operand references its producer by index.
  `Operation::signature` is the sole stored result signature for that node.
- Check dependencies before consumers. Resolve and fold constants inline
  so a parent invocation can use a child result immediately. Read types
  from the original edges and values from remapped operands. Edit a copy
  and write it back because graph insertion can invalidate references.
- In a typed workflow, bind or substitute first and run `checkTypes`
  before `tidy` or `minimize`. Cleanup alone cannot validate a graph.
  Unchecked symbolic manipulation and rule patterns have distinct uses.
- Substitution must preserve type compatibility at the replaced operand,
  including a bare root. An incompatible substitution is an **internal
  failure** even if the consumer happens to accept both types. Preserve
  resolved cast targets and selected term IDs. Substitution cannot change
  an intrinsic cast into a constructor or select a different overload.
  See [pending enforcement](../proposals/registry.md#substitution-compatibility).
- Type-preserving renumbering retains signatures. Substitution, extraction
  and rule replacement invalidate affected results through their consumers.
  Recheck all live roots. Use a fresh unresolved graph for a different
  specialization.
- An invalid expression can fail without preventing independent roots
  from being checked. Report the original cause before propagating
  failure. Empty signatures indicate missing or failed inference.

See [expressions](expressions.md), [checker](type-checker.md),
[implementation details](implementation-details.md) and
[rechecking limitations](type-checker.md#rechecking-and-invalidation).

## Type identity and aggregates

- Compare nonempty signatures by kind, registry ID and ordered bounds.
  A specialization has a stable ID. Aliases of that specialization share
  it. Numeric encoding metadata is excluded from identity. Verify each
  encoding field separately when testing numeric results.
- An unresolved type or term comparison, or comparison involving an
  empty signature, indicates an internal failure. A user selecting a
  missing member or an out-of-bounds constant index gets a compiler error.
- Data types describe storage or buses. Terms describe behavior and
  have distinct IDs for overloads. Identity preserves a term signature.
  Terms have no data validity.
- Named structures have nominal identity. Anonymous structures never
  compare equal, even to themselves. Check field count, declaration order
  and field types. A member label compares by name. Its position is a
  cache specific to the resolved containing layout.
- Arrays are homogeneous. Supply an explicit element type before the
  payload. Preserve every dimension, including zero, independently of
  whether the element encoding is concrete. Construction requires a
  concrete element type. **Pending.** Empty payloads lower to synchronization
  wires in the host.
- Array indices accept scalar integers. Slices use start and constant
  length. The start may vary at runtime. A known slice must fit and a
  zero-length slice may start exactly at the end.

See [types and templates](types.md), [comparison semantics](values.md)
and [physical lowering](../proposals/numeric-lowering.md#physical-lowering).

## Specialization, calls and conversions

- A template remains reusable. Evaluate declaration expressions on fresh
  copies with concrete, typed bindings. Within a scope, parameters and
  runtime variables share the UID namespace. Only a bound parameter
  supplies a compile-time value. Nested declarations have their own scope.
- Resolve an invocation once its arguments are concrete. Partial symbolic
  cleanup retains unresolved invocations. Required resolution diagnoses
  a failure before replacing the invocation with `UNDEF`.
- `INVOKE` specializes types. Calls keep template parameters and runtime
  arguments together until resolution. Builders take optional template
  parameters last. `numParams` records the boundary in the operation.
- Resolve a member call using its receiver separately from the remaining
  input signatures. Include the receiver exactly once as the first runtime
  argument. The selected term ID captures template parameters. Query
  input and output signatures by ID. Execute by ID.
- Zero inputs are legal. Zero outputs cannot form an expression. One
  output supplies the result signature. **Pending.** Multiple outputs
  form an ordered anonymous structure with a registry-owned layout ID.
  Layout lookup does not grant anonymous values nominal equality.
  Multi-root evaluation shares intermediate results so one call producer
  executes once for all requested outputs.
- User-defined conversions require explicit casts, including conversions
  between built-in and user-defined types. Resolve a constructor using
  the target specialization, name and template parameters. It takes
  the source alone and returns the target. Retain `CAST` with both target
  and term IDs. Intrinsic casts use the resolved target signature.
- Constant calls require constant inputs, explicit registry eligibility
  and a constant caller. A runtime caller is separate. An unresolved
  label cannot be executed as a checked call or cast.

See [call resolution](call-resolution.md), [operand layouts](implementation-details.md),
[evaluation](evaluation.md) and [registry extensions](../proposals/registry.md).

## Context, encodings and numeric results

- Unconstrained encodings originate in constants. Variables and
  specialized function inputs and outputs have predefined concrete
  signatures. A runtime choice among constants can inherit their open
  encoding. For example, `flag ? 1 : 2` has an unconstrained integer
  result even with a runtime condition. Check both branches.
- Literal kinds require no registry lookup. Concrete built-ins retain
  their kind and a valid registry ID. Boolean, wire and numeric literals
  are distinct. Boolean operators and ternary conditions require scalar
  Booleans. Equality binds compatible operands. Ordering preserves the
  compared numeric values without first narrowing a literal to its peer.
- **Pending checker rule.** `isTrue(x)` accepts only scalar Boolean and
  wire inputs. As with `isValid(x)`, an unconstrained input yields
  unconstrained `WIRE` and a concrete input yields the registered scalar
  wire. Valid false produces a neutral truth wire and an asserted validity
  wire. See [truthiness](../proposals/guards.md#truthiness).
- Unconstrained integers and reals require an explicit cast to mix.
  Concrete fixed and unsigned fixed point use `REAL`. Both literal
  kinds can bind to fixed point. A real literal cannot implicitly bind
  to an integer. Numeric classification follows signatures, not aliases.
- Bind a constant copy at each use. Insert a cast on the consuming edge
  for runtime conversions. Keep shared producers and bare roots intact.
  Assignment permits same-radix concrete numeric conversions. Keep
  cross-radix conversions explicit.
- A numeric grid has spacing `radix^offset`. Check loss where information
  permits. Warn once per implicit binding for precision loss or overflow.
  Explicit numeric casts suppress those warnings. Floor to the target
  grid and wrap in radix complement.
- Infer concrete results bottom-up. The leftmost concrete numeric operand
  selects the family before sorting. A checked commutative operation
  retains that choice. Rechecking keeps a sufficient encoding. A different
  family with identical metadata still has a different identity.

| Operation | Encoding decision |
| --- | --- |
| Addition | Align to the finest spacing and size the entire operand list together, including carry. |
| Subtraction | Subtract later operands from the first in order. Allow negative results. |
| Negation | Preserve spacing and widen when the negated range requires it. |
| Multiplication | Sum widths and offsets. No additional carry digit is required. |
| Shifts | Preserve the binary left operand's encoding. Widen before shifting to keep high bits. |
| Concrete division, pending | Keep the finer fixed-point spacing and account for nonzero divisor bounds. |
| Fixed-point inverse, pending | Reflect the input grid, widen one digit and floor inside the operation. Apply the signed radix rule without an extra cast. |

**Pending.** Preserve mathematical precision through unconstrained
intermediates until conversion. Native payloads can overflow or round.
Known mixed arithmetic literals must contribute their exact values to
range inference before conversion. Compute temporary ranges alongside signatures
during checking. Keep them out of signature identity. If mixed arithmetic
needs a finite encoding and the checker cannot establish a sufficient
range, require an explicit cast.

See [numeric inference](numeric-inference.md), [binding](contextual-inference.md),
[partial folds](../proposals/numeric-folding.md) and
[inverse formulas](../proposals/numeric-operators.md#fixed-point-inverse).

## Writable references

A writable location is observable through `ValRef::ref`. A transformation
must preserve both the presence of a location and the location selected.
Checking destinations before optimization does not waive this requirement.

| Expression | Location contract |
| --- | --- |
| Variable | Identifies its storage. |
| Identity | Preserves the operand's location, if any. |
| Index, slice or member selection | Refines the location of an addressable base. Selecting from a temporary does not create storage. |
| Host call | May provide a location only when explicitly supported. |
| Arithmetic, Boolean and wire operations, conversions, ternary selection and synchronization | Produce a value without a writable location. |

**Pending aggregate references.** Only anonymous structure construction
collects references recursively, in member order. The whole structure is
writable only when every member is writable. In `{x, y + 1}`, selecting
the first member still yields the location of `x`. Named structure and
array constructors do not forward references. Members of stored structures
and elements of stored arrays retain ordinary selection semantics.
See [unpacking](../proposals/registry.md#references-during-unpacking).

**Pending enforcement.** Normalize a unary wire AND, OR or XOR to
`isValid(x)`. Keep a unary Boolean gate if forwarding its operand could
expose a writable location. A fully folded literal has no reference.
Direct builders also accept a single variable, so a one-input gate need
not be the result of folding. See [R05](../BUGS) and the
[cleanup plan](../proposals/operator-properties.md). Unary arithmetic
currently forwards its argument in the runtime evaluator and needs review.

## Evaluation and transformation

- `Operand::get` and `getConst` supply temporary values with input signatures.
  Runtime evaluation returns a value snapshot and any selected location.
  Verify both when testing writable paths. Use `sameData` for simulation
  data and `areSame` for typed identity.
- Sorting requires commutativity. Regrouping requires associativity.
  Neither establishes unary identity. Preserve ordered operand roles,
  template boundaries and checked result identity during matching and
  duplicate elimination. See R05 for the unary gate exception.
- A local rewrite preserves payload, synchronization and defined-domain
  behavior. It may remove a glitch and must never introduce one. Changing
  synchronization requires wider program analysis. Check arrival and
  return to spacer, including dependencies lost by cancellation.
- **Pending.** Binary `sync(data, dependency)` carries the first operand's
  payload and signature without a location. The other operand contributes validity.
  Completion follows a Muller C-element. Wire inversion distributes over
  both inputs. Fold a preceding wire guard into the right-hand side
  as `[g]; x := y` → `x := sync(y, g)`. The destination remains writable.
  [Phase ownership](../proposals/questions.md#6-synchronization-and-state)
  remains open.
- **Pending.** Lossless bottom-up narrowing and top-down precision analysis
  are separate from cleanup. Propagate narrowing through all affected
  uses. Restore an observable encoding where necessary, respecting
  existing casts. Combine all consumers' needs before physical lowering.

See [rewriting](rewriting.md), [evaluation](evaluation.md),
[operator properties](../proposals/operator-properties.md),
[synchronization](../proposals/synchronization.md) and
[numeric lowering](../proposals/numeric-lowering.md).
