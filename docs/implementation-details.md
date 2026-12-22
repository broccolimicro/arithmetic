# Implementation details

Use this guide when inspecting an expression in a debugger or changing
how the checker, evaluator, rewriter or lowering code reads an operation.
It describes the current in-memory representation. The
[type checker guide](type-checker.md) covers inference rules and the
[architecture guide](architecture.md) explains which module owns each step.

## Where identifiers live

| What the operand denotes | Where to read it | What it identifies |
| --- | --- | --- |
| Variable | `operand.index` when `isVar()` | UID in the state and variable signature vector |
| Expression | `operand.index` when `isExpr()` | Producer in the current operation set |
| Resolved type or term | `operand.cnst.signature.id` when `isConst()` | Specialization or overload in the host registry |
| Resolved member label | `operand.cnst.memberIndex` | Position in the receiver's layout |

For a constant, inspect `operand.cnst.type` before interpreting its
fields. A `Value::TYPE` and a `Value::TERM` can have the same spelling
and even the same numeric ID. The signature kind distinguishes their
identities. Ordered array dimensions live in `signature.bounds`.

The registry supplies the built-in kind, registry ID and numeric fields
(`width`, `offset`, `radix`, `isSigned`) together. A width of zero means
encoding details are unavailable. Binding and checked cast targets
retain the signature. Equality and ordering include kind, ID, bounds
and the ordered members of anonymous signatures.
An integer and a fixed-point type can have identical grids. Their kinds
remain `INTEGER` and `REAL` respectively. Read the checked target during
conversion. Stored simulator values may carry stale signatures.
[Operand reads](evaluation.md#input-encodings) use the cached declaration
for checked variables and the producer result for expression inputs.

## Numeric inference and registry lookup

During `checkTypes`, the temporary `ranges` vector uses the same producer
indices as `expressions`. Read [numeric bounds](numeric-inference.md#temporary-numeric-ranges)
with `Range::get` on a remapped operand. A folded producer is now
a literal, while a live expression reads its entry in the vector.
`Range::infer` uses the checked operation after remapping.
An inverted interval represents unknown bounds. `Range::inRadix` converts
a decimal range at its use without modifying the producer. For example,
0.125 is 125 decimal steps at offset −3 or one binary step at offset −3. The vector expires when
checking returns.

`NumericContext` pairs remapped operands with these ranges during graph
inference. Numeric helpers use local signature copies for sizing. They
leave literal payloads, producer signatures and registry IDs untouched.
Signature-only callers omit this context.

Both forms of `Operation::getSignature` share the same inference code. The
static form starts with an unchecked operation. The member form can reuse
the [family selected before sorting](numeric-inference.md#choosing-a-type-family).

The helpers in [numeric.cpp](../arithmetic/numeric.cpp) compute an encoding
without consulting the registry. For example, adding two unsigned eight-bit
inputs produces a nine-bit request with ID `-1`. `Operation::resolveNumeric`
chooses the family, calls the host registry once and checks the returned
encoding when a new specialization is needed. An unchanged concrete
type, an unconstrained calculation, a sufficient checked result or a
failed inference needs no lookup. The checker only stores the final result
on the operation.

## Updating a graph during checking

Keep the original edges for signature lookup. Apply replacements to a
local copy for evaluation. For example, a folded template argument
provides both a numeric signature and the actual value needed for lookup.
After traversal, collect signatures in the requested order and remap
every root. Only erase producers once no surviving consumer needs them.

In [check.cpp](../arithmetic/check.cpp), `checkOperation` handles failed
dependencies and type invocations. For other operations it calls
`curr.checkOperands(operations, original, variables, expressions, types, casts)`.
The copy still has the original operand positions at entry. A call can
then discard its template operands or a cast can acquire a constructor ID.
`Operation::resolveCall` reads template values from the copy and explicit
argument signatures from the original edges. For an instance call it uses
the read-only operation set to find the remapped `MEMBER` producer and
copies the object edge into the first runtime input. A previously selected
term goes directly to output validation.

Local checking can change the copy and record pending casts. Only the
graph checker folds results, records replacements, inserts nodes and
writes the copy back. It calls `curr.cacheInputs` after successful local
resolution and before inserting casts.

Member labels need explicit writeback. Two labels named `data` compare
equal even when their cached positions differ. Comparing operands alone
can miss a refreshed or cleared `memberIndex`.

## Operand cache storage

After checking, `operand.signature(operations)` reads the result from
the [owner](type-checker.md#signature-ownership). For an expression it
follows `index` to `operations.getExpr(index)->signature`. Only a variable
caches its declaration in `Operand::cnst.signature`. A constant owns its
bound signature or derives its literal kind from its payload tag.

During checking, `Operand::getSignature(variables, expressions)` reads
the original edges. The traversal records the result in its temporary
vector and on the remapped operation copy before writing it back. A failed
check writes an empty result so a previous type cannot survive the failure.
The vector lets a parent use the original child's inferred type even when
the remapped input has become a constant. Inserted casts already know
their target and receive it before `pushExpr`.

Check encoding fields individually in tests because signature equality
ignores them.

## Inserting implicit casts

The checker copies the consumer as in `tidy` and `replace`. It reads
signatures from the original edges and binds remapped operands on the
copy. It finishes validation before calling `pushExpr`, which can move
operations in storage. It writes the copy back with `setExpr` at the
same index. Other consumers and roots keep their original edges.

For equality, inequality, ternary branches, typed array elements,
structure fields and call arguments, `bindOperand` records
each runtime conversion while checking the consumer. If a later operand
fails, no cast has been inserted. On a second pass the checked cast
already supplies the concrete signature, so the checker leaves it alone.

A generated cast uses `[TYPE, source]`. The target has a complete
signature and no source spelling. The formatter shows its registry ID
as `t:42`, for example. The evaluator uses the signature directly.

## Casts before and after checking

Consider a source in variable slot 0 and a cast to `Buffer<8>`.

```cpp
Expression expr = cast("Buffer", Expression::varOf(0), {Expression::intOf(8)});
```

Suppose the registry selects type ID 70 and constructor ID 102. The
following notation shows the contents of one `Operation`. The numbers
are illustrative. The formatted expression omits the constructor operand.

| Stage | `func` | `numParams` | `operands` in index order |
| --- | --- | ---: | --- |
| Built | `CAST` | 1 | `[LABEL("Buffer"), INT(8), VAR(0)]` |
| Resolved | `CAST` | 0 | `[TYPE("Buffer", 70), TERM("Buffer", 102), VAR(0)]` |

The [builder](../arithmetic/expression.cpp) places template arguments
immediately after the label. The [checker](../arithmetic/check.cpp)
folds those arguments and uses them to specialize the target.

1. `resolveMember(-1, "Buffer")` finds the template declaration.
2. `specializeType(declaration.id, {8})` selects type 70.
3. `resolveMember(70, "")` returns the overload set for that specialization.
4. `specializeTerm(set, false, {}, {sourceSignature})` selects constructor 102.
5. `termSignature(102)` must list only the source as input and exactly
   one output matching the target, including its bounds.

For `cast(typeExpression, source)`, the target expression can fold to
`TYPE` before the checker reaches the cast. At this point `[TYPE, source]`
has the same layout as an intrinsic cast. An empty operation result
signature tells the checker it still needs to select the conversion.
This also covers a retry after a failed lookup. The concrete type ID
selects the constructor set even when the target was an alias.

The checked operation keeps both IDs because they answer different
questions. Operand 0 tells a consumer which type the cast produces.
Operand 1 tells the [evaluator](../arithmetic/evaluate.cpp) which
constructor to execute. Operand 2 supplies the only runtime argument.
No target instance exists before construction. Rechecking uses the stored
IDs without repeating overload selection.

**Operand count alone is ambiguous before checking.** Both rows above
have three operands. A cast without template parameters can also have
`numParams == 0` before checking. Inspect the first operand's tag to
distinguish an unresolved label from a resolved type. Only then use the
layout to identify the source and any constructor.

| Checked case | Representation |
| --- | --- |
| Intrinsic conversion | `CAST [TYPE, source]` |
| Constructor conversion | `CAST [TYPE, TERM, source]` |
| Identical source and target | `[type, source]` copies the value without a constructor or location |
| Folded conversion | A constant carrying the target signature replaces the cast |

Constructor folding requires a constant source, an eligible term ID and
a supplied constant caller. A runtime-only constructor stays in the graph
even for a literal source.

## Calls and template arguments

Calls and casts use the same parameter boundary. In this table
`P…` means exactly `numParams` template operands and `A…` means the
remaining ordinary arguments.

| Operation | Before resolution | After resolution, before folding |
| --- | --- | --- |
| Free or static `CALL` | `[name or overload, P…, A…]` | `[TERM, A…]` |
| Instance `CALL` | `[MEMBER(receiver, name), P…, A…]` | `[TERM, receiver, A…]` |
| Constructor `CAST` | `[LABEL, P…, source]` or `[typeExpression, source]` | `[TYPE, TERM, source]` |

`Operation::isCall()` recognizes `CALL`. A constructor stays a
CAST. Use `isConstructor()` and `isIntrinsicCast()` to distinguish cast
layouts. Resolution still validates the IDs. For calls and casts,
`argumentOffset()` skips the target and template parameters or constructor
metadata. It points to the receiver for a checked instance call and equals the
operand count for a call with no runtime inputs.

Use `Operation::termId()` to read the selected term ID from a call or
constructor cast. Zero is a valid ID. The accessor returns `-1` without
a diagnostic when no term is resolved. The caller decides whether to
defer lookup or report an error.

An ordinary member call passes its receiver once at runtime. A constructor
uses its target type only during lookup. In all three cases resolution
resets `numParams` to zero. Preserve the count during copying, comparison
and rewriting. For example, `f<1>(2)` and `f(1, 2)` have identical
operand lists before resolution and different parameter counts.

## Checking a change

Read the updated roots after `checkTypes`. Folding can replace a root and
remove its producer. For a surviving cast, inspect the operands directly
because the printed form hides dispatch metadata. Check both runtime
dispatch and constant eligibility. The `CastRegistry` and `TermRegistry`
cases in [tests/call.cpp](../tests/call.cpp) exercise these paths.

```sh
make tests
./test --gtest_filter='CastRegistry.*:TermRegistry.*'
```
