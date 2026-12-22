# Simplify TypeSet

**Proposed interface.** The [current interface](../arithmetic/type.h) has
nine methods. The [design decisions](../docs/decisions.md#term-selection)
describe the intended contract. See [call resolution](../docs/call-resolution.md#conversions-and-operators) for constructor lookup.

Arithmetic asks Bok three questions. What does a name refer to? Which
specialization satisfies this request? What does a concrete ID describe?
Keep those questions separate so a checked graph can be rechecked by ID
without repeating name lookup or template binding.

## Six methods

The following sketches the methods exposed through the existing
`_INTERFACE_ARG` mechanism. Keep the existing `Member` result.

```cpp
struct TypeSignature {
	std::vector<Signature> members;
};

struct TermSignature {
	std::vector<Signature> inputs;
	std::vector<Signature> outputs;
	bool isConstExpr = false;
};

// Lookup
Member resolveMember(int receiver, std::string name) const;

// Specialization
Signature specializeType(int templateId, std::vector<Value> params);
int specializeTerm(int overloadId, bool hasReceiver,
	std::vector<Value> params, std::vector<Signature> args);
Signature resolveNumeric(int typeId, Signature encoding) const;

// Introspection
TypeSignature typeSignature(int typeId) const;
TermSignature termSignature(int termId) const;
```

| Current request | Proposed request |
| --- | --- |
| `memberCount(id)` | `typeSignature(id).members.size()` |
| `memberType(id, i)` | `typeSignature(id).members[i]` after checking bounds |
| `termInputs(id)` | `termSignature(id).inputs` |
| `termOutputs(id)` | `termSignature(id).outputs` |
| `isConstExpr(id)` | `termSignature(id).isConstExpr` |

`Signature` still describes a particular operand, including its type ID,
encoding and array bounds. The two new records describe what a registry
ID exposes. Neither record owns declarations, caches template parameters
or supplies a second identity. Bok retains the definitions and executes
selected terms through the existing caller interfaces.

## Constructing a structure

For a named structure, fetch `typeSignature(id)` once. Check the field
count, then bind each operand against the corresponding member in
declaration order. Include only data fields. Aliases, nested types and
methods occupy no field positions. A zero-field structure has an empty
layout. Query only known concrete IDs so an empty layout remains valid.

Keep anonymous layouts in `Signature::members`. They have no registry ID.
Named field access still uses `resolveMember(id, name)`, which returns the
field signature and index together. Its index must agree with the layout.
Avoid fetching a complete layout for each field in a loop.

## Checking and executing calls

Fetch one `TermSignature` per selected term during call checking. Use its
outputs for result inference and its inputs for binding and rechecking.
Instance inputs include the receiver first, even though overload selection
receives only explicit arguments. Preserve zero-input calls, reject
zero-output expressions and collect multiple outputs into an anonymous
tuple in declaration order.

Constant evaluation still requires explicit eligibility and an available
caller. The flag alone never executes a term. Runtime dispatch continues
to use the selected term ID. Keep numeric family resolution separate so
arithmetic need not know how Bok binds a family's template parameters.

## Costs and implementation order

Start with results returned by value. That keeps them valid across registry
growth. Eligibility-only queries may copy two vectors, and a layout may
contain nested signatures. Measure these paths before introducing borrowed
references or caches. Avoid retaining registry records on expression nodes.

Make two independently reviewable changes. Update fixtures, interface
examples and [MIGRATION](../MIGRATION) alongside each change.

1. Introduce `TypeSignature`. Test empty and multi-field layouts, field
   positions, anonymous tuples and one layout query per named construction.
2. Introduce `TermSignature`. Test receiver order, constructor results,
   zero and multiple outputs, constant eligibility, runtime execution and
   rechecking after registry growth. Compare the full suite to the baseline.

Coordinate each interface change with Bok's resolver. Rebuild all adapters
after each change because the generated interface changes. Keep end-to-end
registry verification in Bok under TASK017.
