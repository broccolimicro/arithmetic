# Integrating arithmetic into a host application

Start with an [`Expression`](expressions.md) and a [`State`](state.md) if
the host only needs to evaluate a formula. Assign each variable a UID and
store its input value at that index. Add interfaces as the host takes on
more responsibilities.

| Host responsibility | Interface | Where to pass it |
| --- | --- | --- |
| Own an operation graph | `ConstOperationSet`, `OperationSet` | Graph algorithms such as `evaluate`, `tidy`, and `minimize` |
| Resolve types, members and overloads | [`TypeSet`](types.md#provide-a-typeset) | Template evaluation and [graph checking](type-checker.md) |
| Execute selected terms | `Caller`, `CallerConstExpr` | Runtime and constant evaluation |
| Supply printable variable names | `ucs::ConstNetlist` | `Expression::to_string` and `Reference::to_string` |
| Run a custom optimization | `Minimizer` | `minimize` or `minimized` |

## Build and ownership

The [build instructions](../README.md#build-and-test) assume sibling
`arithmetic` and `common` checkouts. With both static libraries built, run
this command from the arithmetic root for any complete example below.

```sh
c++ -std=c++17 -I. -I../common example.cpp -L. -L../common -larithmetic -lcommon -pthread -o example
./example
```

The interface wrappers from `common/interface.h` borrow their implementation
objects. Define a class with the required methods, including the exact
parameter types and `const` qualifiers, and pass a named instance. No base
class is required. Copying a wrapper shares access to the same object.
Keep the implementation alive at a stable address for as long as a wrapper
can use it.

A default wrapper has no implementation. Check `empty()` before dispatching
through an optional wrapper. For example, ordinary arithmetic can run with
an empty `TypeSet`, while signature lookup calls the registry directly.

`Minimizer` is a `std::function`. Captures by value travel with the callable.
Any objects captured by reference must still outlive their use.

## Keep identifiers separate

A host often needs three independent numbering systems.

| Identifier | Scope | How to translate it |
| --- | --- | --- |
| Variable UID | State slots, references, and variable operands | `renumberVars` on expressions and actions, `apply` on states and regions |
| Operation index | One operation set | `appendExpr` returns an index mapping. `tidy` and `minimize` return operand mappings. |
| Type or term ID | A registry and signature kind | Use `resolveMember` and `specializeType` for types. Use `specializeTerm` for all `CALL` targets. Constructor casts use `resolveConstructor` and `specializeTerm` for both named and expression targets. |

For example, moving a variable from UID 0 to UID 4 requires moving its
state slot and updating expressions that read it. A graph import alone
preserves UIDs. Rebuild or translate any stored references and update the
symbol table when changing the layout.

`Mapping<T>` from `common/mapping.h` preserves unmapped entries by default.
A mapping constructed with `identity = false` returns its configured
undefined value for missing keys. In contrast, a nonempty UID vector passed
to `State::apply` drops unlisted source slots. See
[UID mapping](state.md#uid-mapping-and-remote-groups) before sharing a
layout across components.

## Store several results in one graph

A host can keep a `SimpleOperationSet` alongside its own list of output
operands. The example imports two independently built graphs, cleans them
up together, and evaluates both results against one state. This is an
unchecked graph exercise. For typed inputs, [check all roots before
cleanup](rewriting.md#when-to-check-types). With a concrete integer `x`, the checker uses the
[literal ranges](numeric-inference.md#mixed-arithmetic) of 1 and 2.

```cpp
#include <arithmetic/algorithm.h>
#include <arithmetic/expression.h>
#include <cassert>

int main() {
    using namespace arithmetic;
    SimpleOperationSet graph;
    std::vector<Operand> outputs;
    auto import = [&](const Expression &source) {
        auto indices = graph.appendExpr(source);
        Operand root = source.top;
        root.renumberExprs(indices);
        outputs.push_back(root);
    };

    Expression x = Expression::varOf(0);
    import(x + Expression::intOf(1));
    import(x * Expression::intOf(2));

    auto changes = tidy(graph, outputs);
    outputs = changes.map(outputs);
    State inputs(0, Value::intOf(5));
    auto results = evaluate(graph, outputs, inputs);
    assert(results.size() == 2);
    assert(sameData(results[0].val, Value::intOf(6)));
    assert(sameData(results[1].val, Value::intOf(10)));
}
```

The import mapping translates operation indices. The cleanup mapping can
also turn an operation into a literal or variable. Supply every live root
to cleanup, then update every external root from the returned mapping.
[Multi-root evaluation](evaluation.md#evaluate-several-roots-together) returns
results in root order and executes a shared call once. Separate evaluations
compute the call again.

### Adapt existing storage

If the host already stores operations, implement the methods in
[operation_set.h](../arithmetic/operation_set.h). Read-only algorithms
require just the first two methods. A mutable adapter provides all six.

| Method | Contract |
| --- | --- |
| `exprIndex() const` | Return the live operation operands, including indices beyond any gaps. |
| `getExpr(index) const` | Return a pointer to the operation at that index, or `nullptr` if missing. |
| `setExpr(op)` | Store the operation at `op.exprIndex`. |
| `pushExpr(op)` | Allocate a slot, set `op.exprIndex`, and return its `EXPR` operand. |
| `eraseExpr(index)` | Remove that slot while preserving other live indices. |
| `appendExpr(source)` | Copy the source operations, translate their internal edges, and return the old-to-new index mapping. |

The [default implementation](../arithmetic/operation_set.cpp) copies nodes
first and translates their edges in a second pass. That accommodates
references to nodes encountered later in the source. Avoid holding a
`getExpr` pointer across mutations that can move storage. Keep indices
reasonably compact because the evaluator sizes its result vector by index.

## Execute a host function

Use `checkTypes` to select a term before evaluation. The registry and
[caller](../arithmetic/value.h) must agree on the ID. This example uses
one host for both interfaces. Term 17 doubles a value of type 1.

```cpp
#include <arithmetic/algorithm.h>
#include <common/message.h>
#include <cassert>

using namespace arithmetic;

struct Functions {
    int resolveConstructor(int) const {
        error("", "type has no constructors", __FILE__, __LINE__);
        return -1;
    }
    int specializeTerm(int set, bool hasReceiver, std::vector<Value> params,
                       std::vector<Signature> args) {
        if (set == 0 && !hasReceiver && params.empty() &&
            args.size() == 1 && args[0] == Signature(Signature::TYPE, 1)) {
            return 17;
        }
        error("", "no matching overload", __FILE__, __LINE__);
        return -1;
    }

    int resolveTerm(Signature, std::string, std::vector<Value>,
                    std::vector<Signature>) { return -1; }

    std::vector<Signature> termInputs(int id) const {
        assert(id == 17);
        return {{Signature::TYPE, 1}};
    }

    std::vector<Signature> termOutputs(int id) const {
        assert(id == 17);
        return {{Signature::TYPE, 1}};
    }

    Signature resolveNumeric(int, Signature) const { return Signature(Signature::UNKNOWN); }
    Signature resolveType(std::string, std::vector<Value>) { return Signature(Signature::UNKNOWN); }
    Signature specializeType(int, std::vector<Value>) {
        error("", "unknown type template", __FILE__, __LINE__);
        return Signature(Signature::UNKNOWN);
    }
    bool isConstExpr(int) const { return false; }
    int memberCount(int) const { return 0; }
    Member resolveMember(int owner, std::string name) const {
        if (owner == -1 && name == "twice") return {Signature(Signature::OVERLOAD, 0)};
        error("", "unknown member '" + name + "'", __FILE__, __LINE__);
        return {};
    }
    Signature memberType(int, int) const { return Signature(Signature::UNKNOWN); }

    ValRef evaluateCall(int id, std::vector<ValRef> args) {
        assert(id == 17 && args.size() == 1);
        return args[0].val + args[0].val;
    }
};

int main() {
    Functions functions;
    Expression expr = call("twice", {Expression::varOf(0)});
    Signature output = checkTypes(expr, {{Signature::TYPE, 1}}, functions);
    assert(output == Signature(Signature::TYPE, 1));
    State inputs(0, Value::intOf(6));
    ValRef result = evaluate(expr, expr.top, inputs, TypeSet(), functions);
    Value expected = Value::intOf(12);
    expected.signature = output;
    assert(areSame(result.val, expected));
    assert(result.ref.isUndef());
}
```

Read an ordinary argument through `.val`, even if it has a location.
Return the computed `Value` or the selected argument's `.val`. Arithmetic
discards any returned location to guarantee a
[read-only function result](decisions.md#term-selection). For a member call built
with an explicit receiver, the receiver is the first argument. Arguments
are evaluated eagerly, so a host callback can run even when another input
already determines a Boolean result.

Check the entry point before relying on host dispatch.

- Runtime expression and [action evaluators](actions.md#unpacking) accept
  an optional `Caller` after `TypeSet`.
- Constant graph, operation and template evaluators accept a
  `CallerConstExpr` that implements
  `Value evaluateCallConstExpr(int, std::vector<Value>)`. Supply a registry
  with `isConstExpr(id)` returning true for each eligible term. The example
  above opts out of constant execution.
- A `TypeSet` supplies lookup services. A `Caller` executes a function.
  See [Types and templates](types.md#provide-a-typeset) for a registry
  example. Pass the registry to `checkTypes` for automatic
  [member name resolution](evaluation.md#member-selection).

## Display host variable names

Provide the three methods in `common/net.h` to use a host symbol table
during formatting. This example gives UID 0 the name `count`.

```cpp
#include <arithmetic/expression.h>
#include <cassert>

struct Names {
    int netIndex(std::string name) const { return name == "count" ? 0 : -1; }
    std::string netAt(int uid) const { return uid == 0 ? "count" : "?"; }
    int netCount() const { return 1; }
};

int main() {
    using namespace arithmetic;
    Names names;
    Expression count = Expression::varOf(0);
    assert(count.to_string(false, names) == "count");
    assert(Reference(0).to_string(names) == "count");
}
```

Formatting uses `netAt` to look up the name. It leaves the variable operand
and the state layout unchanged.

## Add a custom minimizer

A [`Minimizer`](../arithmetic/operation_set.h) receives a mutable view and
the roots after cleanup. It returns a mapping for the changes it made.
This example instruments the callback without modifying the graph.

```cpp
#include <arithmetic/algorithm.h>
#include <arithmetic/expression.h>
#include <cassert>

int main() {
    using namespace arithmetic;
    int visits = 0;
    Minimizer observe = [&](OperationSet ops, std::vector<Operand> roots) {
        ++visits;
        for (const Operand &root : roots) {
            if (root.isExpr()) {
                assert(ops.getExpr(root.index) != nullptr);
            }
        }
        return Mapping<Operand>(Operand::undef(), true);
    };

    Expression x = Expression::varOf(0);
    Expression expr = x * Expression::intOf(1);
    expr.minimize(RuleSet(), observe);
    assert(visits > 0);
    assert(areSame(expr, x));
}
```

For a transforming callback, update internal edges and return mappings for
changed operands. Preserve an identity fallback for unaffected operands.
Changing the callback's local roots vector alone cannot update the caller.
The [rewrite loop](rewriting.md#built-in-rules-and-the-minimization-loop)
runs the callback after initial cleanup and after each replacement. If
the next search finds no rule, the loop ends even if the callback changed
the graph.
