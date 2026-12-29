# Design decisions and invariants

This file is the single source of truth for arithmetic design decisions and invariants.
Record each accepted decision or invariant here as one simple line.
Guides explain the rules and describe current behavior. Proposals track implementation plans and open questions.
 **Pending** marks agreed work that remains incomplete.
A pending heading applies to every rule beneath it until the next heading.
See [BUGS](../BUGS) for known violations, [TODO](../TODO) for implementation order and [proposals](../proposals/README.md) for open choices.

[Scope](#scope-and-ownership) · [Simulation](#physical-values-and-simulation) · [Graphs](#graph-ownership-and-checking) · [Types](#type-identity-and-aggregates) · [Calls](#specialization-calls-and-conversions) · [Numbers](#context-encodings-and-numeric-results) · [References](#writable-references) · [Rewriting](#evaluation-and-transformation)

## Scope and ownership

- CHP, Flow and GC share one data-level expression and rewrite model.
- HSE and PRS use the Boolean library for wire-level behavior.
- Arithmetic implements intrinsic operations.
- The host registry owns declarations, specializations, named layouts and overload selection.
- Arithmetic asks the registry for signatures and IDs without reading host declarations.
- The host executes selected terms through caller interfaces.
- The sublanguage checks statements, guards and assignment destinations.
- The sublanguage chooses the physical encoding and lowers the circuit.
- A future numeric encoder would handle value conversion separately from physical lowering.
- Runtime execution uses checked encodings without dynamic type checking.

See [architecture](architecture.md) and [integration](integration.md).

## Physical values and simulation

### Values and uncertainty

- Payload kind, physical state and type signature describe separate properties.
- Inspect the physical state before interpreting the payload.
- Valid zero and valid false both represent transmitted data.
- N represents one known spacer in the current encoding model.
- Legal codeword transitions depend on the encoding and may use several spacers or none.
- The scalar lattice orders sets of possible concrete states by inclusion.
- U includes the spacer and every valid payload.
- U can represent an in-flight transition whose arrival time is unknown.
- X is the empty set of legal states.
- A glitch, short or illegal codeword can produce X.
- Individually stable wires can form an illegal codeword.
- `UNDEF` lies outside the lattice and denotes a missing value.
- An unassigned variable reaching simulation usually indicates a compiler failure.
- Aggregate elements retain independent physical states.

### Gates and indication

- Wire and encoded-data lattices have different concrete states.
- Arithmetic and Boolean wire operations must agree on physical behavior.
- Wire `&` and `|` model physical AND and OR gates.
- Intersection combines simultaneous constraints.
- Join covers alternative possibilities.
- Joining identical values preserves that value.
- Every value is a subset of itself.
- The join of distinct concrete scalar states is U.
- Joining scalars of the same kind preserves that kind.
- Intersecting V with U yields V.
- Joining V with U yields U.
- A physical AND of V and U yields U.
- A physical OR of V and U yields V.
- Strong indication is the default for encoded data arrival.
- A strongly indicating operation waits for every required input to become valid.
- Arithmetic and Boolean AND, OR and XOR propagate X before N and N before U.
- Express early output explicitly with wire gates.
- Multiplication by zero still depends on the other input.
- A neutral wire input masks U or X on the other input of an AND gate.
- An asserted wire input masks U or X on the other input of an OR gate.
- A snapshot cannot establish the order in which inputs arrived.
- Validity observes the presence of data.
- Truthiness observes whether the payload asserts a predicate.
- Valid false has asserted validity and neutral truthiness.
- Equal valid strings intersect to themselves and different valid strings intersect to X.

### Aggregate completion · Pending

- Aggregate data comes from the constituent elements.
- Aggregate completion can lag the states of the elements.
- A Muller C-element asserts completion when all elements are valid.
- The C-element resets completion when all elements are neutral.
- Mixed concrete phases retain the previous completion state.
- A concrete input matching the previous output masks U or X on the other input.
- A concrete input opposing the previous output lets U or X on the other input propagate.
- Two unknown inputs yield unknown completion.
- Arithmetic treats the supplied aggregate validity as the previous completion state.
- The simulator advances completion history on events.
- Reading a value never advances time.

### Net ends and guards

- Each simulated operation belongs to one isochronic region.
- A net has an electrically connected end in each participating region.
- Each end of a net has a distinct variable ID.
- All uses of the same variable ID observe the same transition at the same time.
- During simulation, U at a net end arises from an assignment in another region.
- Two-state guard evaluation resolves all uses of an unknown ID consistently against global state.
- A pending controlling wire input can mask X without repairing the unstable input.
- Single-state evaluation need not track correlations between repeated unknown inputs.
- Delay between regions is arbitrary.
- Global state records the assigned value of a net.
- Each net end records its region's knowledge of that value.
- A local assignment updates the end in the assigning region.
- A write that leaves a net unchanged preserves remote knowledge.
- An ordinary change makes remote observations of that net unknown.
- Neither U nor `UNDEF` can be physically driven.
- A remote group identifies ends of one net.
- Intersect all end constraints in a group before broadcasting the result to every end.
- A conflict or X in a wire group makes every end X regardless of UID order.
- Intersecting end constraints can recover the global value.
- **Pending** Wire guards follow Boolean `passes_guard` readiness and passing actions for equivalent guards under an unrestricted assumption.
- **Pending** A required wire level passes when both local and global constraints permit it, even when both are U.
- **Pending** A literal contradicted by matching concrete snapshots is blocked.
- **Pending** A required literal with incompatible snapshots or an unstable end returns status 0.
- **Pending** Equivalent bare and computed wire guards produce the same readiness and observations.
- **Pending** Intersect tied passing guard constraints and leave conflicting observations unknown.
- Two-state evaluation records contributing global observations only for a valid result.
- Evaluation keeps observations separate from local and global state until the caller commits them.
- A passing local guard resolves an observed U to the assigned value when known.
- **Pending** When global knowledge is U, a passing wire literal supplies its required level as evidence.
- Combine observations from all passing guard alternatives into one guard action.
- A passing wire OR acknowledges every passing input, even when one alone suffices.
- A branch that does not contribute to the guard result adds no observations.
- A passing guard action must agree with known global values.
- A failed guard leaves the observation unresolved.
- Resolving one end does not acknowledge the transition in other regions.
- A guard cannot repair X.
- A stable drive can restore an unstable location.
- A controlling input can mask instability without repairing its source.
- Arithmetic's `Region` represents alternative states, independently of circuit locality.

### Transfers and interference

- An ordinary transfer requires satisfied guards and opposite source and destination phases.
- A neutral destination receives valid data.
- A valid destination returns to neutral when the source supplies the spacer.
- Firing an assignment updates the local and global states.
- Losing enablement before a nonvacuous assignment fires can produce a glitch.
- Missing destinations do not make a drive vacuous.
- Sparse writes contribute only their driven leaves to vacuity checks.
- A vacuous assignment changes nothing and cannot introduce instability.
- An unstable assignment is never vacuous, even if the stored value stays unchanged.
- A repeated glitch can propagate from a net already at X.
- **Pending** Driving different valid data without an intervening spacer produces X.
- Incompatible concurrent writes to the same net interfere within or across regions.
- Compatible writes to the same net do not interfere.
- Partial array and structure writes interfere only where both drive the same element incompatibly.
- Detected interference drives all ends of the net to X in the same simulated update.
- Instability and interference affect physical state as well as diagnostics.

### Actions and selection

- Parallel actions read one snapshot and accumulate writes separately.
- An assignment reads its destination and source from the same snapshot.
- Unpacking requires matching ordered layouts and writable destinations before execution.
- Unpacking captures every destination index from the input snapshot.
- A missing location or malformed tuple rejects the entire unpacking write.
- Two-state assignment evaluation resolves the destination locally and evaluates the source against both states.
- Parallel assignments accumulate observations without reading one another’s observations or writes.
- Each choice alternative has its own observations in the same order as its pending writes.
- Repeated and overlapping destinations intersect their writes.
- A choice supplies alternatives for the simulator to select and commit.
- A passive observation drives no net.
- An infeasible guard cannot pass in any admissible state.
- A temporarily blocked guard may pass later.
- Deterministic guards must be mutually exclusive.
- Simultaneous deterministic grants are a simulation error.
- Nondeterministic requests may overlap because an arbiter grants one winner.
- An empty choice represents deadlock.
- One empty parallel alternative represents skip.
- CHP precedes state insertion, so a guard may represent a future stored transition.
- HSE follows state insertion, so a guard alone cannot record a transition.
- An HSE guard must hold through the dependent firing to count as passed.

See [concepts](concepts.md), [values](values.md), [state](state.md), [actions](actions.md), [completion](../proposals/synchronization.md) and [guards](../proposals/guards.md).

## Graph ownership and checking

### Roots and signatures

- An expression consists of an acyclic operation graph and a root operand.
- A literal or variable can be a root without an operation.
- Multiple roots can share one producer.
- Multi-root evaluation executes a shared producer once for all requested outputs.
- Runtime evaluation returns one result per requested root, including repeated roots.
- Supply all live roots together and preserve their order.
- Remap every external root after graph transformations.
- A bound constant stores its signature in `Value::signature`.
- An unbound scalar literal derives its kind from its payload.
- A variable reads its declaration from the signature vector by UID.
- Runtime data variables have concrete declarations.
- A checked variable operand caches its declaration in `cnst.signature`.
- An expression operand references its producer by index.
- `Operation::signature` is the sole stored result signature of a producer.
- Operation identity includes the result signature and template parameter count.
- A checked operation differs from an otherwise identical unchecked operation.
- Variable and expression references compare by operand kind and index.

### Checking order

- Bind parameters or substitute inputs before checking a specialization.
- `checkTypes` infers root signatures without expected destination types.
- Check producers before consumers in one bottom-up traversal.
- Resolve and fold constant children immediately so enclosing invocations can use them.
- Read input signatures from original edges and values from remapped operands.
- Edit an operation copy and write it back because insertion can invalidate references.
- Write back refreshed caches even when operand identity is unchanged.
- Erase a producer only after all surviving uses have been remapped.
- `checkRoot` applies the sublanguage's destination constraint to one use.
- Check typed graphs before calling `tidy` or `minimize`.
- Unchecked symbolic cleanup does not guarantee later type-checking equivalence.
- Preserve the original symbolic graph when later specialization needs it.
- An empty signature indicates missing or failed inference.
- Diagnose the original error before propagating failure.
- A failed root must not prevent checking independent roots.

### Graph edits

- Type-preserving renumbering retains checked signatures.
- Substitution checks the replaced operand even when its consumer accepts both types.
- The same substitution rule applies to bare roots and nested inputs.
- A checked input requires a checked replacement with an identical signature.
- An unchecked or incompatible replacement for a typed input is an internal failure.
- A rejected substitution leaves that input in place.
- Unchecked inputs permit symbolic substitution.
- A mapping from a reference to itself preserves cached information.
- UID substitution invalidates every matched consumer even for a same-type replacement.
- Substitution tests original signatures before invalidating affected producers.
- Substitution leaves newly imported expressions outside the current replacement pass.
- Substitution preserves resolved cast targets, conversion mechanisms and selected term IDs.
- Substitution, extraction and rule replacement invalidate changed results and their dependents.
- Unaffected producers retain their signatures.
- Recheck every live root after a semantic edit.
- Start from an unresolved graph to choose a new specialization or overload.

See [expressions](expressions.md), [type checking](type-checker.md) and [implementation details](implementation-details.md).

## Type identity and aggregates

### Identity

- Data types describe storage and buses.
- Terms describe circuits that implement behavior.
- Identity preserves the complete input signature, including a term signature.
- Terms have no data validity.
- Compare signatures by kind, ID, ordered bounds and recursive anonymous members.
- Numeric encoding fields do not participate in signature identity.
- Each specialization has a stable registry ID.
- `Signature::TYPE_TEMPLATE` identifies a template declaration by registry ID.
- A template declaration requires a nonnegative ID.
- A template declaration is outside the data type classifications.
- A template identifier uses `Value::TYPE` with a `Signature::TYPE_TEMPLATE` signature.
- A type argument must identify a concrete type even inside an aggregate.
- Type checking resolves constant member selections before folding them.
- Aliases of a specialization share its ID.
- `Signature::OVERLOAD` identifies a callable name even when it has only one candidate.
- An overload set requires a nonnegative registry ID.
- An overload set is outside the data type classifications.
- An overload identifier uses `Value::TERM` with a `Signature::OVERLOAD` signature.
- An overload set cannot serve as a concrete template argument.
- Only a selected term can execute, even for a singleton overload set.
- Distinct overloads have distinct term IDs.
- Comparing an empty signature is an internal failure.
- Comparing unresolved types, terms or named structures is an internal failure.
- `areSame` compares typed identity, including constant bindings.
- `sameData` compares simulation data independently of signature metadata.

### Structures

- Prefer named structures for ordinary data.
- Named structure identity is nominal.
- Equal fields cannot make different named types equal.
- Anonymous signatures store their ordered member signatures directly without a registry ID.
- An anonymous signature is concrete when all its members are concrete.
- Matching anonymous signatures establish layout equivalence only.
- Anonymous structure values compare unequal to every structure, including themselves.
- Select named structure members by name only.
- Select anonymous structure members by zero-based compile-time integer position only.
- An out-of-bounds member position is a compiler error.
- A member label compares by name.
- Resolve the containing type before looking up a member.
- Named field lookup returns the full signature and zero-based position together.
- Only a data field has a positional index in a named lookup result.
- The host diagnoses missing fields once and returns an empty member result.
- A cached member position belongs to one resolved layout.
- A failed member lookup clears any cached position.
- Selecting a missing member is a user-facing compiler error.
- A structure target expression must resolve to a concrete named scalar structure.
- Each named construction reads its registered layout once per check.
- Named field selection uses the returned member position and signature without fetching the layout.
- Structure construction checks field count and binds fields in declaration order.
- Folding and runtime construction preserve the resolved structure signature.

### Arrays and slices

- Every array has one homogeneous element type.
- `Operation::ARRAY` is the only array constructor.
- Operand zero declares the concrete element type and contributes no element.
- Ordered bounds survive resolution even when the element encoding is still open.
- An empty array retains its element type and zero-length dimension.
- **Pending** Physical lowering represents an empty payload with a synchronization wire.
- Array indices accept any scalar integer type.
- Indexing removes the outermost array dimension.
- A slice takes a start index and a constant nonnegative length.
- A slice start may vary at runtime.
- Evaluation checks runtime indices against the actual array.
- Slicing replaces the outermost bound with the slice length.
- A zero-length slice may start exactly at the end of the array.
- A known out-of-bounds index or slice is a user-facing compiler error.

See [types](types.md), [value comparison](values.md) and [physical lowering](../proposals/numeric-lowering.md#physical-lowering).

## Specialization, calls and conversions

### Templates

- Specialize hierarchical declarations one scope at a time.
- `SignatureTemplate` stores its type target as an expression.
- The string constructor represents an unqualified name as a type identifier.
- Qualified declaration targets preserve the selected declaration ID through specialization.
- Evaluate declaration expressions on fresh copies to keep the original template reusable.
- Parameters and runtime variables share a UID namespace within each scope.
- A bound parameter supplies a typed compile-time value.
- A runtime variable declaration supplies a signature without a compile-time value.
- Bind earlier parameters before evaluating dependent defaults, bounds and members.
- A missing optional default does not make a declaration nonconstant.
- Supplied parameters, bounds and defaults must evaluate to compile-time values.
- Array bounds must be integers from zero through `INT_MAX`.
- A failed parameter prevents the enclosing lookup.
- A failed type lookup prevents evaluation of dependent bounds and defaults.
- Resolve an invocation only when all relevant arguments are concrete.
- Partial symbolic cleanup retains invocations that still depend on parameters.
- Symbolic cleanup defaults to partial resolution.
- `requireConcrete` requires every reachable invocation to resolve while allowing runtime variables.
- A failed concrete lookup during symbolic cleanup is an internal failure even in a partial pass.
- Diagnose an invocation failure before replacing it with `UNDEF`.
- Preserve known array dimensions when resolving a type identifier.
- Graph invocation and declaration evaluation must agree on specialization identity.

### Term selection

- `INVOKE` specializes types only.
- Each call keeps template parameters and runtime arguments together until resolution.
- Call builders take optional template parameters last.
- Omitting call template parameters supplies an empty list.
- `Operation::numParams` counts template operands immediately following the target.
- A module expression is a type identifier with no runtime payload.
- Named lookup uses the same host operation for fields, aliases, types and callable names.
- Selection through a type folds a declaration to an identifier without reading data.
- A selected declaration carries no writable reference or validity dependency.
- Selecting a data field requires an instance.
- Receiver `-1` delegates unqualified lookup to the host.
- Receiver `-2` restricts lookup to the global module.
- An explicitly qualified lookup never falls back to another owner.
- Only an absent unqualified name permits fallback to the global module.
- The host diagnoses missing, ambiguous or invalid names once and returns an empty signature.
- Arithmetic propagates a failed named member lookup without a second diagnostic.
- Intrinsic requests for bool and wire explicitly select the global module.
- `CALL` accepts a target expression before template parameters and explicit inputs.
- Free, static and instance calls use the same `CALL` operation.
- Build an instance call with `call(member(object, name), args, params)`.
- An instance method selection must reach a call target through zero or more identity operations.
- A static overload identifier may remain a compile-time root.
- Preserve an instance method's `MEMBER` producer until its call captures the receiver.
- `specializeTerm` selects a term by overload set ID, template values and ordered argument signatures.
- Checked calls carry a concrete term ID and runtime inputs only.
- Selecting a type template preserves its declaration ID without specializing it.
- A bare structure target or signature declaration applies template defaults at use.
- Bare and explicitly empty template uses request the same default specialization.
- An explicit invocation supplies its arguments before defaults fill omitted parameters.
- The host rejects an independent concrete type competing with a defaultable template at registration.
- `TypeSet` separates name lookup through `resolveMember` from specialization by declaration or overload set ID.
- `TypeSet::specializeType` binds arguments to a declaration ID without repeating name lookup.
- Equivalent bindings by name and by declaration ID share a specialization ID.
- An invalid declaration ID or argument list returns an empty signature.
- `INVOKE` specializes a selected template by declaration ID without falling back to name lookup.
- Module functions and static methods take no runtime receiver.
- The receiver type and callable name select the overload set before argument matching.
- Selection through a type permits only static methods.
- Selection through an object permits only instance methods.
- The host filters candidates by selection form before matching arguments.
- The receiver is excluded from the explicit argument signatures passed to `specializeTerm`.
- Concrete overload arguments must match exactly, including ordered bounds.
- Report a missing or ambiguous overload once.
- The selected term ID captures the template parameters.
- Resolution removes template operands and resets `numParams` to zero.
- The registry exposes parameter signatures in runtime argument order.
- `TypeSet::typeSignature(typeId)` returns a `TypeSignature` with data fields in declaration order.
- `TypeSet::termSignature(termId)` returns a `TermSignature` with inputs, outputs and constant-expression eligibility.
- An instance method receives its receiver exactly once as its first runtime argument.
- Bind compatible unconstrained arguments to the selected parameters at their uses.
- Rechecking validates arguments against the selected term ID.
- The registry exposes output signatures in declaration order.
- Specialized term inputs have concrete signatures.
- Specialized term outputs must have concrete signatures.
- Term arguments connect wires or buses and may participate in communication protocols.
- Non-channel arguments and receivers are input values and require no writable storage.
- Only channels may carry outputs through term arguments.
- Channels communicate values through `send` and `recv`.
- Channel communication does not require a writable argument reference.
- Functions return all non-channel outputs through their return values.
- Template parameters are compile-time values outside the runtime access model.
- Only functions return values.
- Processes run indefinitely and return no values.
- Every function result is read-only, including each member of a multiple-output result.
- A zero-input function with outputs can be called in an expression.
- A zero-output term cannot be used as an expression.
- A single output supplies the call's result signature.
- Multiple outputs form one ordered anonymous structure signature.
- A caller returns multiple outputs in an anonymous structure in declaration order.
- A malformed result tuple is an internal failure.
- Folding and evaluation attach checked signatures to tuple members without checking payload types.
- Unpacked outputs share one call producer.

### Conversion and execution

- User-defined conversions require an explicit cast in either direction.
- A conversion involving a user type resolves a constructor of the target type.
- The constructor uses the target specialization's name and template parameters.
- `CAST` accepts a target type expression specialized through `INVOKE`.
- A cast through an alias uses the underlying concrete type's constructors.
- The host recovers constructor bindings from the concrete target type ID.
- Constructor lookup returns the overload set for the concrete target type.
- `TypeSet::resolveMember(typeId, "")` selects the constructor overload set without a field position.
- Only cast checking may request an empty member name on a concrete target type.
- Object and type member expressions reject empty names before registry lookup.
- The host rejects empty names for unqualified (`-1`) and global (`-2`) lookup.
- Casts to type expressions select constructors with `specializeTerm` using only the source signature.
- Named casts use the same constructor selection as casts to type expressions.
- The constructor takes only the source value and returns exactly one value of the target type.
- An identity conversion needs no constructor.
- A same-type cast copies the value without forwarding its location.
- A checked constructor conversion remains a `CAST` with target and term IDs.
- An intrinsic cast retains its resolved target signature.
- Explicit intrinsic casts can convert among numeric, Boolean and wire scalars.
- An intrinsic cast from an aggregate to a scalar wire reads its validity.
- Anonymous tuples cannot be cast intrinsically to or from Boolean or numeric scalars.
- `isValid` reads data validity without selecting a constructor.
- A user-written invalid cast or call produces a compiler error.
- Executing a checked call or cast with an unresolved target is an internal failure.
- Calls and constructors execute by term ID.
- Compile-time and runtime execution use separate caller interfaces.
- Folding a call requires constant inputs, explicit registry eligibility and a constant caller.
- **Pending** Custom operators use ordinary terms with reserved names such as `operator+`.
- **Pending** Custom operators use the same registry and overload selection as other terms.
- **Pending** A structure's custom equality term overrides intrinsic field comparison.

See [templates](types.md), [calls](call-resolution.md), [operand layouts](implementation-details.md) and [registry extensions](../proposals/registry.md).

## Context, encodings and numeric results

### Literal kinds and predicates

- Unconstrained encodings originate in constants.
- Unconstrained `INTEGER`, `REAL`, `BOOL` and `WIRE` use ID −1 without registry lookup.
- Concrete built-ins retain their kind and a nonnegative registry ID.
- Classify built-ins by signature kind independently of their names.
- An unconstrained result can depend on runtime behavior.
- Boolean, wire and numeric operands are implicitly incompatible with one another.
- Mixing unconstrained integers and reals requires an explicit cast.
- Both integer and real literals can bind to a concrete fixed-point type.
- A real literal cannot implicitly bind to an integer even when its value is integral.
- Fixed-point template arguments need not be unconstrained integers.
- A target parameter encoding determines whether a known template argument loses precision.
- Boolean operators and ternary conditions require scalar Booleans.
- Wire gates consume the validity of each data operand.
- Wire NOT on data means `~isValid(x)`.
- Gates and comparisons return an unconstrained result when all inputs are unconstrained.
- A concrete input gives a gate or comparison its registered scalar result type.
- Checked `isTrue` accepts only scalar Boolean and wire inputs.
- Checked `isTrue` uses the same wire result rule as `isValid`.

### Equality, ordering and selection

- Equality and inequality are intrinsic for compatible data operands.
- Numeric equality is exact after binding.
- Equality binds a compatible literal to its concrete peer before comparison.
- Two concrete equality operands must have identical signatures.
- Aggregate equality compares corresponding fields or elements recursively.
- An aggregate payload mismatch cannot hide X, N or U in another member.
- Inequality inverts only a valid Boolean comparison result.
- Ordering compares numeric values without first narrowing a literal to its peer.
- `NEGATIVE` tests the sign of a numeric scalar and returns a Boolean.
- `NEGATION` computes the additive inverse.
- Check both ternary branches even when the condition is constant.
- Only the two branches determine the ternary result encoding.
- Two concrete branches require identical signatures.
- A compatible unconstrained branch adopts the other branch's concrete signature.
- Matching unconstrained branches retain their common kind, as in `flag ? 1 : 2`.
- A ternary propagates an N, U or X condition even when both branches agree.

### Binding and loss

- Bind a separate copy of a constant at each use.
- Materialize a required runtime conversion as a `CAST` on the consuming edge.
- Converting one use leaves the shared producer and other roots unchanged.
- Assignment permits same-radix concrete numeric conversions, including narrowing.
- Changing radix requires an explicit cast.
- Numeric conversion floors to the target grid and wraps in radix complement.
- Check the scaled value for overflow before rounding.
- Warn once per implicit binding when available information establishes precision loss or overflow.
- Apply the same warning policy to data and template arguments.
- Explicit numeric casts suppress precision and overflow warnings.
- Folding and runtime execution must agree on conversion results.

### Numeric representation

- A numeric encoding records width, offset, radix and signedness.
- Width zero means numeric encoding details are unavailable.
- A usable numeric grid requires positive width and radix at least two.
- Grid spacing is `radix^offset`.
- For `N = radix^width`, unsigned digit indices span zero through `N − 1`.
- Signed digit indices span `−floor(N/2)` through `ceil(N/2) − 1`.
- `fixed` and `ufixed` are concrete `REAL` specializations.
- Fixed-point offset defaults to zero and radix defaults to two.
- There is no unconstrained fixed-point kind or built-in floating-point type.
- `accommodates` checks exact same-radix scalar representability independently of family.
- Equal numeric grids can belong to distinct type families.

### Inference and range

- Infer sufficient intermediate encodings bottom-up before considering the destination.
- Preserve information except at conversions and operations with defined loss.
- The leftmost concrete numeric operand selects the initial result family.
- `resolveNumeric` receives the family selector ID and the requested encoding.
- A checked commutative operation retains its selected family through sorting.
- Rechecking keeps an existing sufficient encoding of the required numeric kind.
- **Pending** Preserve mathematical precision through unconstrained intermediates until binding.
- Compute temporary ranges alongside signatures during checking and discard them after the pass.
- A range stores inclusive `int64_t` lower and upper step counts and a shared offset.
- Each endpoint equals its step count multiplied by the radix raised to the offset.
- Unconstrained producer ranges use decimal spacing until a consumer supplies a concrete radix.
- Align branch ranges to the finer offset before combining their bounds.
- A range is unknown if its step counts overflow during alignment.
- Nonfinite literal values have unknown bounds.
- Identity forwards its input range.
- A runtime choice covers both branch ranges and has unknown bounds if either range is unknown.
- Concrete numeric inputs contribute their full encoding range even when their value is known.
- Range information is separate from type identity and implementation precision.
- Mixed arithmetic sizes literals before any conversion to a peer's encoding.
- Interpret a stored real literal by its shortest round-trip decimal for mixed arithmetic.
- An unconstrained real requires a concrete fixed-point peer in mixed arithmetic.
- Integer literals use offset zero.
- Real literals use the fewest fractional digits that exactly represent the decimal in the concrete radix.
- A real choice needs a grid that exactly represents every possible branch in the consumer’s radix.
- Mixed sums and differences use literal endpoints directly.
- Products, quotients and remainders use the smallest positive input width covering each open range on its grid.
- Require a cast if mixed arithmetic cannot infer a sufficient finite encoding.

### Arithmetic

- Concrete addition, subtraction and multiplication require one common radix.
- A fixed-point input makes a sum, difference or product fixed point.
- Mixed signed and unsigned sums, differences and products need a sufficient signed range.
- Size each variadic sum or difference across all operands simultaneously.
- Addition aligns to the finest input spacing and covers both endpoint sums including carry.
- Subtraction subtracts every later operand from the first in order.
- A multi-input difference uses the finest input spacing.
- Subtracting unsigned values can produce a signed result.
- Negation preserves the input spacing and widens the signed result when needed.
- Multiplication sums all input widths without an extra carry digit.
- Multiplication sums all input offsets.
- A product is signed if any factor is signed.
- A single input to addition, subtraction or multiplication retains its type.
- Integer division truncates toward zero.
- A nonzero integer remainder has the dividend's sign.
- Concrete division and remainder require one common radix.
- A fixed-point operand makes a concrete quotient fixed point.
- Fixed-point division floors to the result grid.
- Fixed-point division keeps the finer input spacing.
- Size a quotient over the possible nonzero divisors.
- Integer remainder magnitude is less than the divisor magnitude.
- A known zero divisor is a compiler error.
- Runtime division or remainder by zero reports an error and produces X.

### Fixed-point inverse

- The input encoding alone determines the reciprocal grid.
- A runtime zero input to `INVERSE` reports division by zero and produces X.
- Preserve the input radix and signedness.
- Increase the width by one radix digit.
- For signed binary inputs use output offset `1 − width − offset`.
- For all other fixed-point inputs use output offset `−width − offset`.
- Floor an inexact reciprocal inside `INVERSE` without inserting a cast.
- Every representable nonzero input must yield a nonzero reciprocal.
- **Pending** Rewrites must preserve the reciprocal's rounding point.

### Scalar digit selection

- `digit(value, position)` reads one stored radix digit of a concrete integer or fixed-point scalar.
- Position zero selects the least significant stored digit.
- Signed values expose their radix-complement digits.
- A digit position must be a scalar integer in the range [0, width).
- A known out-of-bounds digit position is a compiler error.
- An out-of-bounds runtime digit position produces X.
- Digit selection returns a read-only unsigned integer of width one and offset zero in the input radix.

### Radix shifts

- The left operand must be a concrete integer or fixed-point scalar.
- A shift preserves the left operand's encoding and discards digits outside its width.
- Widen before shifting to retain high digits.
- A shift count must be a scalar integer.
- Constant and runtime counts both shift by digits of the left operand’s radix.
- Right shifts divide by the radix power and floor to the input grid.
- All other shifts fill with zeros.
- A count at least as large as the width fills the entire result.
- A known negative count is a compiler error.
- A negative runtime count produces X.

See [numeric inference](numeric-inference.md), [binding](contextual-inference.md), [mixed arithmetic](numeric-inference.md#mixed-arithmetic) and [division and remainder](numeric-inference.md#division-and-remainder).

## Writable references

- Call `checkWritable` on each required location after inference and before optimization.
- **Pending** Optimization must never make an invalid source program legal.
- Every transformation must preserve the selected storage wherever a reference is required.
- **Pending** Optimization may expose an incidental reference at a validated value-only use.
- An incidental reference cannot authorize a write.
- A variable identifies its storage.
- Identity forwards its operand's location.
- Indexing, slicing and member selection refine a stored location.
- Selecting from a computed value cannot create storage.
- A function call never forwards an argument’s writable location to its caller.
- Arithmetic, Boolean and wire computations return values without writable locations.
- Casts, ternary selection and synchronization return values without writable locations.
- A folded literal has no writable location.
- Named structure and array constructors discard member references.
- Anonymous constructors infer their layout from concrete field signatures.
- Anonymous constructors collect member references recursively in declaration order.
- An anonymous structure is writable as a whole only when every member is writable.
- Writable members remain addressable when other anonymous members are computed values.
- Normalize unary wire AND, OR and XOR to `isValid(x)`.
- Keep a unary Boolean gate if forwarding its input could change an observable reference.

See [evaluation](evaluation.md), [unpacking](actions.md#unpacking) and [unary cleanup](rewriting.md#sorting-and-regrouping).

## Evaluation and transformation

### Evaluation

- Runtime evaluation returns a value snapshot and any selected location.
- `Operand::get` and `getConst` supply input signatures on temporary values.
- A checked variable read overrides stale simulator metadata with the cached declaration.
- A computed value receives its producer's checked signature.
- Evaluation obtains encodings from values without a separate signature vector.
- A resolved named data member uses its cached position during evaluation.
- Checked structure and array constructors require resolved type operands.
- A complete constant fold preserves the producer's result signature.
- Graph-level `evaluateConstExpr` can follow identity chains to names before checking.
- A computation still requiring type checking in `evaluateConstExpr` is an internal failure.
- An unbound folded scalar stores its kind implicitly like a direct literal.
- A partial fold must remain checkable without borrowing the full result's encoding.

### Canonicalization and matching

- Canonicalization gives equivalent expressions a comparable representation.
- The caller chooses the minimization objective.
- Sorting and permuting inputs require commutativity.
- Use operator properties to decide which transformations are legal.
- Canonical sorting groups constants first for folding.
- Sort variable operands by UID and expression operands by producer index within a commutative operation.
- Flattening and regrouping require associativity.
- Grouping an arbitrary subset requires both associativity and commutativity.
- Equality and inequality commute but remain binary.
- Reflexivity describes the result of a unary operation after implicit input conversion.
- Reference preservation describes forwarding or refining the first input's location.
- Reflexivity and reference preservation are independent operator properties.
- Remove a reflexive wrapper only when forwarding preserves the required encoding and reference semantics.
- Rule cleanup preserves single-input patterns that capture an associative group.
- An elastic replacement root expands its body once per combination of captured group elements.
- Repeated uses of a captured variable select the same element within each copy.
- Preserve ordered operand roles and template boundaries when matching.
- Non-associative matches require the full operand count.
- Repeated pattern variables must agree with their earlier bindings.
- Respect the allowed search direction of each rule.
- An empty position list or a list covering every operand selects the whole operation.
- Replacement positions must be strictly increasing and within the subject's operand list.
- Invalid replacement positions trigger an internal error and leave the graph and roots unchanged.
- A partial replacement preserves unmatched inputs.
- An identity node can keep an operation index stable until cleanup.
- Duplicate elimination preserves checked result identity.
- Skip duplicate elimination for unresolved identifiers and anonymous structure constants.
- Read the surviving producer's signature after remapping a duplicate.

### Rewrite safety

- A local rewrite preserves the mathematical result throughout its defined domain.
- A rewrite may eliminate a possible division by zero as a side effect.
- Preserve synchronization during both data arrival and return to spacer.
- Keep a validity dependency when simplification removes a required payload dependency.
- Only analysis of the wider program can justify a synchronization change.
- A rewrite may remove glitches and must never introduce one.
- Validity expansion may mask X only if it preserves synchronization in both phases.
- A rewrite must preserve observable rounding, conversion and overload selection.
- Host floating-point rounding does not restrict symbolic associativity.
- **Pending** Solve real regrouping errors with arbitrary precision.
- Default minimization must preserve unconstrained runtime signatures.
- Optional checked replacement verifies every affected downstream operation.
- A changed concrete numeric scalar must fit its old encoding within the same family.
- Checked replacement requires exact signature identity for all other results.
- Failed replacement verification reports an internal failure.
- Keep the edited graph available for inspection after verification fails.

### Synchronization

- `sync(a, b)` is a first-class operation with two ordered operands.
- `sync(a, b)` preserves the payload and signature of `a`.
- `sync(a, b)` forwards the numeric range of `a`.
- The second operand converts implicitly to a wire through validity.
- `isValid(sync(a, b)) = isValid(a) & wireOf(b)` uses physical wire AND.
- A valid false second operand supplies V unless explicitly converted with `isTrue`.
- Synchronization needs no previous phase, even when nested.
- Inversion cannot distribute over both inputs of `sync`.
- **Pending** A preceding guard gates the assignment source as `x := sync(y, g)`.
- **Pending** A Boolean guard gates the source through `sync(y, isTrue(p))`.
- Synchronization leaves the assignment destination unchanged.
- A blocked transfer leaves the destination untouched.

### Narrowing and lowering · Pending

- Bottom-up narrowing and top-down precision analysis are separate optional passes.
- Neither pass belongs inside cleanup.
- The full-width checked graph must be correct without either optimization.
- Narrow an intermediate only when every reachable value remains exactly representable.
- Keep the original numeric family when narrowing.
- No affected computation may require additional width or precision after a rewrite.
- Propagate candidate changes through every affected consumer and live root.
- Restore an observed encoding with a lossless cast at the use that needs it.
- At an existing cast, verify equivalence and stop without inserting another cast.
- Retain the original encoding when any use cannot be preserved.
- Top-down analysis combines all consumers' requirements before narrowing a shared implementation.
- Unknown requirements demand the full checked encoding.
- Physical precision requirements leave checked signatures unchanged.
- Graph edits invalidate affected precision analyses.

See [rewriting](rewriting.md), [synchronization](../proposals/synchronization.md) and [numeric lowering](../proposals/numeric-lowering.md).

## Continuous integration

- Seed `main` from `develop`.
- Require the Arithmetic regressions check before merging into `main`.
- Every previously passing test must still pass.
- Keep existing failing tests enabled and report new failures without blocking their introduction.
- Use permanent tracker IDs to create and update GitHub issues from BUGS and TODO on `main`.
