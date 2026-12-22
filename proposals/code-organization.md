# Making arithmetic easier to change

This is a refactoring proposal. [Decisions](../docs/decisions.md) governs
behavior. Keep the public entry points, diagnostics, evaluation order and
registry contracts intact. Review any API retirement separately.

The hardest code to follow is where one function changes a representation
and the next has to reconstruct its history. Start with local examples
where we can verify the change independently. Move files separately from
changing logic.

Keep binary relations such as `commonType`,
`sameData` and `areSame` free. They compare peers and have distinct
semantics.

## Consolidate repeated checks

The review from `v0.1.0` through `b0fdb23` found both new duplication and
older code moved into new files. For example, both evaluators already
existed in operation.cpp. Measure each change by the behavior a developer
can now update in one place. File moves and shorter tests alone do not
demonstrate that.

### Local cleanup

- **TASK034** Remove abandoned implementations and debug output in comments
  after checking the live path. In [Value::set](../arithmetic/value.cpp),
  distinguish the old type-checking experiment from the active slice logic.
  Keep useful explanations and transfer unresolved issues to the trackers.
- **TASK035** In [type.cpp](../arithmetic/type.cpp), both scalar lookups
  resolve a global declaration and require a concrete scalar of the expected
  kind without a field position. Share that check. Keep the registry's
  failure diagnostic and each missing-registry message. The name selects
  a declaration. Its signature determines its kind.
- **TASK036** In [template.cpp](../arithmetic/template.cpp), share the
  parameter declarations for fixed and ufixed. Both accept width, offset
  and radix in that order, with defaults of zero and two for the last
  two. Keep their names and specialization identities distinct.

### Operand checking

For **TASK037**, collect signatures from original edges after the operations
with special layouts have been handled. Equality and ternary binding may
modify that local vector. General inference still needs remapped values
and ranges. Preserve the order of diagnostics for invalid operands.
Consider a private collection helper only if standalone inference can use
the same contract without collecting unused inputs.

For **TASK038**, follow one parameter from extraction to lookup in
[check.cpp](../arithmetic/check.cpp) and [template.cpp](../arithmetic/template.cpp).
A constant operand can contain an illegal parameter. Check concreteness
and nested term restrictions at the appropriate boundary, preserving
the first diagnostic. Test direct registry-facing helpers independently
of graph checking. Keep declaration checks on a copy of the template.

For **TASK039**, use the existing `bindOperand` overloads to bind a source
to a known target. Compare arrays and named structures before changing
calls. The caller knows whether to identify a field, element or argument
in a diagnostic. Keep standalone `array()` validation for direct callers.
Remove the temporary element vector only if the same checks and error
order survive. Keep anonymous tuple inference and peer binding separate.

## Make call checking readable in one direction

In [check.cpp](../arithmetic/check.cpp), `Operation::resolveCall` selects a
term, moves outputs out of TermSignature and edits the operand vector.
`checkOperands` then reconstructs whether a receiver was captured by
comparing runtime argument counts before and after editing. It reads the
remaining inputs and eligibility from that partly consumed TermSignature.

For example, checking `obj.f<P>(x)` changes the inputs as follows.

| Stage | Operands | Where the checker reads the input type |
| --- | --- | --- |
| Original | member selection, P, x | Original edge for x |
| First resolution | selected term, obj, x | Captured receiver edge for obj, original edge for x |
| Recheck | selected term, obj, x | Both original runtime edges |

The receiver is already known at the insertion site. Keep that fact
through binding. Never infer it from the difference between two lengths.

1. Move the call branch of `checkOperands` into a private `checkCall`
   path. Keep the public checker signature stable. Let this path own
   term metadata for the duration of one check.
2. Separate rechecking a selected ID from fresh lookup. Keep the distinction
   between a freshly folded type target and a checked intrinsic cast.
   Use the existing `termId()`, `argumentOffset()`, `isIntrinsicCast()`
   and `isConstructor()` layout queries.
3. Have fresh selection identify the receiver edge, if any, before changing
   operands. Pass it directly to input binding or bind in the same scope.
   Keep this information temporary. A recheck already has all runtime edges.
4. Validate outputs, bind ordered inputs and expose fold eligibility using
   one registry read. Keep `callOutput` local to expression checking.
   A zero-output term is legal in the registry. The expression checker
   rejects its use here. Consume outputs only after using any metadata
   needed from the selected term.
5. Leave graph insertion to the existing outer checker after validation.
   Preserve original input signatures, remapped values and final cast
   positions. Retain the current failed-check behavior for retries.

Avoid a new public call representation or a second registry interface.
See [call resolution](../docs/call-resolution.md) and
[operand layouts](../docs/implementation-details.md). Verify free, static
and instance calls, constructors, intrinsic casts, failed checks and
rechecks in [call tests](../tests/call.cpp). Count registry reads, verify
receiver position, retained IDs and removed template parameters, and
exercise a folded argument shared with another consumer.

## Group files by the task a developer is doing

Keep existing includes working through the original headers. Add matching
header and implementation pairs only when a responsibility moves intact.
Each row is a separate possible change.

| Developer task | Proposed location | Boundary |
| --- | --- | --- |
| Understand traversal order | traversal.h and traversal.cpp | Move the five iterator structs and their comparisons from algorithm. Keep their current behavior and expose them through algorithm.h. |
| Change pattern matching or replacement | match.h and match.cpp | Move Match, search, replacement construction, expansion and both replace overloads together. Keep Rule and RuleSet with the rule definitions in rewrite. |
| Edit or simplify a graph | algorithm.h and algorithm.cpp | Keep extract, substitution, tidy and minimize as visible top-level algorithms. Let minimize call search and replace. |
| Follow a writable address | reference.h and reference.cpp | Move Slice and Reference together if the new boundary stays simple. Keep ValRef with Value because it stores a complete Value. Include reference.h from value.h. |
| Change a guard query | A labeled section of expression.h and expression.cpp | Group passesGuard, weakestGuard and passesConstraint. Mark weakestGuard as a stub that returns its input. Leave two-snapshot evaluation in evaluate.cpp. |

Start file moves with traversal. Do a move-only diff before considering
deduplication. UpIterator pushes repeated starting roots while
ConstUpIterator filters them with getSeen. Characterize visit order and
multiplicity first. Test shared producers, repeated roots, missing slots
and edits during traversal. Avoid a templated iterator hierarchy just to
share a few lines.

In the same spirit, keep the dependency walks in extract and
substituteInputs local. A reader needs to see precisely when each walk
invalidates cached signatures and which imported operations it skips.

## Reduce repetition without obscuring execution

- In [evaluate.cpp](../arithmetic/evaluate.cpp), runtime and constant
  evaluation repeat most operator branches. Follow the existing
  [evaluation proposal](evaluation.md). Begin with the redundant unary
  returns for constant ADD, SUBTRACT and MULTIPLY. After the empty check,
  the existing accumulator already returns the first value when the loop
  runs zero times. Verify typed unary values and left-to-right order.
- Keep a shared computation only where it owns real behavior, as
  `evaluateTernary` does. Avoid copying a whole vector of ValRef into
  values to share a loop. Keep runtime locations, constant-call eligibility,
  and the two caller interfaces explicit. Check references as well as
  payloads for identity, selection and anonymous structures.
- In [algorithm.h](../arithmetic/algorithm.h), let rewrite.h own the
  single declaration and default argument for `verifyRuleFormat`.
  algorithm.h already includes it. The undefined plural API is
  [A01](../BUGS) and requires its own resolution.
- The free `isConcreteParameter` in template.cpp already forwards to
  `Value::isConcreteParameter`. Document the member as the preferred
  spelling and retain the wrapper for callers. Avoid a second implementation.
- Group declarations in operation.h by layout, properties, checking,
  evaluation and graph edits. Point each group to its implementation
  file. Add the same task map to [architecture](../docs/architecture.md)
  as moves land. Keep descriptive local names such as original, remapped
  and runtimeInput where several index spaces coexist.

## Test organization

For **TASK040**, reuse [test fixtures](../tests/type_fixtures.h) when
registries have the same identity and lookup behavior. Some fixtures
deliberately allocate fresh IDs while others must preserve them. Share
assertions for complete numeric encodings without using production
inference to compute expected results. Use tables for repetitive boundaries
within existing tests and identify each row on failure. Keep graph inputs,
expected expressions and shared-root checks visible in integration tests.

## Deferred reviews

- **TASK041** Empty destructors on Signature, Operand and declaration
  types may suppress implicit moves. Check ownership, exported symbols
  and callers that reuse moved objects before proposing removal. An
  explicitly defaulted destructor is still user-declared.
- **TASK042** Inventory callers of the free `numericScalar` and
  `isConcreteParameter` wrappers and the static and instance forms of
  `Operation::getSignature`. Preserve compatibility until a separate
  review approves a migration. Keep the inference, graph checking and
  root binding contracts distinct.
- **TASK043** Compare operand counts across execution and symbolic paths
  before adding arity metadata. Include unary elastic patterns, empty
  inputs, parameter boundaries and checked call layouts. A shared property
  needs a consistent meaning across its consumers.

## Review order and acceptance

1. Start with TASK026 and TASK034. TASK033 is an independent evaluator cleanup.
2. Review TASK035–039 individually. Keep TASK027–029 as independent file
   moves, with traversal before matching.
3. Follow TASK030–032 for calls, then compare call binding with TASK039.
4. Follow TASK004 and the [evaluation plan](evaluation.md) one family at a time.
5. Review TASK040 separately so test refactoring never obscures a production change.

For every batch, compare the full test results by name against a fresh
baseline. Keep known failures visible. For header moves, compile direct
includes and old include paths, then rebuild from scratch. For graph
changes, check every live root after remapping, shared execution counts,
writable locations and unaffected signatures. Keep changes to behavior,
including existing bugs, in separate reviews.
