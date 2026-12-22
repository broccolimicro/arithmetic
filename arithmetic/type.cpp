#include "type.h"

#include <common/message.h>
#include <limits>

namespace arithmetic {

Signature ident(Signature receiver) {
	if (receiver.empty()) {
		internal("", "cannot infer identity for an unresolved signature", __FILE__, __LINE__);
		return Signature(Signature::UNKNOWN);
	}
	return receiver;
}

static bool checkValidityOperand(const Signature &receiver) {
	if (receiver.empty()) {
		internal("", "cannot infer validity for an unresolved signature", __FILE__, __LINE__);
		return false;
	} else if (not receiver.isType()) {
		error("", "validity requires data", __FILE__, __LINE__);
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

Signature commonType(Signature lhs, Signature rhs) {
	if (not lhs.isUnconstrained() or not rhs.isUnconstrained()
			or not lhs.isScalar() or not rhs.isScalar()) {
		internal("", "commonType requires two unconstrained scalar constants", __FILE__, __LINE__);
		return Signature(Signature::UNKNOWN);
	}
	if (lhs.kind == rhs.kind) {
		return lhs;
	}
	error("", "incompatible constant operand types", __FILE__, __LINE__);
	return Signature(Signature::UNKNOWN);
}

static Signature scalarWire(TypeSet types) {
	if (types.empty()) {
		internal("", "cannot resolve wire without a type registry", __FILE__, __LINE__);
	} else {
		Member member = types.resolveMember(-2, "wire");
		Signature wire = member.type;
		if (wire.empty()) return wire;
		if (member.index < 0 and wire.isConcrete() and wire.kind == Signature::WIRE and wire.isScalar()) {
			return wire;
		}
		internal("", "cannot resolve the built-in wire type", __FILE__, __LINE__);
	}
	return Signature(Signature::UNKNOWN);
}

Signature sync(Signature data, Signature dependency) {
	if (not checkValidityOperand(data) or not checkValidityOperand(dependency)) {
		return Signature(Signature::UNKNOWN);
	}
	return data;
}

Signature isValid(Signature receiver, TypeSet types) {
	if (not checkValidityOperand(receiver)) {
		return Signature(Signature::UNKNOWN);
	}
	return receiver.isUnconstrained() ? Signature(Signature::WIRE) : scalarWire(types);
}

Signature isTrue(Signature receiver, TypeSet types) {
	if (not receiver.isScalar() or (receiver.kind != Signature::BOOL and receiver.kind != Signature::WIRE)) {
		error("", "truthiness requires a scalar Boolean or wire", __FILE__, __LINE__);
		return Signature(Signature::UNKNOWN);
	}
	return isValid(receiver, types);
}

Signature wireNot(Signature receiver, TypeSet types) {
	return isValid(receiver, types);
}

static Signature wireGate(const std::vector<Signature> &args, TypeSet types) {
	if (args.empty()) {
		internal("", "wire gate requires at least one operand", __FILE__, __LINE__);
		return Signature(Signature::UNKNOWN);
	}
	bool allUnconstrained = true;
	for (const Signature &arg : args) {
		if (not checkValidityOperand(arg)) {
			return Signature(Signature::UNKNOWN);
		}
		allUnconstrained = allUnconstrained and arg.isUnconstrained();
	}
	return allUnconstrained ? Signature(Signature::WIRE) : scalarWire(types);
}

Signature wireAnd(std::vector<Signature> args, TypeSet types) {
	return wireGate(args, types);
}

Signature wireOr(std::vector<Signature> args, TypeSet types) {
	return wireGate(args, types);
}

Signature wireXor(std::vector<Signature> args, TypeSet types) {
	return wireGate(args, types);
}

static Signature scalarBool(TypeSet types) {
	if (types.empty()) {
		internal("", "cannot infer Boolean result without a type registry", __FILE__, __LINE__);
		return Signature(Signature::UNKNOWN);
	}
	Member member = types.resolveMember(-2, "bool");
	Signature result = member.type;
	if (result.empty()) return result;
	if (member.index >= 0 or not result.isConcrete() or result.kind != Signature::BOOL or not result.isScalar()) {
		internal("", "cannot resolve the built-in bool type", __FILE__, __LINE__);
		return Signature(Signature::UNKNOWN);
	}
	return result;
}

Signature bindConstant(Signature constant, Signature target, TypeSet types) {
	if (not constant.isUnconstrained() or target.empty() or target.isUnconstrained()) {
		internal("", "constant binding requires a constant and a resolved target", __FILE__, __LINE__);
		return Signature(Signature::UNKNOWN);
	}
	if (not target.isConcrete() or not target.isScalar() or not constant.isScalar()) {
		error("", "constant binding requires scalar data", __FILE__, __LINE__);
		return Signature(Signature::UNKNOWN);
	}
	if (constant.isNumeric()) {
		if (target.kind == Signature::REAL or (target.kind == Signature::INTEGER and constant.kind == Signature::INTEGER)) {
			return target;
		}
		error("", constant.kind == Signature::INTEGER ? "integer constant requires a numeric type" :
			"real constant requires a real or fixed-point type", __FILE__, __LINE__);
		return Signature(Signature::UNKNOWN);
	}
	Signature expected = constant.kind == Signature::BOOL ? scalarBool(types) : scalarWire(types);
	if (expected.empty() or expected == target) {
		return expected;
	}
	error("", constant.kind == Signature::BOOL ? "Boolean constant requires scalar bool" :
		"wire constant requires scalar wire", __FILE__, __LINE__);
	return Signature(Signature::UNKNOWN);
}

Signature bindConstant(Value &constant, Signature target, TypeSet types) {
	Signature literal = constant.signature.empty() ? scalarLiteral(constant) : constant.signature;
	if (literal.empty()) {
		return literal;
	}
	Signature bound = bindConstant(literal, target, types);
	if (bound.isNumericScalar()) {
		bindNumeric(constant, bound);
	} else if (not bound.empty()) {
		constant.signature = bound;
	}
	return bound;
}

Signature cast(Signature target, Signature source, TypeSet) {
	if (target.empty() or source.empty()) {
		internal("", "cast requires resolved signatures", __FILE__, __LINE__);
		return Signature(Signature::UNKNOWN);
	}
	if (not target.isType() or not source.isType()) {
		error("", "casts require data types", __FILE__, __LINE__);
		return Signature(Signature::UNKNOWN);
	}
	if (target == source) {
		return target;
	}
	if (target.isScalar()) {
		// A wire cast takes validity, including for arrays and structures.
		if (target.kind == Signature::WIRE) {
			return target;
		}
		if ((target.isNumeric() or target.kind == Signature::BOOL)
				and source.isScalar()
				and (source.isNumeric() or source.kind == Signature::BOOL or source.kind == Signature::WIRE)) {
			return target;
		}
	}
	error("", "unsupported cast between data types or array shapes", __FILE__, __LINE__);
	return Signature(Signature::UNKNOWN);
}

bool isBooleanOperand(const Signature &arg, const Signature &result) {
	return arg.kind == Signature::BOOL and arg.isScalar()
		and (arg.isUnconstrained() or (not result.empty() and arg == result));
}

static Signature booleanGate(const std::vector<Signature> &args, TypeSet types) {
	if (args.empty()) {
		internal("", "Boolean operator requires an operand", __FILE__, __LINE__);
		return Signature(Signature::UNKNOWN);
	}
	bool allUnconstrained = true;
	for (const Signature &arg : args) {
		if (arg.empty()) {
			internal("", "unresolved Boolean operand signature", __FILE__, __LINE__);
			return Signature(Signature::UNKNOWN);
		}
		allUnconstrained = allUnconstrained and arg.isUnconstrained();
	}
	Signature result = allUnconstrained ? Signature(Signature::BOOL) : scalarBool(types);
	if (result.empty()) {
		return result;
	}
	for (size_t i = 0; i < args.size(); ++i) {
		if (not isBooleanOperand(args[i], result)) {
			error("", "Boolean operator requires scalar bool at operand " + std::to_string(i + 1), __FILE__, __LINE__);
			return Signature(Signature::UNKNOWN);
		}
	}
	return result;
}

Signature booleanNot(Signature receiver, TypeSet types) {
	return booleanGate({receiver}, types);
}

Signature booleanAnd(std::vector<Signature> args, TypeSet types) {
	return booleanGate(args, types);
}

Signature booleanOr(std::vector<Signature> args, TypeSet types) {
	return booleanGate(args, types);
}

Signature booleanXor(std::vector<Signature> args, TypeSet types) {
	return booleanGate(args, types);
}

Signature ordering(Signature lhs, Signature rhs, TypeSet types) {
	if (lhs.empty() or rhs.empty()) {
		internal("", "unresolved ordering operand", __FILE__, __LINE__);
		return Signature(Signature::UNKNOWN);
	}
	if (not lhs.isNumericScalar() or not rhs.isNumericScalar()) {
		error("", "ordering requires two numeric scalars", __FILE__, __LINE__);
		return Signature(Signature::UNKNOWN);
	}
	if (lhs.isConcrete() and rhs.isConcrete()) {
		if (lhs.radix != rhs.radix) {
			error("", "ordering across different radices requires an explicit cast", __FILE__, __LINE__);
			return Signature(Signature::UNKNOWN);
		}
	} else if (lhs.kind != rhs.kind and
			(lhs.kind == Signature::REAL ? lhs : rhs).isUnconstrained()) {
		error("", "comparing an unconstrained real with an integer requires an explicit cast", __FILE__, __LINE__);
		return Signature(Signature::UNKNOWN);
	}
	return lhs.isUnconstrained() and rhs.isUnconstrained() ? Signature(Signature::BOOL) : scalarBool(types);
}

Signature isNegative(Signature receiver, TypeSet types) {
	if (receiver.empty()) {
		internal("", "unresolved sign test operand", __FILE__, __LINE__);
		return Signature(Signature::UNKNOWN);
	}
	if (not receiver.isNumericScalar()) {
		error("", "sign test requires a numeric scalar", __FILE__, __LINE__);
		return Signature(Signature::UNKNOWN);
	}
	return receiver.isUnconstrained() ? Signature(Signature::BOOL) : scalarBool(types);
}

Signature equal(Signature lhs, Signature rhs, TypeSet types) {
	if (lhs.isUnconstrained() and rhs.isUnconstrained()) {
		if (commonType(lhs, rhs).empty()) {
			return Signature(Signature::UNKNOWN);
		}
		return Signature(Signature::BOOL);
	}
	if (lhs.empty() or rhs.empty()) {
		internal("", "unresolved equality operand signature", __FILE__, __LINE__);
		return Signature(Signature::UNKNOWN);
	}
	if (lhs.isUnconstrained() or rhs.isUnconstrained()) {
		Signature constant = lhs.isUnconstrained() ? lhs : rhs;
		Signature target = lhs.isUnconstrained() ? rhs : lhs;
		Signature bound = bindConstant(constant, target, types);
		if (bound.empty() or constant.kind == Signature::BOOL) {
			return bound;
		}
		return scalarBool(types);
	}
	if (not lhs.isConcrete() or not rhs.isConcrete() or lhs != rhs) {
		error("", "equality requires the same data type and array dimensions", __FILE__, __LINE__);
		return Signature(Signature::UNKNOWN);
	}
	return scalarBool(types);
}

Signature notEqual(Signature lhs, Signature rhs, TypeSet types) {
	return arithmetic::equal(lhs, rhs, types);
}

Signature ternary(Signature condition, Signature whenTrue, Signature whenFalse, TypeSet types) {
	if (whenTrue.empty() or whenFalse.empty()) {
		internal("", "unresolved ternary branch signature", __FILE__, __LINE__);
		return Signature(Signature::UNKNOWN);
	}
	if (booleanGate({condition}, types).empty()) {
		return Signature(Signature::UNKNOWN);
	}
	if (whenTrue.isUnconstrained() and whenFalse.isUnconstrained()) {
		return commonType(whenTrue, whenFalse);
	}
	if (whenTrue.isUnconstrained()) {
		return bindConstant(whenTrue, whenFalse, types);
	}
	if (whenFalse.isUnconstrained()) {
		return bindConstant(whenFalse, whenTrue, types);
	}
	if (not whenTrue.isConcrete() or not whenFalse.isConcrete() or whenTrue != whenFalse) {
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
	if (not elementType.isConcrete()) {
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
	if (receiver.isScalar()) {
		error("", "array indexing requires an array", __FILE__, __LINE__);
		return Signature(Signature::UNKNOWN);
	}
	receiver.bounds.erase(receiver.bounds.begin());
	return receiver;
}

Signature index(Signature receiver, int64_t idx) {
	if (not receiver.empty() and not receiver.isScalar()
			and (idx < 0 or idx >= receiver.bounds.front())) {
		error("", "index " + std::to_string(idx) + " out of bounds for array of length "
			+ std::to_string(receiver.bounds.front()), __FILE__, __LINE__);
		return Signature(Signature::UNKNOWN);
	}
	return index(receiver);
}

Signature slice(Signature receiver, int64_t start, int64_t length) {
	if (receiver.empty()) {
		internal("", "cannot slice an unresolved signature", __FILE__, __LINE__);
		return Signature(Signature::UNKNOWN);
	}
	if (receiver.isScalar()) {
		error("", "array slicing requires an array", __FILE__, __LINE__);
		return Signature(Signature::UNKNOWN);
	}
	if (start < 0 or length < 0 or length > receiver.bounds.front() or start > receiver.bounds.front() - length) {
		error("", "invalid slice [" + std::to_string(start) + ":" + std::to_string(length)
			+ "] for array of length " + std::to_string(receiver.bounds.front()), __FILE__, __LINE__);
		return Signature(Signature::UNKNOWN);
	}
	receiver.bounds.front() = (int)length;
	return receiver;
}

Signature resolveMember(Signature receiver, Value &label, TypeSet types) {
	if (label.type == Value::INT) {
		if (receiver.kind != Signature::ANONYMOUS or not receiver.isScalar()) {
			error("", "positional selection requires an anonymous structure", __FILE__, __LINE__);
		} else if (not label.isValid() or label.ival < 0 or (size_t)label.ival >= receiver.members.size()) {
			error("", "anonymous member position out of bounds", __FILE__, __LINE__);
		} else {
			return receiver.memberType((int)label.ival, types);
		}
		return Signature(Signature::UNKNOWN);
	}
	if (label.type != Value::LABEL) {
		internal("", "member selection requires a label or position", __FILE__, __LINE__);
		return Signature(Signature::UNKNOWN);
	}

	// A previous lookup may have used a different layout.
	label.memberIndex = -1;
	if (label.sval.empty()) {
		error("", "expected a member name", __FILE__, __LINE__);
	} else if (receiver.kind == Signature::ANONYMOUS) {
		error("", "anonymous structures require positional selection", __FILE__, __LINE__);
	} else if (receiver.empty() or types.empty()) {
		internal("", "cannot resolve member '" + label.sval + "' without "
			+ (receiver.empty() ? "a resolved receiver" : "a type registry"), __FILE__, __LINE__);
	} else if (not receiver.isConcrete() or not receiver.isScalar()) {
		string kind = not receiver.isScalar() ? "an array" :
			(receiver.kind == Signature::TERM ? "a function" : "a scalar literal");
		error("", "cannot select member '" + label.sval + "' on " + kind, __FILE__, __LINE__);
	} else {
		Member member = types.resolveMember(receiver.id, label.sval);
		if (member.type.empty() or member.type.kind == Signature::OVERLOAD) {
			return member.type;
		}
		if (member.index < 0) {
			error("", "'" + label.sval + "' is not a data field", __FILE__, __LINE__);
		} else {
			label.memberIndex = member.index;
			return member.type;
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
