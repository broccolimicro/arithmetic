# Expressions

An `Expression` describes a computation that can run against different
[states](architecture.md#values-locations-and-state). Build it once with
variable IDs, then supply the values when you evaluate it. This guide uses
the [expression API](../arithmetic/expression.h) and the
[graph algorithms](../arithmetic/algorithm.h).

## Build and reuse an expression

Suppose a buffer has a four-byte header and each record occupies two bytes.
The size depends on the record count, which the caller stores at variable ID 0.

```cpp
#include <arithmetic/algorithm.h>
#include <arithmetic/expression.h>
#include <cassert>

int main() {
    using namespace arithmetic;
    Expression count = Expression::varOf(0);
    Expression bytes = count * Expression::intOf(2) + Expression::intOf(4);

    State small(0, Value::intOf(3));
    State large(0, Value::intOf(10));
    assert(sameData(evaluate(bytes, bytes.top, small).val, Value::intOf(10)));
    assert(sameData(evaluate(bytes, bytes.top, large).val, Value::intOf(24)));

    // Specialize a copy for a fixed record count.
    Expression fixed = bytes;
    fixed.substitute({0}, {Expression::intOf(3)});
    if (checkTypes(fixed, {}).empty()) return 1;
    assert(sameData(evaluateConstExpr(fixed, fixed.top), Value::intOf(10)));
}
```

The arithmetic operators take expressions by value. Building `bytes` leaves
`count` available for other computations. Methods such as `substitute()`,
`renumberVars()`, and `minimize()` change the receiver, so copy it first if
you need both versions.

## Read the graph

An expression owns an indexed collection of operations (`sub`) and an
operand identifying the result (`top`). Here is one layout for `bytes`.

```text
sub[0] = MULTIPLY(VAR(0), CONST(2))
sub[1] = ADD(EXPR(0), CONST(4))
top    = EXPR(1)
```

The two occurrences of index 0 refer to different things. `VAR(0)` reads
the first slot in the input state. `EXPR(0)` reads the result of the
multiplication stored in this graph.

| Operand | Meaning | Example |
| --- | --- | --- |
| `CONST` | Embedded [Value](values.md) | `Expression::intOf(4).top` |
| `VAR` | Variable UID | `Expression::varOf(0).top` |
| `EXPR` | Operation in the current set | `bytes.top` |
| `UNDEF` | Absent operand | `Expression::undef().top` |

A literal and a variable each have a root and zero operations. `size()`
counts stored operations, including any unreachable ones. `clear()` drops
the operations and resets the root to undefined.

Use `exprIndex()` to enumerate occupied indices. Erasing an operation can
leave gaps, so iterating from zero to `size()` can miss entries.
`getExpr(index)` returns a pointer or `nullptr` for a missing index.
For dependency order, use `ConstUpIterator` with the desired roots.
`ConstDownIterator` starts from the results and follows their inputs.

## Choose an operation

Overloaded C++ operators construct symbolic operations. C++ precedence
still applies, so parenthesize comparisons before combining them.

| Intent | Expression syntax |
| --- | --- |
| Arithmetic | `a + b`, `a - b`, `a * b`, `a / b`, `a % b`, `-a`, `inv(a)` |
| Shifts | `a << b`, `a >> b` |
| Comparisons | `a == b`, `a != b`, `a < b`, `a <= b`, `a > b`, `a >= b` |
| Wire logic | `~a`, `a & b`, `a \| b`, `a ^ b` |
| Boolean logic | `!a`, `a && b`, `a \|\| b`, `booleanXor(a, b)` |
| Signal tests | `isValid(a)`, `isTrue(a)` |
| Named calls | `call("f", {a, b})`, `memberCall(a, "f", {b})` |
| Parameterized calls | `call("f", {a, b}, {width})`, `memberCall(a, "f", {b}, {width})` |
| Conversion | `cast("real", a)`, `cast("Buffer", a, {width})` |

Pass runtime arguments first. The optional final template parameter list
defaults to `{}`. Both `memberCall(a, "f", {b}, {width})` and
`memberCall("f", {a, b}, {width})` store `[f, width, a, b]`.
`Operation::numParams` counts only the operands between the target and
the first runtime argument. The receiver occupies that first argument
slot. The formatter prints both forms as `(f<width>(a,b))` when those
names are available. [Graph checking](type-checker.md#graph-resolution) consumes the
parameters when it selects a term. Both evaluators dispatch by ID.

The [operator implementations](../arithmetic/expression.cpp) map division
to `Operation::INTDIV` and remainder to `Operation::INTMOD`. For multiple
inputs, `add({a, b, c})` or `wireAnd({a, b, c})` builds a single operation
over the supplied roots. The single-expression overloads such as `add(a)`
also serve as patterns in rewrite rules.

**Wire logic operates on validity.** A valid Boolean false has an asserted
validity wire. Use `isTrue(a)` to produce a wire representing its truth.
See [wire and Boolean logic](values.md#wire-and-boolean-logic) for the tables.

## Arrays, slices, and members

Use `Expression::arrOf` for an array of concrete values. Use `array` when
elements are expressions. The same distinction applies to
`Expression::structOf` and `construct`.

```cpp
#include <arithmetic/algorithm.h>
#include <arithmetic/expression.h>
#include <cassert>

int main() {
    using namespace arithmetic;
    Expression data = Expression::varOf(0);
    Expression middle = data(Operand::intOf(1), Operand::intOf(2));
    State input(0, Value::arrOf({10, 20, 30, 40}));

    ValRef selected = evaluate(middle, middle.top, input);
    assert(sameData(selected.val, Value::arrOf({20, 30})));
    assert(!selected.ref.isUndef());
    input.set(selected.ref, Value::arrOf({21, 31}));
    assert(sameData(input.get(0), Value::arrOf({10, 21, 31, 40})));
}
```

`data(i)` selects one element or bit. `data(start, length)` selects
`length` elements beginning at `start`. The array checker permits a
variable start and requires a [constant length](types.md#slice-an-array-signature).
The example writes through the reference because the array lives in a variable.
Check the reference before writing when the source might be a computed value.

`member(point, "x")` creates a member selection. Run `checkTypes` with a
registry to resolve the label before [evaluation](evaluation.md#member-selection). To decompose a selection, `popMember()`
returns the member label as an expression and updates the receiver to the
base. On failure it returns an undefined expression and leaves the root
unchanged. See the [member tests](../tests/expression.cpp).

## Construct an array

```cpp
Expression elementType(Value::typeOf("fixed", 42));
Expression empty = arithmetic::array(elementType, {});
Expression pair = arithmetic::array(elementType, {Expression::intOf(1), Expression::intOf(2)});
```

The parser form `arithmetic::array(args)` expects the element type in
`args[0]`. Both forms build `TYPED_ARRAY`. Evaluation excludes the type
from the payload. Run [`checkTypes`](types.md#construct-a-homogeneous-array)
before evaluation to bind literals and verify homogeneity.
`Operation::ARRAY` is deprecated. Using it produces a compile-time warning.
When migrating, supply the element type before the existing payload.
Changing the opcode alone would treat the first payload value as a type.
The original opcode remains available internally as `LEGACY_ARRAY` for
raw grouping in existing graphs.

## Build a template invocation

`invoke(target, params)` builds an `INVOKE` expression. The first operand
is the target, followed by the parameter expressions in declaration order.
An empty parameter list still produces an invocation.

```cpp
#include <arithmetic/expression.h>

int main() {
    using namespace arithmetic;
    Expression width = Expression::varOf(0) + Expression::intOf(1);
    Expression data = invoke(Expression(Value::typeOf("fixed")), {width});
    Expression channel = invoke(Expression(Value::typeOf("chan")), {data});
}
```

The builder imports each expression and preserves its variable dependencies.
For a typed specialization, work on a copy and use
[`checkTypes`](type-checker.md) from `<arithmetic/check.h>`. Here the
replacement is an unbound integer literal, so both addends have the
same unconstrained kind. The checker folds the width to 8, resolves
`fixed<8>` and passes the result to `chan` in the same traversal.

```cpp
Expression instance = channel;
instance.substitute({0}, {Expression::intOf(7)});
Signature result = checkTypes(instance, {}, types);
```

On success, `instance.top` holds the resolved channel type. For a
parameter with a concrete encoding, see [typed bindings](types.md#partial-and-final-resolution).
For symbolic work, `tidy(types)` can resolve ready invocations and leave
others pending. Follow the [cleanup order](rewriting.md#when-to-check-types)
when a later stage needs a typed expression. Function template parameters
belong to the [call](call-resolution.md).

## Compose graphs explicitly

When combining independent expressions, pass the expressions themselves
to the operator or constructor. An `EXPR` operand carries only an index.
Copying a foreign root into an operation can point it at an unrelated node.

For explicit sharing, import a graph once and reuse its translated root.
This example squares a sum with one addition and one multiplication.

```cpp
#include <arithmetic/algorithm.h>
#include <arithmetic/expression.h>
#include <cassert>

int main() {
    using namespace arithmetic;
    Expression x = Expression::varOf(0);
    Expression sum = x + Expression::intOf(1);
    Expression square;
    Operand shared = square.append(sum);
    square.push(Operation::MULTIPLY, {shared, shared});

    assert(square.size() == 2);
    assert(sameData(evaluate(square, square.top, State(0, 3)).val,
                   Value::intOf(16)));
}
```

| API | Effect on storage and root |
| --- | --- |
| `append(expr)` | Copies operations, translates internal references, and returns the translated operand. Leaves `top` unchanged. |
| `push(func, args)` | Reuses a matching operation or inserts one and makes it the root. |
| `pushExpr(op)` | Inserts an operation and returns its operand. Leaves `top` unchanged. |
| `appendExpr(set)` | Copies a whole operation set and returns the mapping from old indices to new ones. |
| `subExpr(set, root)` | Builds a separate expression for the selected result. |

Keep dependencies acyclic and preserve every index still referenced by
a live operation or root. The [storage implementation](../arithmetic/operation_set.cpp)
handles indexing. Callers doing low-level edits are responsible for maintaining
the graph.

## Transform an expression

Choose the operation according to what should change.

| Goal | Method | Effect |
| --- | --- | --- |
| Move an expression to a different variable layout | `renumberVars(mapping)` | Translates UIDs, including a lone variable root. |
| Replace a parameter with a computation | `substitute({0}, {a + b})` | Replaces reads of UID 0 with the supplied expression. |
| Redirect existing references | `substitute(mapping)` | Maps the root and variable or expression inputs using a `Mapping<Operand>`. |
| Transform literals | `substituteConst(pattern)` | Uses unknown placeholders in the pattern for each original constant. |
| Clean up the graph | `tidy()` or `tidy(types)` | Propagates constants, merges duplicates, and removes unreachable operations. |
| Apply rewrite rules | `minimize()` or `minimized()` | Simplifies in place or returns a simplified copy, respectively. |

Use `renumberVars` and `renumberExprs` for type-preserving renumbering. Move
each declaration or producer with its index. Imported operations retain their
[result signatures](type-checker.md#signature-ownership). After `append`,
look up the remapped root in the destination graph. An index changed by
`offsetExpr` requires a matching producer at the new index. A mapping
to the undefined sentinel removes the reference.

Both substitution APIs check each changed input, including a bare root.
If the original has a signature, the replacement must already have the
[same signature](types.md#compare-signatures). Check a replacement expression
before importing it. For a mapping, use the checked variable operand or a
checked producer in the same graph. Bind a literal to the required concrete
type first. Fitting the same numeric range alone does not establish identity.

An unchecked or incompatible replacement for a typed input reports an
internal failure and leaves that input in place. Other edits can still
succeed. Unchecked inputs remain available for symbolic substitution.

For `substitute(from, to)`, every match that passes this check clears
the result signature of the operation that reads the
variable and all downstream consumers, even for a same-type replacement.
Unrelated branches and imported producers retain their signatures.
Recheck all live roots. To select a different overload, start with the
original unresolved expression. Resolution discards template arguments.

For multiple substitutions, supply one replacement for each UID in the same
order. The algorithm visits the original operations once. Newly imported
replacements are not recursively substituted in that pass.

`substitute(mapping)` redirects references to operands already available in
the graph. Changing an input clears the result signature of its consumer
and every downstream operation. Mapping a reference to itself preserves
its cached information. Redirecting the root alone leaves both producers
intact. Recheck all live roots after editing.

`Expression::substitute(mapping)` also maps `top`. With the operation-set
overload, map externally held roots yourself. At the operation level,
`remapOperands(mapping)` updates only the inputs of a single operation.
Its caller manages signatures.

During partial specialization, an invocation may still depend on a
parameter. The [resolution contract](types.md#partial-and-final-resolution)
explains when to defer folding and why duplicate elimination must skip
operations containing unresolved types or terms.

After a transformation, read `top` again. Simplification can replace a whole
graph with a single literal or variable. See the
[rewrite loop](architecture.md#symbolic-transformations) for how the library
updates roots.

## Inspect and compare

- `expr.to_string()` and stream insertion format the expression. Use
  `expr.to_string(true)` for debug output or pass a symbol table as the
  second argument to display variable names.
- `a == b` builds a comparison expression. `areSame(a, b)` returns a C++
  Boolean by comparing operation structure and operands. Algebraically
  equivalent graphs can have different structures.
- `expr.top.isConst()` checks for a literal root. `expr.isConstant()` scans
  the stored graph for variables, undefined operands and unstable literals.
  A graph like `x - x` still contains a variable before simplification.
  Use `expr.isConstant(types)` for calls. Each target must be resolved,
  the registry must approve its ID through `isConstExpr`, and all inputs
  including a receiver must be constant. This query does not execute any
  calls. Execution also requires a
  [constant caller](evaluation.md#calls-and-type-services).

## Build guards from states

`Expression(state)` turns a state into a wire condition. Unknown slots add
no constraint. Neutral slots contribute a negated wire, other wire slots
contribute the variable itself, and data slots contribute a truth-tested
equality. The constructor combines the conditions with wire AND. An empty
set of constraints yields `vdd()`.

`Expression(region)` combines the state conditions with wire OR. An empty
region yields `gnd()`. These constructors let a caller represent a set of
acceptable inputs as a graph that can be evaluated or rewritten.
