# Rewriting expressions

Rewriting changes an [expression graph](expressions.md) before evaluation.
For example, a rule can remove multiplication by one without knowing the
other operand's value. When the goal is to compute a result for specific
inputs, use [evaluation](evaluation.md) instead.

## When to check types

**For typed expressions, run `checkTypes()` before `tidy()` or
`minimize()`.** The checker resolves types, inserts conversions and folds
constant computations in one traversal. Cleanup can then use the
[checked result signatures](type-checker.md#signature-ownership).
Passing a registry to `tidy(types)` enables invocation lookup. It does
not run the checker.

| Context | How to use cleanup |
| --- | --- |
| Typed expression | Check all live roots together. Let the sublanguage validate each use with `checkRoot()` where needed. Simplify, remap every root and recheck after [edits that invalidate signatures](type-checker.md#rechecking-and-invalidation). |
| Unchecked symbolic expression | Use cleanup for structural manipulation, identity removal or [partial invocation resolution](types.md#partial-and-final-resolution). Keep the original graph if you will need to type check it later. |
| Rewrite pattern | Use the rule builder's cleanup path. It preserves pattern structure such as a single operand capturing a group of associative inputs. |

**Unchecked cleanup makes no guarantee that checking afterward will
produce the same values, types or diagnostics.** Two examples show why.

- For a concrete unsigned eight-bit zero compared with the literal
  `256`, checking equality first binds the literal to eight bits, warns
  about overflow and compares zero with zero. Unchecked folding can
  compare zero with 256 directly and replace the expression with false.
- In `y + x`, the leftmost concrete operand selects the
  [numeric family](numeric-inference.md#choosing-a-type-family).
  Sorting by UID before checking can place `x` first. After checking,
  the operation owns the selected family through sorting.

A restriction on folding concrete constants alone cannot protect the
second example. When investigating a cleanup issue, start with a checked
graph and verify the result after cleanup and rechecking. Compare the
payload, signature, diagnostics and synchronization behavior. An issue
that occurs only when simplifying before checking calls for reviewing
the caller's pass order.

## Choose how much to change

| Goal | API | Effect |
| --- | --- | --- |
| Clean up the representation | `expr.tidy()` | Folds constants and simplifies graph structure in place. |
| Apply rules until none match | `expr.minimize(rules)` | Rewrites in place and updates `expr.top`. |
| Keep the original | `expr.minimized(rules)` | Returns a rewritten copy. |
| Inspect possible changes | `search(ops, pins, rules, count)` | Returns matches without modifying the graph. |
| Apply one selected change | `replace(ops, rules, match)` | Edits operations. The caller handles cleanup and root updates. |

An empty `RuleSet` passed to minimization selects the default rules.
Use `tidy()` to skip pattern matching entirely.

```cpp
#include <arithmetic/expression.h>
#include <cassert>

int main() {
    using namespace arithmetic;
    Expression x = Expression::varOf(0);
    Expression original = x * Expression::intOf(1);
    Expression reduced = original.minimized();

    assert(original.top.isExpr());
    assert(areSame(reduced, x));
    assert(reduced.size() == 0);
}
```

Here the final root is a variable. Code holding the original multiplication's
operation index must account for that change.

## What cleanup does

The [graph cleanup pass](../arithmetic/algorithm.cpp) follows dependencies
from the supplied roots. It flattens compatible nested associative operations,
removes redundant operations, shares identical computations, and discards
unreachable operations. Keep the graph acyclic and supply every root that
must survive cleanup.

Duplicate elimination compares operation signatures. When `tidy` redirects
an input or a root, apply the mapping and [read the signature](type-checker.md#signature-ownership)
from the surviving producer. Unchecked duplicates can still merge.

For example, two checked copies of `x + x` for an unsigned eight-bit
`x` share one operation with a nine-bit result. Sorting checked sums and
products preserves their families on recheck, so `x + y` and `y + x`
remain distinct if their original families differ. Rechecking a flattened
sum retains its existing width when it still covers every required value.
See [narrowing a checked expression](../proposals/numeric-lowering.md#narrowing-a-checked-expression)
for when a smaller intermediate is safe and where to preserve the original encoding.

Within a node, [`Operation::tidy`](../arithmetic/operation.cpp) sorts
commutative inputs by operand kind, with constants first. Variables sort
by UID and expression inputs by producer index after remapping. Within
one graph, `p == q` and `q == p` can then share a comparison, while
`p + p + q` and `q + p + q` stay distinct. Independently built graphs may
assign different indices to the same subexpressions, so their operand
order can still differ when compared with `areSame()`.

Structured operations skip constant folding in this pass.
For example, `tidy()` leaves `MEMBER` intact so `checkTypes()` can resolve
the selector against the receiver before reading a constant field.
For other operators, cleanup folds a leading run of constants from left
to right. Folding a later pair independently requires associativity.

When cleanup replaces a whole checked operation with a constant, the
member evaluator restores the operation's signature on that constant.
For example, a checked sum of two unsigned eight-bit constants with
value 8 produces 16 with the registered nine-bit result type.

When a checked operation has a concrete numeric result and any input
still needs evaluation, cleanup keeps the constants separate. For example,
in `ADD(8, 8, x)` with three unsigned eight-bit inputs, the ten-bit
signature belongs to the whole sum. Folding the pair to an untyped
`16` would remove the separate input encodings. The [numeric folding plan](../proposals/numeric-folding.md)
describes the checks needed before enabling that optimization.

Cleanup leaves mixed unconstrained integer and real operands for the
checker. For example, `1 + 2.5` stays intact in a template argument,
while `1.0 + 2.5` folds to `3.5`. The decision uses signatures because
a concrete fixed-point type can hold either payload kind.

Boolean cleanup leaves incompatible constants in place without reporting
a type error. For example, `true && false` folds to `false`, while
`true && 1`, `flag && 1` and `!1` keep the integer for `checkTypes` to
diagnose. An unchecked gate can fold Boolean literals. A constant with
a concrete Boolean signature needs a matching checked gate signature.
Wire gates still operate on the validity of data.

For example, `10 - 3 - x` becomes `7 - x`. A single `SUBTRACT(x, 3, 2)`
keeps all three inputs because it computes `(x - 3) - 2`. An explicitly
nested `x - (3 - 2)` becomes `x - 1`. The two integer constants in
`(x + 2) + 3` can combine into 5. Removing the zero in `x + 0` is a
separate rule in `rewriteSimple()`.

The free functions `tidy` and `minimize` return a `Mapping<Operand>`.
Apply it to **all retained roots**, including any kept outside the graph.
The `Expression` methods take care of their own single root.

### Sorting and regrouping

**Commutativity** permits changing operand order. **Associativity**
permits changing the grouping while retaining that order. For example,
`x == y` and `y == x` test the same condition. Flattening
`(x == y) == flag` into a three-input equality would discard the
intermediate Boolean result and violate the binary operator's arity.

The design treats these permissions independently. Structured operations
also require full coverage of their operand roles. A call pattern cannot
skip an argument or move it across the template parameter boundary.

| Transformation | Required property |
| --- | --- |
| Sort inputs or permute a match | Commutative |
| Flatten nested applications of the same operator | Associative |
| Group a contiguous run of inputs | Associative |
| Group an arbitrary subset | Associative and commutative |

Partial matches require an associative operator and must respect operand
order and coverage. Without associativity, match the full arity, permitting
permutations only for commutative operators. A single-input identity
requires its own justification. Neither property alone implies it.

**Current implementation.** Graph cleanup uses `isAssociative()` to flatten
nested operations. Local cleanup uses `isCommutative()` to sort operands.
Addition, multiplication and the wire and Boolean AND, OR and XOR gates
have both properties. Intrinsic `==` and `!=` are commutative only.
Cleanup can share `x == y` and `y == x` for variables with the same
checked result signature. Matching tries both input orders and requires
exact arity. Nested comparisons stay binary. A literal can move to the
first position without losing the encoding bound at that use.

`REFLEXIVE` describes unary value behavior after input conversion.
Addition, multiplication, Boolean and wire reductions, and identity
have this property. Unary wire gates still need the conversion to
`isValid(x)`. A stored integer 7 produces V.

`PRESERVES_REFERENCE` tells cleanup whether an operation forwards or
refines its first input's location. Identity, indexing (including slices)
and member selection have this property. Cleanup follows selections to
their base and treats host calls as potentially writable.

Current cleanup keeps `add(x)` when `x` is a variable. Removing the
addition would expose storage. In `add(x * y)`, the product already
returns only a value, so cleanup can remove the addition when signatures
agree. Eligible constants still fold.

The [writability contract](decisions.md#writable-references) allows more
simplification once the caller has validated each use. For example,
`y := x * 1` may reduce to `y := x` if the encoding permits it. Reject
`x * 1 := y` before optimization. A reference exposed by rewriting a read
cannot establish that the original expression was writable. Call `checkWritable` on the checked destination before cleanup.

Rule cleanup keeps associative patterns such as `add(x)` and `wireOr(x)`
so that `x` can capture a group. Both modes remove `identity(x)`.

The matcher uses `CombinatoricIterator(n, n)` for non-associative
operators, advancing with `nextPerm()` for commutative ones. Associative
matching uses `PartitionIterator`. All currently associative operators
are also commutative.

The properties describe algebraic permissions. A rewrite must also preserve
[synchronization](concepts.md#what-a-rewrite-must-preserve) and respect
[checked encodings](numeric-inference.md#retaining-a-checked-encoding).
Host floating-point arithmetic can change a sum after regrouping (R04).
The fix is deferred to arbitrary-precision evaluation. Symbolic addition
retains its mathematical associativity.

## Write a directed rule

A [`RuleSet`](../arithmetic/rewrite.h) uses ordinary expression syntax.
Its initializer interprets the outer comparison as the rule direction.

| Rule expression | Search pattern | Replacement |
| --- | --- | --- |
| `left > right` | `left` | `right` |
| `left < right` | `right` | `left` |
| `left == right` | Either side | The opposite side |

Parenthesize each side, especially when the pattern itself contains a
comparison. For example, `(a > b) > isNegative(b + (-a))` uses the inner
comparison as part of the pattern.

The following rule describes a known two-field layout. It extracts the
second argument of a symbolic constructor without evaluating the structure.

```cpp
#include <arithmetic/expression.h>
#include <cassert>

int main() {
    using namespace arithmetic;
    Expression a = Expression::varOf(0);
    Expression b = Expression::varOf(1);
    RuleSet fields{
        member(construct("Bundle", {a, b}), "data") > b
    };

    Expression valid = Expression::varOf(7);
    Expression payload = Expression::varOf(8);
    Expression field = member(construct("Bundle", {valid, payload}), "data");
    field.minimize(fields);
    assert(areSame(field, payload));
}
```

The rule's `b` binds to the subject's `payload` even though their UIDs are
different. The literal labels `"Bundle"` and `"data"` constrain the match.
The rule author supplies the layout. This transformation does not implement
[runtime member name resolution](evaluation.md#member-selection).

### How rules are stored

The rule constructor extracts the two sides and direction before cleaning
up either side. Sorting a comparison within a pattern preserves the
direction of the enclosing rule.

The [initializer](../arithmetic/rewrite.cpp) checks that each rule has a
binary comparison at its root using one of the three supported operators.
It reports and skips malformed entries. If all entries are skipped, the
result is empty, which triggers the defaults in `minimize`.

Both sides share a `SimpleOperationSet` called `sub`. Each `Rule` stores
two root operands and a direction flag. Construction tidies the shared
graph in rule mode and remaps both roots. Rule mode preserves single-input
associative patterns that ordinary cleanup can collapse.

Format checking does not establish equivalence or verify that every
replacement variable has a binding. Use only variables introduced by the
pattern. For a bidirectional rule, check that condition in both directions.

## Find and apply one match

Use a single search and replacement to inspect a transformation or limit
how many times it can run.

```cpp
#include <arithmetic/algorithm.h>
#include <arithmetic/expression.h>
#include <cassert>

int main() {
    using namespace arithmetic;
    Expression a = Expression::varOf(0);
    Expression one = Expression::intOf(1);
    RuleSet identity{(a * one) > a};

    Expression x = Expression::varOf(9);
    Expression subject = x * one;
    subject.tidy();
    auto matches = arithmetic::search(subject, {subject.top}, identity, 1);
    assert(matches.size() == 1);
    assert(matches.front().vars.count(0) == 1);

    arithmetic::replace(subject, identity, matches.front());
    subject.tidy();
    assert(areSame(subject, x));
}
```

`search` starts from stored operations. A graph containing only a literal
or variable root has no candidate operation. The second argument supplies
**pinned operands**. A pinned operation can be the root of a match, but
the matcher rejects a candidate when one of its inputs is pinned. Pins
protect shared results. They do not restrict the initial scan to a subgraph.

The matcher explores candidates depth first. A positive `count` limits the
number of returned matches. Zero requests all matches.

Both direction flags default to true. `fwd` enables the stored left-to-right
direction for every rule. `bwd` enables the reverse direction only for
undirected rules. With both flags false, the search returns no matches.
For example, `search(ops, pins, rules, 1, false, true)` requests one
reverse match and skips all directed rules. A rule written as `a < b`
is stored as `b > a`, so its forward direction matches `b` and produces `a`.

| `Match` field | Meaning |
| --- | --- |
| `expr` | Operation index in the subject where replacement starts |
| `top` | Positions of the matched inputs within that operation |
| `vars` | Pattern variable IDs mapped to captured operations |
| `replace` | Replacement operand in the rule set |

Keep the subject and rule set unchanged between search and replacement.
After an edit, tidy and search again. Matches from the previous graph may
refer to positions or indices that have changed.

### What can match

- **Variables** capture operands or groups of operands. Repeated uses of
  a pattern variable must agree with its earlier binding.
- **Constants** match through `areSame`. An unknown constant in the
  pattern can also match a valid constant. Use a variable to capture
  a value you need to reuse in the replacement.
- **Operations** must match the operator and template parameter count.
  Non-associative operators require equal input counts. The matcher
  starts with the original positions and tries other permutations only
  for commutative operators. Each input binds individually. For
  example, matching `a - b` against `x - y` binds only `a = x, b = y`.
  This also preserves argument order inside nested calls.
- **Associative and commutative operations** allow partitions of the
  inputs. A non-structured root can match a subset. Nested matches and
  structured operations require full coverage. Ordered grouping for an
  associative-only operator remains unimplemented.
- **Single-input associative and commutative patterns** such as `add(a)` and `wireOr(a)`
  can match a group of inputs. The source calls these elastic patterns.
  At the replacement root, a single-input associative and commutative
  operator collects one copy of its body per combination of captured inputs.

For example, the rule `a * add(b) > add(a * b)` transforms
`x * (y + z)` into `x*y + x*z`. The matcher binds `a` to `x` and captures
both `y` and `z` for `b`. Each product uses just one value of `b`.
If two distinct groups occur in the body, their sizes multiply. A repeated
variable uses the same element throughout a copy. Expansion applies at
the replacement root only. Nested elastic operators do not establish
independent groups.

For a partial match, `replace` preserves unmatched inputs. If the new
operation has a different operator, the implementation can first extract
the matched inputs into a separate node. A replacement with a variable
or literal can temporarily leave an identity operation. Cleanup removes
that extra level and updates the root.

For every replacement, `replace` clears the matched operation's result
signature and those of all downstream consumers. New operations start
unchecked. Existing producers reused as inputs retain their signatures.
The matched index stays the same. Recheck all live roots before reading
the new types.

Both replacement overloads validate `Match::top` before editing.
Positions must be in range and strictly increasing. Invalid lists cause
an internal error and leave the graph, signatures and roots unchanged.
For valid lists, `Match::coversAll(arity)` selects the whole operation
when the list is empty or includes every operand.

`extract(ops, index, positions)` groups selected inputs under a new
operation and returns a reference to that group. The original operation
keeps its index. Both operations and every downstream consumer lose
their result signatures. Recheck all live roots before using their types.

Extraction edits the graph. The rewrite engine must separately enforce
the [numeric rewrite rules](../proposals/numeric-lowering.md#narrowing-a-checked-expression).
For example, a flat sum of four unsigned eight-bit inputs needs ten bits.
Grouping three inputs first gives a ten-bit intermediate and an eleven-bit
outer sum. A rewrite that requires this extra bit is ineligible even though
`extract` can build the graph.

### Verify a replacement during development

Start with a checked graph. To check one rule application, pass every live
root, the variable signatures and the registry to the longer overload.

```cpp
replace(ops, rules, match, roots, variables, types);
```

This overload records the matched result and all its downstream results,
applies the rule and reruns `checkTypes`. Use the updated roots afterward.
Folding can remove an intermediate operation, but its inferred signature
still participates in verification. Pass the constant caller as the last
argument when needed.

Each changed concrete scalar numeric result must fit the previous
[encoding](types.md#check-numeric-representability) and stay in the same
family. The registry must return the original ID when asked for the old
encoding in the new family. Other results require exact signature equality.
An incompatible result produces an internal diagnostic at that operation.
The rewritten graph stays in place for inspection.

For example, subtracting two unsigned eight-bit operands needs nine
signed bits. Rewriting `a - b` as `a + (-b)` gives the negation a
nine-bit signed encoding. Addition uses that encoding's full range and
requests ten bits. Verification flags the increase even though the two
expressions compute the same mathematical value.

This check covers result types. The rule author still needs to verify
payload and synchronization behavior. The three-argument `replace` and
the default minimization loop skip this verification.

## Built-in rules and the minimization loop

The [built-in collections](../arithmetic/rewrite.cpp) serve different purposes.

| Collection | Example transformation |
| --- | --- |
| `rewriteCanonical()` | Express `a - b` as `a + (-b)`. |
| `rewriteSimple()` | Remove multiplication by one and simplify Boolean and wire expressions. |
| `rewriteHuman()` | Express `a + (-b)` as `a - b`. |
| `rewriteUndirected()` | Explore both directions of identities such as De Morgan's laws. |

The default is `rewriteCanonical() + rewriteSimple()`. A nonempty custom
set replaces that selection. Use `+` or `+=` to combine collections
explicitly.

1. Tidy the graph and remap its roots.
2. If supplied, run the custom `Minimizer` and apply its mapping.
3. Search for one match. Return the accumulated mapping if none is found.
4. Apply that match and repeat from step 1.

A [`Minimizer`](../arithmetic/operation_set.h) receives a mutable operation
set and the current roots. It returns a mapping from old operands to their
replacements. The callback runs after each cleanup, including the initial
one. A callback change alone does not trigger another iteration.

**Termination depends on the rules.** There is no cycle check or iteration
limit. Combining the canonical and human subtraction rules can recreate
the same two forms indefinitely. Run them in separate phases. For reversible
exploration, use a bounded number of explicit search and replacement steps.
Stopping at the first graph with no match gives no guarantee of minimum
operation count.

## Check a rule against its input domain

See [Symbolic equivalence and synchronization](concepts.md#symbolic-equivalence-and-synchronization)
for the data-level rewrite contract and a synchronized zero example.

The simple rule `a / a → sync(1, a)` agrees with integer division for every nonzero
integer. Cancellation may remove a possible division by zero without
proving that `a` is nonzero. A division that remains in the graph still
reports an error and produces X at runtime for a zero divisor.

The literal 1 is already valid while `a` is neutral. Synchronizing it
with `a` preserves arrival, return to spacer, U and X. Likewise, `0 * a`
and `a + (-a)` become `sync(0, a)`. Subtraction first goes through
`rewriteCanonical()`. These patterns introduce integer literals. They
do not recover a checked result encoding. See the type-dependent work in
[TODO](../TODO) before using these rules on encoded graphs.

Keep `(a * b) / a` intact. With neutral `a` and unstable `b`, the product
is unstable while `sync(b, a)` is neutral. Cancellation can also bypass
fixed-point rounding.

Keep an original copy and evaluate both versions on representative inputs.
Check the result kind, encoding state, and payload where valid. If the
expression is an assignment destination, compare references as well.
The [rewrite tests](../tests/rewrite.cpp) illustrate evaluating both sides
of a rule and matching structure constructors. The payload checks use
deterministic nonzero integers.

## Boolean simplification

A Boolean expression with a predictable payload can still be waiting
for data. For example, `a || !a` produces true only when `a` is valid.
The replacement `cast("bool", isValid(a))` preserves N, U and X.
For `a && !a` and `false && a`, the replacement is
`sync(cast("bool", false), a)`. The corresponding rule for `true || a`
uses true. The cast gives the literal a concrete Boolean signature
before `sync` forwards it. Recheck symbolic casts before evaluation.

`(a && b) || a` still depends on `b`. Similarly, `isTrue(a || b)`
waits for both inputs. Write `isTrue(a) | isTrue(b)` explicitly when
either input may assert the output independently.

### Absorption and factoring

Both `(a && b) || a` and `(a || b) && a` reduce to
`a && cast("bool", isValid(b))`. Boolean AND preserves X when one input
is unstable and the other neutral. Using `sync(a, b)` here would mask X.

Factoring `(a && b) || (a && c)` gives `a && (b || c)`. The dual rule
exchanges AND and OR. When `c` is `!b`, simplifying the complementary
pair gives the same result as absorption. These rules apply to Boolean
gates. See the [synchronization audit](#synchronization-audit) for wire distribution.

Boolean XOR with false preserves the Boolean payload and XOR with true
negates it. Two equal inputs yield synchronized false. Complementary
inputs yield true when valid. Negating both inputs leaves XOR unchanged.

Wire complements use XOR to retain U and X. For example, `a & ~a`
becomes `a ^ a`, and `a | ~a` becomes `~(a ^ a)`.

### Synchronization

Nested gates combine their dependencies using physical wire AND.
For example, `sync(sync(a, b), c)` becomes `sync(a, b & c)`.
Repeated dependencies, explicit validity reads on the second input
and always-asserted gates are redundant. Reading the validity of
`sync(a, b)` gives `a & b`.

Validate destinations before optimization. Both `sync(a, a)` and
`sync(a, vdd)` can reduce to `a` in a read. The original expression
remains illegal as an assignment destination.

### Unconstrained runtime results

Check types before minimizing. For example, let `a` be a registered Boolean
and `x = sync(false, a)`. The value of `x` depends on a runtime signal, yet
its encoding remains open. Replacing `x && x` with `cast("bool", x)` would
select a concrete Boolean. Expanding `isValid(x)` would likewise expose
the concrete gate input and select a registered wire.

The default minimizer skips structural matches inside checked unconstrained
computations. This includes their dependencies because replacing one clears
the consumer's signature before the next search. A rule can still use a
protected result as a whole. Independent branches still simplify, and
`tidy` still runs. Unchecked graphs lack this protection. Direct search,
custom rules and callbacks remain responsible for type preservation.

## Synchronization audit

The rule tests compare both sides of every built-in pattern across
all 64 combinations of N, U, V and X for three variables, using 2 for
the valid integer. The grid includes both arrival and return to spacer.
The grid checks individual states without modeling gate delays. The Boolean
integration tests also check both payloads, nested uses and result types.

| Rule set | Findings |
| --- | --- |
| `rewriteCanonical()` | No state difference in the grid. |
| `rewriteSimple()` | Arithmetic cancellations agree in the integer grid. Wire absorption changes a single-state X to U. The two-state guards agree in the cases below. Fourteen validity expansions safely mask X in the tested traces. |
| `rewriteHuman()` | No state difference in the grid. |
| `rewriteUndirected()` | Single-input patterns agree in the grid. Distribution can change a single-state U to X. The two-state guards agree in the cases below. |

See the shared-input examples below. A matching state grid does
not prove equivalence for other payloads, concrete encodings, aggregate
members, arbitrary group sizes or user-supplied rules.
Zero divisors and nonvalid inputs require separate tests.

### Validity expansion

For neutral a and unstable b, `isValid(a + b)` produces X while
`isValid(a) & isValid(b)` produces N. With a neutral, every nonfaulting
phase of b already gives N in the original. The negated form gives V
at exactly the same point in the clean trace. Neither edge depends on
waiting for b to recover.

The validity audit covers fourteen patterns for addition, multiplication,
equality and inequality. When an expansion masks X, `Rewrite.Basic`
requires a neutral partner and compares the result with the original
for all three replacements of X (N, U and V). Other state differences
still fail the comparison.

`Rewrite.ValidityExpansionPreservesArrivalAndReset` checks all six
interleavings of two inputs starting and completing a transition in
each phase. It injects X during transitions masked by a neutral partner
and checks the output against the clean trace at every sampled step.
Any surrounding gate input is held at each of N, U, V and X in turn.
These are expression-level checks. They do not simulate gate delays.

### Wire distribution and shared inputs

Consider `a & (b | c)` and `(a & b) | (a & c)` with b = V and c = X.
Both occurrences of a refer to [one net end](decisions.md#net-ends-and-guards).

| a | Factored | Distributed |
| --- | --- | --- |
| N | N | N |
| V | V | V |
| U in single-state evaluation | U | X |

With a = U, the distributed graph computes U and X on its two branches.
The final OR has lost the fact that the same a enables both. Resolving a
once per ID gives only N or V, summarized by U. The discrepancy alone
cannot establish a physical glitch. Single-state evaluation lacks the
global assignment and may lose this correlation. For distribution and
absorption, compare guard status and observations in two-state evaluation
with each possible global assignment to a. Keep distinct IDs independent.

With local (U, V, X) and global (V, V, X), both forms pass
[guard checking](concepts.md#how-the-simulators-check-a-guard).
The pending asserted branch through b masks X at the distributed OR.
With global (N, V, X), both guards remain pending without observations.
Similarly, for local (U, X), both `a | (a & b)` and `isValid(a)`
pass and observe a when assigned V, and remain pending when assigned N.

For the passing distribution example, Boolean with an unrestricted assumption
passes the cover `ab + ac` through `ab`. Both passing checks record a and
b asserted and leave c unconstrained in the guard action. This comparison
excludes HSE preprocessing (H01).
