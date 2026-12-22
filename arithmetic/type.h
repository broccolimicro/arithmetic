#pragma once

#include <cstdint>
#include <vector>
#include <array>
#include <string>

#include "numeric.h"
#include "value.h"

namespace arithmetic {

// Named lookup returns the full signature and the field position in the
// receiver's layout. The host diagnoses a failed lookup and returns {}.
struct Member {
	Signature type{Signature::UNKNOWN};
	int index = -1;
};

// A free call has an empty receiver. For methods, args excludes the receiver.
// The host validates inputs and returns a stable term ID or a negative ID on failure.
// Query successful IDs only. Inputs follow execution order, receiver first
// for methods and source only for constructors. Outputs follow declaration order.
// specializeType binds a selected declaration without repeating name lookup.
// The host diagnoses failed specializations and returns UNKNOWN.
// resolveMember(-1, name) searches the referring module, then global on absence.
// resolveMember(-2, name) searches only the global module.
// resolveNumeric selects the family by typeId and the specialization by
// encoding (kind, width, offset, radix, signedness). Return UNKNOWN on failure.
_INTERFACE_ARG(TypeSet,
	(Signature, resolveType, (std::string type, std::vector<Value> params), (type, params)),
	(Signature, specializeType, (int templateId, std::vector<Value> params), (templateId, params)),
	(Signature, resolveNumeric, (int typeId, Signature encoding) const, (typeId, encoding)),
	// Recover target bindings from typeId. Diagnose a missing set and return a negative ID.
	(int, resolveConstructor, (int typeId) const, (typeId)),
	// The overload ID identifies the owner. args contains only explicit inputs.
	(int, specializeTerm, (int overloadId, bool hasReceiver, std::vector<Value> params, std::vector<Signature> args),
		(overloadId, hasReceiver, params, args)),
	(int, resolveTerm, (Signature receiver, std::string name, std::vector<Value> params, std::vector<Signature> args),
		(receiver, name, params, args)),
	(std::vector<Signature>, termInputs, (int termId) const, (termId)),
	(std::vector<Signature>, termOutputs, (int termId) const, (termId)),
	(bool, isConstExpr, (int termId) const, (termId)),
	(int, memberCount, (int type) const, (type)),
	(Member, resolveMember, (int receiver, string name) const, (receiver, name)),
	(Signature, memberType, (int type, int member) const, (type, member))
);

// Infer an unconstrained scalar constant from its value tag alone.
Signature scalarLiteral(const Value &value);

// Find the common operand type of two unconstrained scalar constants.
Signature commonType(Signature lhs, Signature rhs);

// Return the concrete target for a compatible scalar constant without converting its value.
Signature bindConstant(Signature constant, Signature target, TypeSet types);
// Bind a caller-owned literal copy. Warn once for known precision loss or overflow.
// Convert known numeric encodings and leave the entire value unchanged on failure.
Signature bindConstant(Value &constant, Signature target, TypeSet types);

// Check an explicit conversion and return the requested target signature.
Signature cast(Signature target, Signature source, TypeSet types);

// Identity preserves the complete signature of either a type or a term.
Signature ident(Signature receiver);

// Validity of a data value has a scalar wire signature.
Signature sync(Signature data, Signature dependency);
Signature isValid(Signature receiver, TypeSet types);
Signature isTrue(Signature receiver, TypeSet types);

// Wire negation inverts the operand's validity.
Signature wireNot(Signature receiver, TypeSet types);

// Wire gates combine the validity signals of one or more data operands.
Signature wireAnd(std::vector<Signature> args, TypeSet types);
Signature wireOr(std::vector<Signature> args, TypeSet types);
Signature wireXor(std::vector<Signature> args, TypeSet types);

// Boolean operators require scalar bool operands and produce a scalar bool.
// Without a resolved result, only Boolean literals are known to match.
bool isBooleanOperand(const Signature &arg, const Signature &result);
Signature booleanNot(Signature receiver, TypeSet types);
Signature booleanAnd(std::vector<Signature> args, TypeSet types);
Signature booleanOr(std::vector<Signature> args, TypeSet types);
Signature booleanXor(std::vector<Signature> args, TypeSet types);

Signature isNegative(Signature receiver, TypeSet types);
Signature ordering(Signature lhs, Signature rhs, TypeSet types);

// Compatible constants yield unconstrained BOOL. Matching data types yield registered bool.
Signature equal(Signature lhs, Signature rhs, TypeSet types);
Signature notEqual(Signature lhs, Signature rhs, TypeSet types);

// A scalar Boolean selects between branches whose signatures determine the result.
Signature ternary(Signature condition, Signature whenTrue, Signature whenFalse, TypeSet types);

// The declared element type is separate from the payload, even for empty arrays.
Signature array(Signature elementType, const std::vector<Signature> &elements);

// Return the element signature after one array index.
Signature index(Signature receiver);
// Check a known index against the outermost dimension before selecting it.
Signature index(Signature receiver, int64_t idx);

// Select length elements from start in the outermost dimension. Length may be zero.
Signature slice(Signature receiver, int64_t start, int64_t length);

// Resolve an anonymous position or refresh a named member's cached index.
Signature resolveMember(Signature receiver, Value &label, TypeSet types);

struct Instance {
	std::string name;
	Signature type;
	Value defaultValue;

	Instance(std::string name, Signature type, Value defaultValue=Value::undef());
	~Instance();
};

struct Type {
	std::string name;
	std::vector<Instance> params;
	std::vector<Instance> members;

	Type(std::string name, std::vector<Instance> params=std::vector<Instance>(), std::vector<Instance> members=std::vector<Instance>());
	~Type();
};

}

