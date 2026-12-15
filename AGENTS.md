# Working on arithmetic

This is Bok's data-level expression library for CHP, Flow, and GC. HSE and
PRS are wire-level languages using the sibling Boolean library. In a Bok
checkout, also consult `../../AGENTS.md` for project conventions.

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
  Unchecked folding can erase errors or truncate constants (BUGS T01–T03).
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
overload binds a caller-owned copy without changing the payload. Typed
arrays bind each remapped operand independently. Equality and inequality
validate through the signature helpers and store the concrete operand
signature on the local literal copy. The result has Boolean type.
Follow the expression builder names and add cases to [type tests](tests/type.cpp).

- Pass the variable signature vector directly to the full checker and
  index by UID. Keep variable lookup out of `TypeSet`.
- Read the [contextual inference proposal](docs/contextual-inference.md)
  and [checker guide](docs/type-checker.md) before extending traversal.
  Both `checkTypes` overloads mutate the graph and return only root
  signatures. The sublanguage owns expected types. Its separate root
  helper is planned. Preserve original edges for signature lookup and
  read remapped values for evaluation and registry queries. Keep
  intermediate types temporary. Save executable identities in the graph.
- Handle metadata in `checkOperation` before generic signature dispatch.
  For MEMBER, write back the resolved label explicitly. Label equality
  ignores its index, so an operand comparison can miss that update.
  Test rechecking a folded root without a registry and record registry arguments,
  since comparing IDs alone can miss a conversion error (T02).
- When implementing contextual binding, duplicate evaluated constants for
  distinct target signatures. Keep differently typed copies distinct
  during cleanup. Preserve any unconstrained root. Never duplicate runtime
  calls to bind constants. See [TODO](TODO) section 4.2 for implementation.
- Follow [contextual numeric typing](docs/types.md#contextual-numeric-literals).
  Unlimited precision is deferred. Current checked folding uses int64_t
  and double, promoting mixed arithmetic to real. Numeric equality uses
  exact represented values without a tolerance. Pass mixed operands
  directly to equality to avoid rounding the integer. Do not introduce Boost
  Multiprecision for this step. See TODO 4.6 for precision risks.
  Sharing or duplicating a constant expression must never
  impose the consumer's width on its intermediates. For `fixed<8> x`, the
  `0` in `x == 0` adopts `fixed<8>` while equality returns `bool`.
  `Signature::INTEGER` and `Signature::REAL` are nonempty despite ID -1.
  Check `empty()` for failure and keep compatibility separate from equality.
  Integer literals accept all numeric families. Real literals accept real types
  and both `fixed` and `ufixed`, never explicit integer types. Defer
  literal range and precision checks to physical lowering.
- Use `commonType` for two unconstrained scalar operands that must agree.
  Only `INTEGER` and `REAL` can mix, yielding `REAL`. Infer the operation
  result separately.
- Check `Signature::empty()` before comparison. Comparing an empty
  signature reports an internal failure. Equality includes kind, ID and
  ordered bounds. `ident` preserves all three, including for terms.
- Wire NOT, AND, OR and XOR operate on each data operand's validity.
  Mixed types and shapes are legal. Validity and wire gates yield
  unconstrained `WIRE` for all-constant inputs. Any concrete operand
  yields registered scalar `wire` without binding the other operands.
  [Boolean operators](docs/types.md#infer-boolean-operator-results)
  require scalar `bool` inputs and return scalar `bool`. Reserve `INTEGER`,
  `REAL`, `BOOL` and `WIRE` for unconstrained constants. Only call
  `scalarLiteral` on constants. Resolved data signatures always use
  `TYPE` with a registry ID, including Boolean and wire results.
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
  folded indices and defer variable bounds to evaluation. Use the host's
  `TypeSet::builtinKind(id)` to classify concrete scalar types. Signed and
  unsigned integers return `INTEGER`. Real, fixed and ufixed return `REAL`.
  Keep the original registry ID for equality. Only `INTEGER` qualifies
  as an index. Integer literals require no registry. Three-input `INDEX`
  takes a receiver, integer start and constant integer length. A variable
  start is legal. Slices preserve rank and allow zero length at the end.
  Preserve zero-length dimensions through inference. The synchronization
  wire fallback belongs to physical lowering. Scalar bit selection
  typing remains pending.

### TypeSet and call resolution

Read the [TypeSet proposal](docs/typeset-proposal.md) before changing
the registry or typing operators. The design direction is agreed. The
proposed C++ signatures are illustrative. Check [type.h](arithmetic/type.h)
for the current interface.

- Keep declaration processing in the host. Ask for concrete IDs, member
  positions and signatures. Avoid fetching full Type or Term definitions
  into arithmetic. Migrate existing declaration consumers before removal.
- `TypeSet::checkTypes` was intended for function calls only. Implement
  operator typing intrinsically in arithmetic for now. Once encoding
  types exist, custom operators can use ordinary terms with reserved
  names such as `operator+`.
- Resolve each call in one host query using its name, concrete template
  values and runtime input constraints. Match concrete signatures exactly,
  including array bounds. Parameter types supply context for literals.
  No implicit conversions. Return one concrete term ID and ordered output
  signatures. Preserve the ID through constant and runtime dispatch.
- Today `tidy` and `checkTypes` can fold term invocations before input signatures are
  known, and callers dispatch by name. Revisit both paths during migration.
  Two calls sharing `foo<8>` can select different overloads. Keep the
  selected ID at the call site and defer final resolution until input
  signatures are available.
- Represent multiple outputs as an anonymous tuple in declaration order.
  Evaluate once and unpack by position, checking arity and signatures.
  Tuple storage, zero-output expressions and standalone overloaded term
  references remain open.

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
