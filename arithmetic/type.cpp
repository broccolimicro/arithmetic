#include "type.h"

#include "algorithm.h"
#include <common/message.h>
#include <limits>
#include <tuple>

namespace arithmetic {

Signature::Signature(Kind kind, int id, std::vector<int> bounds) : kind(kind), id(id), bounds(bounds) {
	if (kind == INTEGER or kind == REAL or kind == BOOL or kind == WIRE) {
		this->id = -1;
	} else if (id < 0) {
		this->kind = UNKNOWN;
	}
}

Signature::~Signature() {
}

bool Signature::empty() const {
	return kind == UNKNOWN or ((kind == TYPE or kind == TERM) and id < 0);
}

static bool comparable(const Signature &a, const Signature &b) {
	if (a.empty() or b.empty()) {
		internal("", "comparison involving an empty signature", __FILE__, __LINE__);
		return false;
	}
	return true;
}

bool operator==(Signature a, Signature b) {
	return comparable(a, b) and std::tie(a.kind, a.id, a.bounds) == std::tie(b.kind, b.id, b.bounds);
}

bool operator!=(Signature a, Signature b) {
	return comparable(a, b) and std::tie(a.kind, a.id, a.bounds) != std::tie(b.kind, b.id, b.bounds);
}

bool operator<(Signature a, Signature b) {
	return comparable(a, b) and std::tie(a.kind, a.id, a.bounds) < std::tie(b.kind, b.id, b.bounds);
}

Signature ident(Signature receiver) {
	if (receiver.empty()) {
		internal("", "cannot infer identity for an unresolved signature", __FILE__, __LINE__);
		return Signature(Signature::UNKNOWN);
	}
	return receiver;
}

static bool hasValidity(const Signature &receiver) {
	if (receiver.empty()) {
		internal("", "cannot infer validity for an unresolved signature", __FILE__, __LINE__);
		return false;
	} else if (receiver.kind == Signature::TERM) {
		error("", "validity is undefined for a term", __FILE__, __LINE__);
		return false;
	}
	return true;
}

Signature scalarLiteral(const Value &value) {
	switch (value.type) {
	case Value::INT:
		return Signature(Signature::INTEGER);
	case Value::REAL:
		return Signature(Signature::REAL);
	case Value::BOOL:
		return Signature(Signature::BOOL);
	case Value::WIRE:
		return Signature(Signature::WIRE);
	default:
		internal("", "unsupported scalar literal kind", __FILE__, __LINE__);
		return Signature(Signature::UNKNOWN);
	}
}

Signature isValid(Signature receiver) {
	return hasValidity(receiver) ? Signature(Signature::WIRE) : Signature(Signature::UNKNOWN);
}

Signature wireNot(Signature receiver) {
	return isValid(receiver);
}

static Signature wireGate(const std::vector<Signature> &args) {
	if (args.empty()) {
		internal("", "wire gate requires at least one operand", __FILE__, __LINE__);
		return Signature(Signature::UNKNOWN);
	}
	for (const Signature &arg : args) {
		if (not hasValidity(arg)) {
			return Signature(Signature::UNKNOWN);
		}
	}
	return Signature(Signature::WIRE);
}

Signature wireAnd(std::vector<Signature> args) {
	return wireGate(args);
}

Signature wireOr(std::vector<Signature> args) {
	return wireGate(args);
}

Signature wireXor(std::vector<Signature> args) {
	return wireGate(args);
}

static Signature booleanGate(const std::vector<Signature> &args) {
	if (args.empty()) {
		internal("", "Boolean operator requires an operand", __FILE__, __LINE__);
		return Signature(Signature::UNKNOWN);
	}
	for (const Signature &arg : args) {
		if (arg.empty()) {
			internal("", "unresolved Boolean operand signature", __FILE__, __LINE__);
			return Signature(Signature::UNKNOWN);
		}
	}
	Signature result(Signature::BOOL);
	for (size_t i = 0; i < args.size(); ++i) {
		if (args[i] != result) {
			error("", "Boolean operator requires scalar bool at operand " + std::to_string(i + 1), __FILE__, __LINE__);
			return Signature(Signature::UNKNOWN);
		}
	}
	return result;
}

Signature booleanNot(Signature receiver) {
	return booleanGate({receiver});
}

Signature booleanAnd(std::vector<Signature> args) {
	return booleanGate(args);
}

Signature booleanOr(std::vector<Signature> args) {
	return booleanGate(args);
}

Signature booleanXor(std::vector<Signature> args) {
	return booleanGate(args);
}

static bool concreteData(const Signature &s) {
	return s.kind == Signature::TYPE or s.kind == Signature::BOOL or s.kind == Signature::WIRE;
}

Signature equal(Signature lhs, Signature rhs) {
	if (lhs.empty() or rhs.empty()) {
		internal("", "unresolved equality operand signature", __FILE__, __LINE__);
		return Signature(Signature::UNKNOWN);
	}
	if (not concreteData(lhs) or lhs != rhs) {
		error("", "equality requires the same data type and array dimensions", __FILE__, __LINE__);
		return Signature(Signature::UNKNOWN);
	}
	return Signature(Signature::BOOL);
}

Signature notEqual(Signature lhs, Signature rhs) {
	return arithmetic::equal(lhs, rhs);
}

Signature ternary(Signature condition, Signature whenTrue, Signature whenFalse) {
	if (whenTrue.empty() or whenFalse.empty()) {
		internal("", "unresolved ternary branch signature", __FILE__, __LINE__);
		return Signature(Signature::UNKNOWN);
	}
	if (booleanGate({condition}).empty()) {
		return Signature(Signature::UNKNOWN);
	}
	if (not concreteData(whenTrue) or whenTrue != whenFalse) {
		error("", "ternary branches must have the same data type and array dimensions", __FILE__, __LINE__);
		return Signature(Signature::UNKNOWN);
	}
	return whenTrue;
}

Signature array(Signature elementType, const std::vector<Signature> &elements) {
	if (elementType.empty()) {
		internal("", "unresolved array element type", __FILE__, __LINE__);
		return Signature(Signature::UNKNOWN);
	}
	if (not concreteData(elementType)) {
		error("", "array construction requires an element type", __FILE__, __LINE__);
		return Signature(Signature::UNKNOWN);
	}
	if (elements.size() > std::numeric_limits<int>::max()) {
		error("", "array length out of range", __FILE__, __LINE__);
		return Signature(Signature::UNKNOWN);
	}
	for (size_t i = 0; i < elements.size(); ++i) {
		if (elements[i].empty()) {
			internal("", "unresolved array element at index " + std::to_string(i), __FILE__, __LINE__);
			return Signature(Signature::UNKNOWN);
		}
		if (elements[i] != elementType) {
			error("", "array element at index " + std::to_string(i) + " does not match the declared element type", __FILE__, __LINE__);
			return Signature(Signature::UNKNOWN);
		}
	}
	elementType.bounds.insert(elementType.bounds.begin(), (int)elements.size());
	return elementType;
}

Signature index(Signature receiver) {
	if (receiver.empty()) {
		internal("", "cannot index an unresolved signature", __FILE__, __LINE__);
		return Signature(Signature::UNKNOWN);
	}
	if (receiver.bounds.empty()) {
		error("", "array indexing requires an array", __FILE__, __LINE__);
		return Signature(Signature::UNKNOWN);
	}
	receiver.bounds.erase(receiver.bounds.begin());
	return receiver;
}

Signature index(Signature receiver, int64_t idx) {
	if (not receiver.empty() and not receiver.bounds.empty()
			and (idx < 0 or idx >= receiver.bounds.front())) {
		error("", "index " + std::to_string(idx) + " out of bounds for array of length "
			+ std::to_string(receiver.bounds.front()), __FILE__, __LINE__);
		return Signature(Signature::UNKNOWN);
	}
	return index(receiver);
}

Signature slice(Signature receiver, int from, int to) {
	if (receiver.empty()) {
		internal("", "cannot slice an unresolved signature", __FILE__, __LINE__);
		return Signature(Signature::UNKNOWN);
	}
	if (receiver.bounds.empty()) {
		error("", "array slicing requires an array", __FILE__, __LINE__);
		return Signature(Signature::UNKNOWN);
	}
	if (from < 0 or to < from or to > receiver.bounds.front()) {
		error("", "invalid slice [" + std::to_string(from) + ":" + std::to_string(to)
			+ "] for array of length " + std::to_string(receiver.bounds.front()), __FILE__, __LINE__);
		return Signature(Signature::UNKNOWN);
	}
	receiver.bounds.front() = to - from;
	return receiver;
}

Signature resolveMember(Signature receiver, Value &label, TypeSet types) {
	if (label.type != Value::LABEL) {
		internal("", "member selection requires a label", __FILE__, __LINE__);
		return Signature(Signature::UNKNOWN);
	}

	// A previous lookup may have used a different layout.
	label.index = -1;
	if (receiver.empty() or types.empty()) {
		internal("", "cannot resolve member '" + label.sval + "' without "
			+ (receiver.empty() ? "a resolved receiver" : "a type registry"), __FILE__, __LINE__);
	} else if (receiver.kind != Signature::TYPE or not receiver.bounds.empty()) {
		error("", "cannot select member '" + label.sval + "' on "
			+ (receiver.bounds.empty() ? "a function" : "an array"), __FILE__, __LINE__);
	} else {
		int index = types.resolveMember(receiver.id, label.sval);
		if (index < 0) {
			error("", "type " + std::to_string(receiver.id) + " has no member '" + label.sval + "'", __FILE__, __LINE__);
		} else {
			Signature member = types.memberType(receiver.id, index);
			if (not member.empty()) {
				label.index = index;
				return member;
			}
			internal("", "missing signature for member '" + label.sval + "' of type "
				+ std::to_string(receiver.id), __FILE__, __LINE__);
		}
	}
	return Signature(Signature::UNKNOWN);
}

Instance::Instance(std::string name, Signature type, Value defaultValue) : name(name), type(type), defaultValue(defaultValue) {
}

Instance::~Instance() {
}

Type::Type(std::string name, std::vector<Instance> params, std::vector<Instance> members) : name(name), params(params), members(members) {
}

Type::~Type() {
}

}
