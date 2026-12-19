#include "numeric.h"

#include <common/message.h>
#include <cmath>
#include <limits>
#include <map>

namespace arithmetic {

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
	if (not value.isValid() or not target.isConcrete() or not target.hasNumericEncoding()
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
	if (not value.isValid() or not target.isConcrete() or not target.hasNumericEncoding()
			or (value.type != Value::INT and value.type != Value::REAL)) {
		return;
	}
	bool precision = losesPrecision(value, target);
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

void bindNumeric(Value &value, const Signature &target) {
	warnBindingLoss(value, target);
	value = convertNumeric(value, target);
	value.signature = target;
}

bool numericScalar(const Signature &sig) {
	return sig.isScalar() and sig.isNumeric();
}

Signature inv(Signature receiver) {
	if (not receiver.isConcrete() or not receiver.isScalar() or receiver.kind != Signature::REAL) {
		error("", "inverse requires a concrete fixed-point scalar", __FILE__, __LINE__);
		return Signature(Signature::UNKNOWN);
	}
	if (not receiver.hasNumericEncoding()) {
		internal("", "missing fixed-point encoding for inverse", __FILE__, __LINE__);
		return Signature(Signature::UNKNOWN);
	}
	// Reflect the grid across the radix point and leave room for the largest reciprocal.
	int64_t offset = (receiver.isSigned and receiver.radix == 2 ? 1LL : 0LL) - receiver.width - receiver.offset;
	if (receiver.width == std::numeric_limits<int>::max() or offset < std::numeric_limits<int>::min()
			or offset > std::numeric_limits<int>::max()) {
		error("", "inverse result encoding exceeds the supported range", __FILE__, __LINE__);
		return Signature(Signature::UNKNOWN);
	}
	receiver.width++;
	receiver.offset = int(offset);
	receiver.id = -1;
	return receiver;
}

Signature negation(Signature receiver) {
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
	if (not receiver.hasNumericEncoding()) {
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
	receiver.id = -1;
	return receiver;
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
		if (not arg.hasNumericEncoding()) {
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

static Signature sumType(const std::vector<Signature> &args, bool subtract) {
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
	result.id = -1;
	return result;
}

Signature add(const std::vector<Signature> &args) {
	return sumType(args, false);
}

Signature subtract(const std::vector<Signature> &args) {
	return sumType(args, true);
}

Signature multiply(const std::vector<Signature> &args) {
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
	result.id = -1;
	return result;
}

Signature divide(const std::vector<Signature> &args) {
	if (args.size() != 2) {
		internal("", "division requires two operands", __FILE__, __LINE__);
		return Signature(Signature::UNKNOWN);
	}
	Signature result = numericInputs(args, "division");
	if (result.empty() or result.isUnconstrained()) return result;

	const Signature &a = args[0], &b = args[1];
	result.offset = std::min(a.offset, b.offset);
	// The smallest nonzero divisor is one step. Express the dividend
	// divided by that step in units of the output grid.
	int64_t shift = int64_t(a.offset) - b.offset - result.offset;
	int64_t width = a.width + shift;
	// A negative divisor can negate an unsigned dividend or the extra
	// negative endpoint of an even-radix signed dividend.
	if (b.isSigned and (not a.isSigned or result.radix % 2 == 0)) {
		width++;
	} else if (a.isSigned and result.radix % 2 != 0 and shift < 0) {
		// Flooring a negative fraction can exceed the symmetric range by one step.
		width++;
	}
	if (width > std::numeric_limits<int>::max()) {
		error("", "division result width exceeds the supported range", __FILE__, __LINE__);
		return Signature(Signature::UNKNOWN);
	}
	result.width = int(std::max<int64_t>(1, width));
	result.id = -1;
	return result;
}

Signature remainder(const std::vector<Signature> &args) {
	if (args.size() != 2) {
		internal("", "remainder requires two operands", __FILE__, __LINE__);
		return Signature(Signature::UNKNOWN);
	}
	Signature result = numericInputs(args, "remainder");
	if (result.empty()) return result;
	if (result.kind != Signature::INTEGER) {
		error("", "remainder requires integer operands", __FILE__, __LINE__);
		return Signature(Signature::UNKNOWN);
	}
	if (result.isUnconstrained()) return result;

	// |a % b| <= |a| and |a % b| < |b|. Keep the dividend's sign
	// and allow a sign digit when the divisor has an unsigned range.
	result.isSigned = args[0].isSigned;
	int64_t bound = int64_t(args[1].width) + (result.isSigned and not args[1].isSigned);
	result.width = int(std::min<int64_t>(args[0].width, bound));
	result.id = -1;
	return result;
}

}
