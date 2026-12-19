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

Recommend scalar Boolean and wire inputs. Require a Boolean conversion
for integers and fixed point. Reject arrays, structures and terms.
This supports predicates and existing guard wires without making
numeric nonzero tests implicit. The stricter alternative accepts only
Boolean inputs and uses a wire directly as a guard. See [guards](guards.md).

**3.2 Should truthiness select the output encoding like `isValid(x)`?**

Recommend unconstrained `WIRE` for an unconstrained input and the
registered scalar wire for a concrete input. This keeps literal handling
consistent with wire operations. Test valid false separately because
its truth wire is neutral while its validity wire is asserted.

## 4. Numeric range information

**4.1 Should possible ranges travel alongside signatures during checking
or come from an independent analysis pass?**

Recommend temporary per-producer ranges in the checker initially. For
`x + (flag ? 1000 : 2000)`, both endpoints are available when checking
the sum. Recording them separately keeps range facts out of nominal
identity. An independent analysis becomes useful if additional passes
need the same facts. See [numeric folding](numeric-folding.md).

**4.2 When no finite bound can be inferred, should combining a concrete
operand with an unconstrained runtime result require an explicit cast?**

Recommend requiring a cast at the first use that needs a finite encoding.
This avoids guessing a width or silently truncating the open input.
An entirely unconstrained computation can remain mathematical until
a use requires an encoding. Decide whether a host may defer that
diagnostic until lowering.

## 5. Multiple-output terms

**5.1 Should an anonymous tuple use a temporary registry ID or carry
ordered element signatures directly in `Signature`?**

Recommend a registry-owned layout identified by a temporary ID if the
host can guarantee its lifetime. It keeps ordinary signatures small and
reuses member queries. The ID would identify a layout without granting
anonymous values nominal equality. Inline signatures avoid that lifetime
dependency but add storage and recursive copying. See [tuples](registry.md#represent-multiple-outputs).

**5.2 Should unpacking use projections from one shared call producer?**

Recommend yes, with one evaluation of all requested projections together.
Separate calls to `evaluate` have separate temporary vectors and could
execute the same circuit twice. Verify execution count as well as output
order, bounds and destination compatibility.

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
