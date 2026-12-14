#pragma once

#include <cstdint>
#include <vector>
#include <array>
#include <string>

#include "value.h"

namespace arithmetic {

struct Signature {
	enum Kind {
		UNKNOWN = -1,
		TYPE = 0,
		TERM = 1,
		INTEGER = 2,
		REAL = 3,
		BOOL = 4,
		WIRE = 5,
	};

	Kind kind;
	// Registry ID for TYPE or TERM. Intrinsic kinds use -1.
	int id;
	// Array dimensions, outermost first. Scalars have no bounds.
	std::vector<int> bounds;

	Signature(Kind kind, int id=-1, std::vector<int> bounds=std::vector<int>());
	~Signature();

	bool empty() const;
};

// Both signatures must be nonempty. Intrinsic kinds compare without a registry.
bool operator==(Signature a, Signature b);
bool operator!=(Signature a, Signature b);
bool operator<(Signature a, Signature b);

_INTERFACE_ARG(TypeSet,
	(int, resolveType, (std::string type, std::vector<Value> params), (type, params)),
	(int, resolveTerm, (std::string term, std::vector<Value> params), (term, params)),
	(int, resolveMember, (int type, string name) const, (type, name)),
	(Signature, memberType, (int type, int member) const, (type, member)),
	(bool, checkTypes, (int func, std::vector<Signature> args), (func, args))
);

// Infer INT, REAL, BOOL or WIRE from the value tag alone.
Signature scalarLiteral(const Value &value);

// Identity preserves the complete signature of either a type or a term.
Signature ident(Signature receiver);

// Validity of a data value has a scalar wire signature.
Signature isValid(Signature receiver);

// Wire negation inverts the operand's validity.
Signature wireNot(Signature receiver);

// Wire gates combine the validity signals of one or more data operands.
Signature wireAnd(std::vector<Signature> args);
Signature wireOr(std::vector<Signature> args);
Signature wireXor(std::vector<Signature> args);

// Boolean operators require scalar bool operands and produce a scalar bool.
Signature booleanNot(Signature receiver);
Signature booleanAnd(std::vector<Signature> args);
Signature booleanOr(std::vector<Signature> args);
Signature booleanXor(std::vector<Signature> args);

// Equality compares matching data signatures and returns scalar bool.
Signature equal(Signature lhs, Signature rhs);
Signature notEqual(Signature lhs, Signature rhs);

// A scalar bool selects between two identical data signatures.
Signature ternary(Signature condition, Signature whenTrue, Signature whenFalse);

// The declared element type is separate from the payload, even for empty arrays.
Signature array(Signature elementType, const std::vector<Signature> &elements);

// Return the element signature after one array index.
Signature index(Signature receiver);
// Check a known index against the outermost dimension before selecting it.
Signature index(Signature receiver, int64_t idx);

// Slice the outermost dimension over [from, to), allowing empty ranges.
Signature slice(Signature receiver, int from, int to);

// Refresh the label's cached index for this receiver and return the member signature.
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

