# Making arithmetic easier to change

This is a refactoring proposal. [Decisions](../docs/decisions.md) governs
behavior. Keep the public entry points, diagnostics, evaluation order and
registry contracts intact. Review any API retirement separately.

The hardest code to follow is where one function changes a representation
and the next has to reconstruct its history. Start with local examples
where we can verify the change independently. Move files separately from
changing logic.

## Give small operations a clear owner

| Current code | Proposed home | What belongs there |
| --- | --- | --- |
| `numericScalar(sig)` in [numeric.cpp](../arithmetic/numeric.cpp) | `Signature::isNumericScalar() const` | Combine the existing scalar and numeric predicates. An unconstrained integer qualifies. A numeric array does not. Keep the free function as a forwarding API. |
| `canUnpack(lhs, rhs)` in [state.cpp](../arithmetic/state.cpp) | `Reference::canUnpack(const Value &) const` beside `isWritable` | Check the entire evaluated destination tree against the payload, including slice lengths. Forward declare Value in value.h. Leave the direct-write bypass, diagnostic and accumulation in State. |
| Two interpretations of `match.top` in [replace](../arithmetic/algorithm.cpp) | `Match::coversAll(size_t arity) const` | An empty position list or a list covering the full arity means a whole match. Keep extraction, insertion and invalidation in replace. Test malformed oversized lists before using the inverse predicate in both branches. |
| Repeated initialization in `Value::X`, `U` and `gnd` in [value.cpp](../arithmetic/value.cpp) | One private static Value factory | Initialize state, payload kind and the active scalar union field once. Keep all three named factories. Leave UNDEF and valid values separate. |
| Repeated destination checks in `State::set`, `setUndef`, `setU` and `setX` | Private `State::writableSlot` | Validate a direct reference, grow storage and return the slot or null. Use the pointer immediately. Preserve the slot type for U and X, slice selection and the define flag. Reads must never grow storage. |

Start with **Reference::canUnpack**. It depends only on the reference and
the supplied value. A developer can then find both questions about a
destination together. Is every leaf writable? Does this payload fit those
leaves? Check nested tuples, named structures, a wrong final slice length
and an undefined leaf. In each rejected unpack, verify the first destination
remains untouched. Use [unpack tests](../tests/unpack.cpp) and
[state tests](../tests/state.cpp).

Keep predicates that issue diagnostics visibly different from queries.
For example, `hasValidity` in type.cpp and `hasCastEncoding` in check.cpp
report errors. Rename them locally to `checkValidityOperand` and
`checkCastEncoding`. Keep the pure `Signature::hasNumericEncoding`
available for calculations. Keep binary relations such as `commonType`,
`sameData` and `areSame` free. They compare peers and have distinct
semantics.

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

## Review order and acceptance

1. Move the unpack predicate and pin its failure behavior.
2. Review the small predicates, factories and destination handling independently.
3. Move traversal, then matching, with no algorithm edits.
4. Simplify call checking with before-and-after operand tests.
5. Reduce evaluator duplication one operator family at a time.

For every batch, compare the full test results by name against a fresh
baseline. Keep known failures visible. For header moves, compile direct
includes and old include paths, then rebuild from scratch. For graph
changes, check every live root after remapping, shared execution counts,
writable locations and unaffected signatures. Keep changes to behavior,
including existing bugs, in separate reviews.
