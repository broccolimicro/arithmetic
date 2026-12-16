#include "type.h"

#include "algorithm.h"
#include <common/message.h>
#include <cmath>
#include <limits>
#include <map>
#include <tuple>

namespace arithmetic {

Signature::Signature(Kind kind, int id, std::vector<int> bounds) : kind(kind), id(id), bounds(bounds) {
	if (id < 0 and isType() and kind != TYPE) {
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

bool Signature::isType() const {
	return kind == TYPE or kind == INTEGER or kind == REAL or kind == BOOL or kind == WIRE;
}

bool Signature::isConcrete() const {
	return isType() and id >= 0;
}

bool Signature::isUnconstrained() const {
	return isType() and kind != TYPE and id < 0;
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

Signature commonType(Signature lhs, Signature rhs) {
	if (not lhs.isUnconstrained() or not rhs.isUnconstrained()
			or not lhs.bounds.empty() or not rhs.bounds.empty()) {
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
		Signature wire = types.resolveType("wire", {});
		if (wire.isConcrete() and wire.kind == Signature::WIRE and wire.bounds.empty()) {
			return wire;
		}
		internal("", "cannot resolve the built-in wire type", __FILE__, __LINE__);
	}
	return Signature(Signature::UNKNOWN);
}

Signature isValid(Signature receiver, TypeSet types) {
	if (not hasValidity(receiver)) {
		return Signature(Signature::UNKNOWN);
	}
	return receiver.isUnconstrained() ? Signature(Signature::WIRE) : scalarWire(types);
}

Signature wireNot(Signature receiver, TypeSet types) {
	return isValid(receiver, types);
}

static Signature wireGate(const std::vector<Signature> &args, TypeSet types) {
	if (args.empty()) {
		internal("", "wire gate requires at least one operand", __FILE__, __LINE__);
		return Signature(Signature::UNKNOWN);
	}
	bool allConstants = true;
	for (const Signature &arg : args) {
		if (not hasValidity(arg)) {
			return Signature(Signature::UNKNOWN);
		}
		allConstants = allConstants and arg.isUnconstrained();
	}
	return allConstants ? Signature(Signature::WIRE) : scalarWire(types);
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
	Signature result = types.resolveType("bool", {});
	if (not result.isConcrete() or result.kind != Signature::BOOL or not result.bounds.empty()) {
		internal("", "cannot resolve the built-in bool type", __FILE__, __LINE__);
		return Signature(Signature::UNKNOWN);
	}
	return result;
}

static bool losesPrecision(const Value &value, const Signature &target) {
	if (value.type == Value::INT) {
		// Avoid rounding large integers or overflowing radix^offset.
		int64_t remaining = value.ival;
		for (int i = 0; i < target.offset and remaining != 0; ++i) {
			if (remaining % target.radix != 0) {
				return true;
			}
			remaining /= target.radix;
		}
		return false;
	}
	if (value.type != Value::REAL or not std::isfinite(value.rval)) {
		return false;
	}

	// Compare at the payload's precision so decimal grid points such as 1.2
	// round back to the same double. The candidate is only for diagnosis.
	long double spacing = std::pow((long double)target.radix, target.offset);
	if (not std::isfinite(spacing) or spacing == 0) {
		return false;
	}
	long double scaled = value.rval / spacing;
	if (not std::isfinite(scaled)) {
		return false;
	}
	return (double)(std::round(scaled) * spacing) != value.rval;
}

static bool overflows(const Value &value, const Signature &target) {
	long double number = value.type == Value::INT ? (long double)value.ival : value.rval;
	if (number == 0 or not std::isfinite(number)) {
		return false;
	}
	if (number < 0 and not target.isSigned) {
		return true;
	}

	// Combine exponents before scaling so a wide fractional encoding can
	// have a finite range even when radix^width alone would overflow.
	long double span = std::pow((long double)target.radix, (long double)target.width + target.offset);
	if (not std::isfinite(span)) {
		return false;
	}
	long double limit = target.isSigned ? span / 2 : span;
	// Odd radices have a symmetric signed range. For even radices only
	// the negative endpoint includes the full half-span.
	long double gap = target.isSigned and target.radix % 2 ? 0.5L : (number < 0 ? 0 : 1);
	long double magnitude = std::abs(number);
	if (gap != 0 and magnitude >= limit) {
		return true;
	}
	long double endpoint = limit - gap * std::pow((long double)target.radix, target.offset);
	// Compare decimal endpoints at the precision of the stored real.
	return magnitude > (value.type == Value::REAL ? (double)endpoint : endpoint);
}

Value convertNumeric(Value value, const Signature &target) {
	if (not value.isValid() or target.width <= 0 or target.radix < 2
			or (target.kind != Signature::INTEGER and target.kind != Signature::REAL)
			or (value.type != Value::INT and value.type != Value::REAL)) {
		return value;
	}
	long double number = value.type == Value::INT ? (long double)value.ival : value.rval;
	if (not std::isfinite(number)) {
		return value;
	}

	// Whole integers already lie on every fractional grid. Avoid expanding
	// them into potentially enormous counts of fractional steps.
	bool whole = value.type == Value::INT and target.offset <= 0;
	long double spacing = whole ? 1 : std::pow((long double)target.radix, target.offset);
	long double units = number / spacing;
	if (spacing == 0 or not std::isfinite(spacing) or not std::isfinite(units)) {
		return value;
	}
	// A stored decimal grid point can lie just below its exact step.
	if (value.type == Value::REAL and (double)(std::round(units) * spacing) == value.rval) {
		units = std::round(units);
	} else {
		units = std::floor(units);
	}
	long double digits = (long double)target.width + (whole ? target.offset : 0);
	long double span = std::pow((long double)target.radix, std::max(0.L, digits));
	units = std::fmod(units, span);
	if (target.isSigned) {
		if (units >= span / 2) {
			units -= span;
		} else if (units < -span / 2) {
			units += span;
		}
	} else if (units < 0) {
		units += span;
	}
	long double result = units * spacing;
	if ((value.type == Value::INT or target.kind == Signature::INTEGER)
			and result >= -0x1p63L and result < 0x1p63L) {
		value.type = Value::INT;
		value.ival = (int64_t)result;
	} else {
		value.type = Value::REAL;
		value.rval = (double)result;
	}
	return value;
}

static void warnBindingLoss(const Value &value, const Signature &target) {
	if (not value.isValid() or target.width <= 0 or target.radix < 2
			or (value.type != Value::INT and value.type != Value::REAL)) {
		return;
	}
	bool precision = target.kind == Signature::REAL and losesPrecision(value, target);
	bool overflow = overflows(value, target);
	if (not precision and not overflow) {
		return;
	}
	string name = target.isSigned ? "" : "u";
	if (target.kind == Signature::INTEGER) {
		name += "int<" + std::to_string(target.width) + ">";
	} else {
		name += "fixed<" + std::to_string(target.width) + "," + std::to_string(target.offset)
			+ "," + std::to_string(target.radix) + ">";
	}
	string loss = precision ? (overflow ? "loses precision and overflows" : "loses precision") : "overflows";
	warning("", "binding " + value.to_string() + " to " + name + " " + loss, __FILE__, __LINE__);
}

static Signature checkBinding(Signature constant, Signature target, TypeSet types, Value *value) {
	if (not constant.isUnconstrained() or target.empty() or target.isUnconstrained()) {
		internal("", "constant binding requires a constant and a resolved target", __FILE__, __LINE__);
		return Signature(Signature::UNKNOWN);
	}
	if (not target.isConcrete() or not target.bounds.empty() or not constant.bounds.empty()) {
		error("", "constant binding requires scalar data", __FILE__, __LINE__);
		return Signature(Signature::UNKNOWN);
	}
	if (constant.kind == Signature::INTEGER or constant.kind == Signature::REAL) {
		if (target.kind == Signature::REAL or (target.kind == Signature::INTEGER and constant.kind == Signature::INTEGER)) {
			if (value) {
				warnBindingLoss(*value, target);
				*value = convertNumeric(*value, target);
			}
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

Signature bindConstant(Signature constant, Signature target, TypeSet types) {
	return checkBinding(constant, target, types, nullptr);
}

Signature bindConstant(Value &constant, Signature target, TypeSet types) {
	Signature literal = constant.signature.empty() ? scalarLiteral(constant) : constant.signature;
	if (literal.empty()) {
		return literal;
	}
	Signature bound = checkBinding(literal, target, types, &constant);
	if (not bound.empty()) {
		constant.signature = bound;
	}
	return bound;
}

Signature cast(Signature target, Signature source, TypeSet) {
	if (target.empty() or source.empty()) {
		internal("", "cast requires resolved signatures", __FILE__, __LINE__);
		return Signature(Signature::UNKNOWN);
	}
	if (target.kind == Signature::TERM or source.kind == Signature::TERM) {
		error("", "cannot cast to or from a term", __FILE__, __LINE__);
		return Signature(Signature::UNKNOWN);
	}
	if (target == source) {
		return target;
	}
	if (target.bounds.empty()) {
		auto to = target.kind;
		// A wire cast takes validity, including for arrays and structures.
		if (to == Signature::WIRE) {
			return target;
		}
		auto from = source.kind;
		if (source.bounds.empty() and to != Signature::TYPE and from != Signature::TYPE) {
			return target;
		}
	}
	error("", "unsupported cast between data types or array shapes", __FILE__, __LINE__);
	return Signature(Signature::UNKNOWN);
}

static Signature booleanGate(const std::vector<Signature> &args, TypeSet types) {
	if (args.empty()) {
		internal("", "Boolean operator requires an operand", __FILE__, __LINE__);
		return Signature(Signature::UNKNOWN);
	}
	bool allConstants = true;
	for (const Signature &arg : args) {
		if (arg.empty()) {
			internal("", "unresolved Boolean operand signature", __FILE__, __LINE__);
			return Signature(Signature::UNKNOWN);
		}
		allConstants = allConstants and arg.isUnconstrained();
	}
	const Signature literal(Signature::BOOL);
	Signature result = allConstants ? literal : scalarBool(types);
	if (result.empty()) {
		return result;
	}
	for (size_t i = 0; i < args.size(); ++i) {
		if (args[i] != result and args[i] != literal) {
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

static bool numericScalar(const Signature &sig) {
	return sig.bounds.empty() and (sig.kind == Signature::INTEGER or sig.kind == Signature::REAL);
}

static Signature numericResult(int family, Signature encoding, TypeSet types) {
	if (types.empty()) {
		internal("", "cannot resolve numeric result without a type registry", __FILE__, __LINE__);
		return Signature(Signature::UNKNOWN);
	}
	encoding.id = -1;
	Signature result = types.resolveNumeric(family, encoding);
	if (result.empty()) {
		error("", "no numeric specialization for type " + std::to_string(family)
			+ " at width " + std::to_string(encoding.width), __FILE__, __LINE__);
		return result;
	}
	if (not result.isConcrete() or not result.bounds.empty() or result.kind != encoding.kind
			or result.width != encoding.width or result.offset != encoding.offset
			or result.radix != encoding.radix or result.isSigned != encoding.isSigned) {
		internal("", "registry returned an incompatible numeric result", __FILE__, __LINE__);
		return Signature(Signature::UNKNOWN);
	}
	return result;
}

Signature negation(Signature receiver, TypeSet types) {
	if (receiver.empty()) {
		internal("", "unresolved negation operand", __FILE__, __LINE__);
		return Signature(Signature::UNKNOWN);
	}
	if (not numericScalar(receiver)) {
		error("", "negation requires a numeric scalar", __FILE__, __LINE__);
		return Signature(Signature::UNKNOWN);
	}
	if (receiver.isUnconstrained()) {
		return receiver;
	}
	if (receiver.width <= 0 or receiver.radix < 2) {
		internal("", "missing numeric encoding for negation of type " + std::to_string(receiver.id), __FILE__, __LINE__);
		return Signature(Signature::UNKNOWN);
	}
	// Signed odd-radix ranges are symmetric. All other ranges need one more digit.
	if (receiver.isSigned and receiver.radix % 2 != 0) {
		return receiver;
	}
	if (receiver.width == std::numeric_limits<int>::max()) {
		error("", "negation result width exceeds the supported range", __FILE__, __LINE__);
		return Signature(Signature::UNKNOWN);
	}
	receiver.width++;
	receiver.isSigned = true;
	return numericResult(receiver.id, receiver, types);
}

// Count the digits of a nonnegative sum of powers without constructing
// radix^width. A borrow of -1 spans a gap as a run of radix-1 digits.
using Powers = std::map<int64_t, int64_t>;

static int64_t digitCount(const Powers &terms, int radix) {
	int64_t carry = 0, position = 0, width = 0;
	for (const auto &term : terms) {
		while (position < term.first and carry != 0 and carry != -1) {
			if (carry % radix != 0) width = position + 1;
			carry = carry / radix - (carry % radix < 0);
			position++;
		}
		if (carry == -1 and position < term.first) width = term.first;
		position = term.first;
		carry += term.second;
	}
	while (carry > 0) {
		width = ++position;
		carry /= radix;
	}
	return width;
}

static Signature numericInputs(const std::vector<Signature> &args, const std::string &name) {
	if (args.empty()) {
		internal("", name + " requires operands", __FILE__, __LINE__);
		return Signature(Signature::UNKNOWN);
	}
	Signature result = args.front();
	for (const Signature &arg : args) {
		if (arg.empty()) {
			internal("", "unresolved " + name + " operand", __FILE__, __LINE__);
			return Signature(Signature::UNKNOWN);
		}
		if (not numericScalar(arg)) {
			error("", name + " requires numeric scalars", __FILE__, __LINE__);
			return Signature(Signature::UNKNOWN);
		}
		if (arg.isConcrete() != result.isConcrete() or (arg.isUnconstrained() and arg.kind != result.kind)) {
			error("", "incompatible " + name + " operands, use an explicit cast", __FILE__, __LINE__);
			return Signature(Signature::UNKNOWN);
		}
		if (arg.isUnconstrained()) continue;
		if (arg.width <= 0 or arg.radix < 2) {
			internal("", "missing numeric encoding for " + name, __FILE__, __LINE__);
			return Signature(Signature::UNKNOWN);
		}
		if (arg.radix != result.radix) {
			error("", name + " across different radices requires an explicit cast", __FILE__, __LINE__);
			return Signature(Signature::UNKNOWN);
		}
		if (arg.kind == Signature::REAL) result.kind = Signature::REAL;
		result.isSigned = result.isSigned or arg.isSigned;
	}
	return result;
}

static Signature sumType(const std::vector<Signature> &args, TypeSet types, bool subtract) {
	const std::string name = subtract ? "subtraction" : "addition";
	Signature result = numericInputs(args, name);
	if (result.empty() or result.isUnconstrained() or args.size() == 1) return result;
	for (const Signature &arg : args) {
		result.offset = std::min(result.offset, arg.offset);
	}

	if (subtract) result.isSigned = true;

	// Work in units of the finest spacing. For a signed result spanning
	// [-L, U], radix^width must exceed both 2L and 2U for odd radix,
	// or both 2L-1 and 2U+1 for even radix. Unsigned needs only U.
	Powers lower, upper;
	bool even = result.radix % 2 == 0;
	for (size_t i = 0; i < args.size(); i++) {
		const Signature &arg = args[i];
		// Subtracting [-L, U] contributes [-U, L].
		bool reverse = subtract and i != 0;
		Powers &negative = reverse ? upper : lower;
		Powers &positive = reverse ? lower : upper;
		int64_t start = int64_t(arg.offset) - result.offset;
		int64_t end = start + arg.width;
		if (arg.isSigned) {
			negative[end]++;
			negative[start] -= even ? 0 : 1;
			positive[end]++;
			positive[start] -= even ? 2 : 1;
		} else {
			int scale = result.isSigned ? 2 : 1;
			positive[end] += scale;
			positive[start] -= scale;
		}
	}
	if (result.isSigned and even) {
		lower[0]--;
		upper[0]++;
	}
	int64_t width = std::max(digitCount(lower, result.radix), digitCount(upper, result.radix));
	if (width > std::numeric_limits<int>::max()) {
		error("", name + " result width exceeds the supported range", __FILE__, __LINE__);
		return Signature(Signature::UNKNOWN);
	}
	result.width = int(width);
	return numericResult(args.front().id, result, types);
}

Signature add(const std::vector<Signature> &args, TypeSet types) {
	return sumType(args, types, false);
}

Signature subtract(const std::vector<Signature> &args, TypeSet types) {
	return sumType(args, types, true);
}

Signature multiply(const std::vector<Signature> &args, TypeSet types) {
	Signature result = numericInputs(args, "multiplication");
	if (result.empty() or result.isUnconstrained() or args.size() == 1) return result;

	int width = 0;
	int64_t offset = 0;
	for (const Signature &arg : args) {
		if (arg.width > std::numeric_limits<int>::max() - width) {
			error("", "multiplication result width exceeds the supported range", __FILE__, __LINE__);
			return Signature(Signature::UNKNOWN);
		}
		width += arg.width;
		offset += arg.offset;
	}
	// Opposite offsets can cancel, so check only the final sum.
	if (offset < std::numeric_limits<int>::min() or offset > std::numeric_limits<int>::max()) {
		error("", "multiplication result offset exceeds the supported range", __FILE__, __LINE__);
		return Signature(Signature::UNKNOWN);
	}
	result.width = width;
	result.offset = int(offset);
	return numericResult(args.front().id, result, types);
}

Signature ordering(Signature lhs, Signature rhs, TypeSet types) {
	if (lhs.empty() or rhs.empty()) {
		internal("", "unresolved ordering operand", __FILE__, __LINE__);
		return Signature(Signature::UNKNOWN);
	}
	if (not numericScalar(lhs) or not numericScalar(rhs)) {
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
	if (not numericScalar(receiver)) {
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

Signature slice(Signature receiver, int64_t start, int64_t length) {
	if (receiver.empty()) {
		internal("", "cannot slice an unresolved signature", __FILE__, __LINE__);
		return Signature(Signature::UNKNOWN);
	}
	if (receiver.bounds.empty()) {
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
	if (label.type != Value::LABEL) {
		internal("", "member selection requires a label", __FILE__, __LINE__);
		return Signature(Signature::UNKNOWN);
	}

	// A previous lookup may have used a different layout.
	label.memberIndex = -1;
	if (receiver.empty() or types.empty()) {
		internal("", "cannot resolve member '" + label.sval + "' without "
			+ (receiver.empty() ? "a resolved receiver" : "a type registry"), __FILE__, __LINE__);
	} else if (receiver.kind != Signature::TYPE or not receiver.bounds.empty()) {
		string kind = not receiver.bounds.empty() ? "an array" :
			(receiver.kind == Signature::TERM ? "a function" : "a scalar literal");
		error("", "cannot select member '" + label.sval + "' on " + kind, __FILE__, __LINE__);
	} else {
		int index = types.resolveMember(receiver.id, label.sval);
		if (index < 0) {
			error("", "type " + std::to_string(receiver.id) + " has no member '" + label.sval + "'", __FILE__, __LINE__);
		} else {
			Signature member = types.memberType(receiver.id, index);
			if (not member.empty()) {
				label.memberIndex = index;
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
