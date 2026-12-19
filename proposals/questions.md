# Architecture review questions

Review one section at a time. The recommendations below are starting
points for discussion. Record accepted answers in [design decisions](../docs/decisions.md)
and keep implementation plans in the linked proposals. The numbers
identify the questions across reviews.

## 1. Writable references and simplification

[Unary cleanup](operator-properties.md) exposes a writable variable in
place of a computed value (R05 in [BUGS](../BUGS)). For a wire gate on
integer 7, even the result changes from V to 7. For a Boolean gate on
true, only the location changes. A payload test misses the second case.

**1.1 Which operations may return a writable location?** Should a
computed result ever expose an input location unless the operation
explicitly promises to preserve it?

**Decided.** Writability is observable. Only operations with explicit
location semantics may produce a reference. Synchronization produces a
value only. See [writable references](../docs/decisions.md#writable-references).

**1.2 Should a single-input wire AND, OR or XOR simplify to `isValid(x)`?**

**Decided.** Yes. Both paths compute `wireOf(x)`, produce
a wire and discard the location. Returning `x` directly can change all
three observations. Keep rewrite patterns that capture operand groups
separate from ordinary expressions.

**1.3 Should a unary Boolean gate survive cleanup when forwarding its
input would introduce a writable location?**

**Decided.** Keep the gate in that case. Folding a complete constant
expression produces a literal with no location, but callers can also
build `booleanAnd(x)` directly on a variable. The transformed graph must
preserve the absence of a reference in that case.

## 2. Rechecking resolved casts and calls

[Resolved operands](../docs/implementation-details.md#casts-before-and-after-checking)
retain IDs after template arguments are discarded. T14 in [BUGS](../BUGS)
shows that a fresh and a rechecked cast can disagree.

**2.1 Should an intrinsic cast revalidate a changed source against the
retained target and reject changes requiring a constructor?**

**Decided.** Incompatible substitution is an internal failure. A
replacement must be compatible with the original input even if the cast
would accept both. Keep the resolved target and conversion mechanism.

**2.2 Should a resolved constructor or ordinary call require compatibility
with its selected term, leaving reselection to the unresolved graph?**

**Decided.** Keep the selected term ID for constructors, free calls
and member calls. An incompatible substitution is an internal failure.
See the [substitution contract](../docs/decisions.md#graph-ownership-and-checking)
and [enforcement plan](registry.md#substitution-compatibility).

## 3. Truthiness

**3.1 Which inputs should checked `isTrue(x)` accept?**

**Decided.** Accept scalar Boolean and wire inputs only. Numeric inputs
require an explicit comparison or conversion. See [guards](guards.md#truthiness).

**3.2 Should truthiness select the output encoding like `isValid(x)`?**

**Decided.** Use unconstrained `WIRE` for an unconstrained input and the
registered scalar wire for a concrete input. This keeps literal handling
consistent with wire operations. Test valid false separately because
its truth wire is neutral while its validity wire is asserted.

## 4. Numeric range information

**4.1 Should possible ranges travel alongside signatures during checking
or come from an independent analysis pass?**

**Decided.** Compute temporary ranges alongside signatures during
bottom-up checking. Keep range information out of signature identity.
See [numeric folding](numeric-folding.md#constants-and-runtime-ranges).

**4.2 When no finite bound can be inferred, should combining a concrete
operand with an unconstrained runtime result require an explicit cast?**

**Decided.** Require an explicit cast if mixed arithmetic needs a
finite encoding and cannot establish a sufficient bound. Unconstrained
values originate in constants. A runtime choice can select among them.
Functions have predefined concrete signatures, so an unbounded runtime
function result is outside the contract.

## 5. Multiple-output terms

**5.1 Should an anonymous tuple use a temporary registry ID or carry
ordered element signatures directly in `Signature`?**

**Decided.** The registry owns the anonymous structure layout. Its ID
supports ordered member queries without granting anonymous values nominal
equality. See [tuples](registry.md#represent-multiple-outputs).

**5.2 Should unpacking use projections from one shared call producer?**

**Decided.** Evaluate multiple roots together so every projection can
reuse one execution of the producer. The exact projection representation
remains open.

**5.3.1 Should `Reference` support recursive aggregate destinations?**

**Decided.** Yes. Preserve each member's reference in declaration order,
including nested anonymous structures.

**5.3.2 Which structure constructors preserve member references?**

**Decided.** Only anonymous structures. Constructing `Point{x, y}` does
not make its first field an alias of `x`.

**5.3.3 Should array construction also preserve references?**

**Decided.** No. Ordinary indexing and slicing of stored arrays still
select writable locations.

**5.3.4 Can a member remain writable when the whole structure is not?**

**Decided.** Yes. In `{x, y + 1}`, only the first member is writable.
See [unpacking](registry.md#references-during-unpacking).

## 6. Synchronization and state

[Guard placement](synchronization.md#guards-on-assignments) is settled.
In `x := sync(y, g)`, the synchronized source has no writable reference.

**6.1 Where should a nested `sync` obtain its previous phase?**

Recommend first testing whether existing destination or aggregate state
supplies the correct phase. Keep observation side-effect free. If a
nested expression has no such owner, compare an explicit simulator-owned
phase with restricting where the operation can appear. Per-operation
storage would need stable identity across graph changes.

The [completion trace](synchronization.md#aggregate-completion) visits
(V, N) once during arrival and again during reset with different outputs.
Any solution must distinguish both visits, including for constant payloads
and nested expressions without a writable destination.
