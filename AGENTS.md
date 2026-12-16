# Working on arithmetic

This is Bok's data-level expression library for CHP, Flow, and GC. HSE and
PRS are wire-level languages using the sibling Boolean library. In a Bok
checkout, also consult `../../AGENTS.md` for project conventions.

After each change, suggest a very short Git commit message. The maintainer reviews and commits the changes.

## Start with the relevant contract

- [Design concepts](docs/concepts.md) records the intended semantics and
  their physical motivation. [Architecture](docs/architecture.md) maps
  the modules. [Documentation index](docs/README.md) links the task guides.
- Keep [SEMANTICS](SEMANTICS) current with observable changes since
  `develop`, including migration examples for incompatible changes.
- [BUGS](BUGS) tracks observed discrepancies and open investigations.
  [TODO](TODO) describes planned work. Recheck the current code and callers
  before assuming an entry is still open. Keep design decisions, observed
  behavior, and proposals distinct when updating docs.
- For a simulation question, trace `enabled()` and `fire()` in
  `../chp/chp/simulator.cpp` and compare `../hse/hse/simulator.cpp`.
  HSE is a useful physical reference with different assumptions about
  state insertion. Check `../boolean/boolean/cube.cpp` and `cover.cpp`
  for the actual Boolean operations.

## Semantic invariants

- A scalar's data and validity are independent. Valid zero and false carry
  data. N is the spacer. U means uncertainty about a legal value or the
  timing of its arrival. X means instability, an illegal encoding, or a
  conflict. UNDEF is outside the lattice and marks missing information
  such as an unassigned slot. Neither U nor UNDEF is a physical drive.
- Order values by inclusion of possibilities. U is top, X bottom, and
  each concrete value including N is a singleton. A wire has two concrete
  levels, N and V. Data may span several wires. Aggregates retain each
  component's state. The simulator advances aggregate Muller C-element
  completion. Arithmetic should use the previous completion state.
- On wire values and expressions, `&` and `|` model physical gates.
  Compare with `cube::sv_and` and `sv_or`. For constraints use `intersect`
  and `unionOf`, corresponding to `sv_intersect` and `sv_union`.
  `State` operators combine constraints. Action operators compose parallel
  writes and choices. Do not transfer identities between these domains.
- Assume strong indication for encoded data arrival. Early output is an
  open design choice. Multiplication by zero still waits for its input.
  Wire gates are exempt. Controlling inputs can mask instability, but
  the Boolean helpers disagree in some X cases. See W01 and `../boolean/BUGS`.
- Each operation belongs to an isochronic region. One net can have many
  regional UIDs. The global state describes the eventual net value.
  A stable change updates the local end and leaves changing remote ends
  at U until a guard in that region establishes their values.
  `arithmetic::Region` instead represents alternative states.
- A normal transfer needs preceding guards and opposite source/destination
  validity phases. Directly replacing different valid payloads risks a
  glitch in the single-spacer model. Losing enablement before firing a
  nonvacuous assignment causes instability. Vacuous writes cannot create
  instability. Competing incompatible writes interfere across net ends.
  A stable drive can recover X. A guard cannot.
- CHP precedes state variable insertion. A guard may stand for a future
  stored transition. In HSE, the guard is part of a transistor stack.
  A transient assertion alone commits no observation. How much knowledge
  an OR guard should establish remains open. Deterministic choices require
  mutual exclusion. Nondeterministic choices permit arbitration.

## Working with the graph

Keep [implementation details](docs/implementation-details.md) current when
changing operand layouts, ID storage or resolution boundaries.

- `Expression::top` may be a literal or variable with no stored operations.
  Keep the graph acyclic. Distinguish variable UIDs, operation indices and
  registry IDs. Translate imported edges and roots, preserve every live
  root during cleanup, and apply the returned operand mapping afterward.
- `evaluate` returns a `ValRef`. Check both the payload and the reference
  for writable expressions. Preserve nested selections. Run `checkTypes` with the
  registry to resolve member labels before evaluation. `TypeSet` and other interface wrappers borrow
  the host object. See [Integration](docs/integration.md).
- `Parallel` reads one snapshot and accumulates writes. `Choice` returns
  all alternatives. Guard checks, selection, and applying writes are
  separate. Structural predicates alone cannot decide dynamic vacuity.

## Type system

Read [Identity and resolution](docs/types.md#identity-and-resolution)
before changing comparisons, folding or type checking. These are agreed
semantics. Implementation is incomplete. See [TODO](TODO) section 4.

- Data types describe memory and buses. A term denotes a circuit that
  implements a function. Validity yields one scalar wire for data and
  is undefined for terms. Compare resolved identities by kind and
  registry ID and ordered bounds. Aliases share IDs.
  Specializations and overloads have distinct IDs. Use argument types
  to resolve overloads.
- Comparing or ordering unresolved types or terms is an internal
  compiler failure, even for identical names. Skip duplicate elimination
  for operations containing unresolved identities until resolution.
- [Signature](arithmetic/signature.h) lives in `Value::signature` for
  compile-time identity and binding. `areSame` and `order` distinguish
  signatures recursively. Runtime signatures may be stale. Use `sameData`
  and `orderData` for simulation. Never add runtime type checking.
- Named structures require matching type IDs for compile-time equality.
  An empty name and signature identify an anonymous structure. Prefer named
  structures. Anonymous structures always compare unequal, share one sort
  position and are excluded from duplicate elimination.
- Compare member labels by name. Resolve the receiver's type first.
  Use `arithmetic::resolveMember(receiver, label, types)` to cache
  `label.memberIndex`. Missing members are user-facing errors. The nested reference
  test in tests/expression.cpp supplies a resolved index. The MemberResolution
  tests in tests/type.cpp cover automatic lookup and nested writes.
- Existing template specialization uses `substitute` and `tidy`. The
  [checker](docs/type-checker.md#inline-folding-during-traversal)
  folds supported operations during its UpIterator walk. Pass all live
  roots together and use the updated roots. After substitution the same
  walk folds constant arithmetic and resolves concrete invocations.
  Use partial tidy for deferred templates. Never require alternating passes.
  Unchecked folding can erase errors or truncate constants (BUGS T01–T02).
  Resolve only
  concrete invocations. The `requireConcrete` flag on
  `tidy` defaults to false. Keep deferred invocations during partial
  passes. For unresolved dependencies on the final pass or a failed
  concrete lookup on any pass, report an internal diagnostic with the
  invocation and its arguments before replacing it with `UNDEF`.

### Signature inference

The graph checker is live. See [operation coverage](docs/type-checker.md#operation-coverage)
before assuming a [typing helper](arithmetic/type.cpp) is reachable.
Member selection is checked during traversal. `bindConstant` checks
numeric compatibility and returns the exact target signature. Its value
overload converts a caller-owned copy using convertNumeric. Floor to the
encoding grid and wrap using radix complement after checking for loss. Typed
arrays bind each remapped operand independently. Equality and inequality
validate through the signature helpers and store the concrete operand
signature on the local literal copy. The result has Boolean type.
Follow the expression builder names and add cases to [type tests](tests/type.cpp).

- Pass the variable signature vector directly to the full checker and
  index by UID. Keep variable lookup out of `TypeSet`.
- Read the [contextual inference proposal](docs/contextual-inference.md)
  and [checker guide](docs/type-checker.md) before extending traversal.
  Both `checkTypes` overloads mutate the graph and return only root
  signatures. The sublanguage owns expected types. Use `checkRoot` on each
  destination’s copy of the inferred root. Preserve original edges for signature lookup and
  read remapped values for evaluation and registry queries. Keep
  intermediate types temporary. Save executable identities in the graph.
- Handle metadata in `checkOperation` before generic signature dispatch.
  For MEMBER, write back the resolved label explicitly. Label equality
  ignores its index, so an operand comparison can miss that update.
  Test rechecking a folded root without a registry and record registry arguments,
  since comparing IDs alone can miss a conversion error (T02).
- `cast(target, source, types)` checks explicit signature conversions only.
  Use the stricter binding rules to authorize implicit conversions.
- Explicit conversions involving user types resolve an overloaded member
  constructor on the target type, including conversions to or from built-ins.
  The constructor shares the receiver type's name and template parameters.
  Use the receiver's concrete arguments for lookup.
  Keep CAST with the target and selected term ID. Dispatch through the caller
  with only the source. Require one output matching the target exactly.
  Never insert implicit user-defined conversions.
- [Per-use conversions](docs/contextual-inference.md#explicit-conversions-at-each-use)
  use CAST for both user casts and permitted implicit runtime conversions.
  Equality, inequality, ternary branches and typed arrays stage casts until the
  consumer passes. Follow tidy and replace when adding operations. Copy
  the consumer, finish reading original edges before pushExpr, then
  write the updated copy back with setExpr.
  Keep mathematical precision through unconstrained runtime computations.
  Convert at the consumer and preserve shared producers. Explicit casts
  share the call builder and numParams. Resolved constructor operands
  are [type, term, source]. Intrinsic casts retain [type, source].
  Explicit numeric casts use convertNumeric on the checked target
  signature without precision or overflow warnings. Keep those
  diagnostics in implicit binding. Use signature kind and encoding for
  checked intrinsic casts. Never infer numeric behavior from spelling.
- When implementing contextual binding, duplicate evaluated constants for
  distinct target signatures. Keep differently typed copies distinct
  during cleanup. Preserve any unconstrained root. Never duplicate runtime
  calls to bind constants. See [TODO](TODO) section 4.2 for implementation.
- Follow [contextual numeric typing](docs/types.md#contextual-numeric-literals).
  Follow the [encoding rules](docs/contextual-inference.md#encoding-and-constancy).
  Reject mixed unconstrained INTEGER and REAL
  without explicit casts before folding. Exact payload comparison remains
  useful for compatible concrete operands. Unlimited precision is deferred.
- `fixed` and `ufixed` are concrete REAL specializations. Do not add a
  FIXED unconstrained kind. Keep width, offset (default 0) and radix
  (default 2). Spacing is `radix^offset`. Account for signedness when
  checking range. Signed encodings use radix complement. Check before
  rounding and issue one combined warning when the known value and
  encoding establish both precision loss and overflow. Floating point is not built in.
- Unconstrained means the encoding is open. A runtime Boolean condition
  can select two INTEGER, REAL, BOOL or WIRE branches and preserve their
  common kind. Never infer constancy from `isUnconstrained()` or duplicate
  runtime behavior to bind a use. TERNARY checks both branches even for
  a constant condition. Both evaluators propagate N, U or X from the
  condition through every result element, even for identical branches.
- Check `Signature::empty()` before comparison. Comparing an empty
  signature reports an internal failure. Equality includes kind, ID and
  ordered bounds. `ident` preserves all three, including for terms.
- Wire NOT, AND, OR and XOR operate on each data operand's validity.
  Mixed types and shapes are legal. Validity and wire gates yield
  unconstrained `WIRE` for all-constant inputs. Any concrete operand
  yields registered scalar `wire` without binding the other operands.
  [Boolean operators](docs/types.md#infer-boolean-operator-results)
  require scalar `bool` inputs and return scalar `bool`. Built-in signatures
  retain `INTEGER`, `REAL`, `BOOL` or `WIRE` for both unconstrained
  (ID −1) and concrete (ID ≥ 0) types. Use `isConcrete()` for registered
  data. Only call `scalarLiteral` on constants.
  The evaluator still calls `boolOf`, so check
  types before folding can hide invalid operands. Truthiness is separate.
- Report incompatible source operands as compiler errors. Unresolved
  signatures, missing required registries and zero-input gates indicate
  internal failures. Return an empty signature after either diagnostic.
- [Array construction](docs/types.md#construct-a-homogeneous-array)
  requires an explicit element type and homogeneous payloads. Operand
  zero of `TYPED_ARRAY` supplies the type and contributes no data or
  length. Use the original edges for signatures and bind only copies in
  the remapped operation. Deprecated `Operation::ARRAY` groups raw values in Flow.
- Bounds are outermost first. Indexing removes one dimension. Check
  folded indices and defer variable bounds to evaluation. Use the kind
  returned by `TypeSet::resolveType`. Signed and unsigned integers
  use `INTEGER`. Both fixed-point variants use `REAL`.
  Keep the original registry ID for equality. Only `INTEGER` qualifies
  as an index. Integer literals require no registry. Three-input `INDEX`
  takes a receiver, integer start and constant integer length. A variable
  start is legal. Slices preserve rank and allow zero length at the end.
  Preserve zero-length dimensions through inference. The synchronization
  wire fallback belongs to physical lowering. Scalar bit selection
  typing remains pending.

### Where to resume operator checking

- Ordering compares numeric scalars directly across same-radix concrete
  families. Keep operands unbound so `uint<8> x < 1000` preserves 1000.
  Both evaluators share mixed payload comparison in value.cpp.
  Concrete negation uses `TypeSet::resolveNumeric` to widen by one
  signed digit. Signed odd-radix inputs retain their original ID.
  Check encoding fields explicitly since signature equality ignores them.
  Concrete ADD and SUBTRACT size all inputs of one operation simultaneously using
  sparse radix powers in type.cpp. Resolve once in the first family.
  MULTIPLY sums widths and offsets with no extra carry digit. Check
  offset limits after cancellation. All three use numericInputs.
  Mixing concrete and unconstrained operands still needs range inference.
- `checkRoot` currently preserves exact concrete matches and binds
  compatible unconstrained results. Conversion between distinct concrete
  numeric types at assignment is planned. Allow narrowing there, warn
  on established loss and keep user conversions explicit. Preserve
  strict overload matching.

### Planned numeric inference

- Read [numeric inference](docs/numeric-inference.md) before extending
  concrete arithmetic. Infer sufficient range and resolution bottom-up.
  Use literal values before binding. Keep range facts separate from
  type identity. How to store runtime ranges remains open. Backward
  width reduction belongs to later lowering. Preserve the carry in
  `(a + b) / 2` even when the destination has the same width as `a`.
- Preserve the leftmost concrete operand's family during resolution
  and rewrites. Identical encodings may have distinct IDs. Unsigned
  subtraction may produce signed data. Require explicit radix changes.
- Shifts preserve the left encoding even for known counts. Widen before
  shifting to retain high bits. For [fixed-point inverse](docs/numeric-inference.md#fixed-point-inverse),
  widen by one digit. Use offset `1-w-o` for signed binary and `-w-o`
  otherwise, where `w` and `o` are the input width and offset. Floor
  to the output grid. Keep nonzero reciprocals nonzero. Test both
  signed binary endpoints and decimal inputs. The extra binary offset
  adjustment would incorrectly round `inverse(499)` to zero for
  `fixed<3,0,10>`.
- The [planned registry queries](docs/typeset-proposal.md#planned-registry-queries)
  are absent from the current interface. Use `memberCount(typeId)` with `memberType`
  for positional construction and `termInputs(termId)` for conversions
  after overload selection. Match execution order, including a member
  receiver once. A constructor receives only the source. Defer tuples.

### Review checkpoints

- Check both graph INVOKE and declaration evaluation in template.cpp.
  Passing graph tests alone does not verify parameters, defaults or bounds.
- Equality, inequality, ternary branches, typed arrays and `checkRoot`
  share `bindOperand` in algorithm.cpp. Test a shared producer with two
  destination encodings and a bare root. Recheck after cleanup and verify
  that a runtime call executes once per graph evaluation.
- For registry integration tests use stable specialization IDs. The
  ArithmeticType fixture records type lookups with fresh IDs. Its
  TermRegistry subclass supplies stable term IDs for concrete overloads.

### TypeSet and call resolution

Read the [TypeSet proposal](docs/typeset-proposal.md) before changing
the registry or typing operators. See [type.h](arithmetic/type.h) for
the current interface.

- Keep declaration processing in the host. `resolveType` returns a complete
  Signature including numeric encoding or UNKNOWN on failure. Preserve it
  in `Value::typeOf(name, signature)` and across variable/member/term results.
  Reserve TYPE for other registered data types. Ask for concrete IDs, member
  positions and signatures. Avoid fetching full Type or Term definitions
  into arithmetic. Migrate existing declaration consumers before removal.
- Use `TypeSet::resolveTerm` for function calls. Implement
  operator typing intrinsically in arithmetic for now. Once encoding
  types exist, custom operators can use ordinary terms with reserved
  names such as `operator+`.
- CALL and MEMBER_CALL own their template operands. Operation::numParams
  counts them after the target. INVOKE and SignatureTemplate resolve
  types only. The first runtime argument of either member builder is
  the receiver. Split it out for lookup and retain it once for execution.
- The host validates inputs in resolveTerm and returns only an ID.
  Query ordered outputs separately by ID. Drop template operands and
  reset the count on success. Graph checking resolves single-output calls
  and reuses selected IDs. Both callers receive a term ID and runtime
  arguments, including the receiver once. An unresolved call is an
  internal failure. Constant declarations check parameters,
  bounds and defaults on copies using checkConstant. InstanceTemplate
  binds scalar literal defaults and checks typed data defaults exactly.
  A scalar type default retains the selected specialization ID. Precheck calls in
  state-dependent declarations. Graph evaluateConstExpr accepts only
  values, identities, resolved calls and resolved constructor casts. Fold computations with checkTypes.
- TypeSet::isConstExpr(id) explicitly permits constant execution for
  a selected specialization. Pass CallerConstExpr last to checkTypes
  for inline call folding. Runtime dispatch needs no registry. Pass the
  registry to isConstant and template isConst when analyzing calls.
- Keep fixed/ufixed template parameters fixed-point. Apply the same
  warning policy to template arguments and data. Defer term-valued template parameters
  until term signatures include argument types.
- Represent multiple outputs as an anonymous tuple in declaration order.
  Evaluate once and unpack by position, checking arity and signatures.
  Tuple storage remains open. Reject zero-output calls in expressions.
  Zero-input calls can return a value.

## Rewriting and planned synchronization

Use the same data-level rewrite contract across languages. Assume
mathematical integers and reals for symbolic reasoning, and check domain
restrictions and finite runtime behavior separately. Canonicalization
supports comparison. The caller chooses the optimization objective.
Preserve synchronization unless analysis of the surrounding program
justifies changing it. Rewrites can remove glitches and must never add
them. Test arrival and return-to-spacer traces as well as valid payloads.

The planned `sync(data, dependency)` is a first-class ordered binary
operator. It preserves the first input's payload and location and
implicitly takes validity of the second. Apply C-element semantics and
the wire identity `~sync(a, b) = sync(~a, ~b)`. The plan folds preceding
guards onto assignment destinations, as in `sync(x, g) := y`. Today's
guard builder examines sources and the action evaluator reads only the
destination reference. Both paths need attention. The assumption that
no extra simulator state is needed still needs testing for mixed phases
and constant reset. See [TODO](TODO) before implementing.

## Verification

Use [Development](docs/development.md) for compiler checks, test filters
and coverage. From this directory the normal sequence is

```sh
make -C ../common
make
make tests
./test
```

Bok's general guidance specifies C++20. The arithmetic Makefile currently
selects C++17. Verify arithmetic with its own build flags. The sibling
Boolean sources use C++20. Google Test defaults to `../../googletest`.

Use a forced rebuild (`make -B tests`) if the archive may be stale.
If blocked, isolate
translation units and run focused checks. Report any archived objects
used and distinguish source checks from a full test run. For semantic
changes, test downstream callers and update the relevant guide and issue
entry as appropriate.
