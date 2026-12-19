#include "numeric.h"

#include "operation.h"
#include <algorithm>

#include <common/message.h>
#include <cmath>
#include <charconv>
#include <limits>
#include <map>
#include <numeric>

namespace arithmetic {

bool Range::known() const {
	return lower <= upper;
}

// Read the shortest round-trip decimal without scaling a floating-point value.
Range Range::decimal(double value) {
	if (not std::isfinite(value)) return {};
	char text[32];
	auto end = std::to_chars(text, text + sizeof(text), std::abs(value), std::chars_format::scientific);
	if (end.ec != std::errc()) return {};
	int64_t n = 0;
	int decimals = -1;
	char *p = text;
	for (; p != end.ptr and *p != 'e'; ++p) {
		if (*p == '.') continue;
		n = 10 * n + (*p - '0');
		++decimals;
	}
	if (p == end.ptr) return {};
	++p;
	int exponent = 0;
	if (*p == '+') ++p;
	if (std::from_chars(p, end.ptr, exponent).ec != std::errc()) return {};
	decimals -= exponent;
	for (; decimals < 0; ++decimals) {
		if (n > INT64_MAX / 10) return {};
		n *= 10;
	}
	if (value < 0) n = -n;
	return {n, n, -decimals};
}

static uint64_t commonFactor(const Range &range) {
	if (range.lower != range.upper) return range.divisor;
	return range.lower < 0 ? -uint64_t(range.lower) : uint64_t(range.lower);
}

Range Range::inRadix(int radix) const {
	if (not known() or radix < 2) return {};
	if (offset == 0 or radix == 10) return *this;
	if (offset > 0 or offset == std::numeric_limits<int>::min()) return {};
	if (lower == 0 and upper == 0) return {0, 0};
	Range result = *this;
	result.divisor = commonFactor(*this);
	// Cancel only factors shared by every branch, even when both endpoints are integral.
	int twos = -offset, fives = -offset;
	for (int prime : {2, 5}) {
		int &remaining = prime == 2 ? twos : fives;
		while (remaining and result.divisor % prime == 0) {
			result.lower /= prime;
			result.upper /= prime;
			result.divisor /= prime;
			--remaining;
		}
	}
	result.offset = 0;
	while (twos or fives) {
		int factor = radix;
		while (twos and factor % 2 == 0) { factor /= 2; --twos; }
		while (fives and factor % 5 == 0) { factor /= 5; --fives; }
		if (factor == radix or result.lower < INT64_MIN / factor or result.upper > INT64_MAX / factor) return {};
		result.lower *= factor;
		result.upper *= factor;
		result.divisor *= factor;
		--result.offset;
	}
	return result;
}

Range Range::get(const Operand &arg, const std::vector<Range> &expressions) {
	if (arg.isExpr() and arg.index < expressions.size()) {
		return expressions[arg.index];
	}
	if (not arg.isConst() or not arg.cnst.isValid() or not arg.signature().isUnconstrained()) {
		return {};
	}
	if (arg.cnst.type == Value::REAL) return decimal(arg.cnst.rval);
	if (arg.cnst.type == Value::INT) return {arg.cnst.ival, arg.cnst.ival};
	return {};
}

Range Range::infer(const Operation &op, const std::vector<Range> &expressions) {
	if (not op.signature.isNumeric() or not op.signature.isUnconstrained()
			or not op.signature.isScalar()) {
		return {};
	}
	if ((op.func == Operation::IDENTITY and op.operands.size() == 1)
			or (op.func == Operation::SYNC and op.operands.size() == 2)) {
		return get(op.operands[0], expressions);
	}
	if (op.func == Operation::TERNARY and op.operands.size() == 3) {
		auto a = get(op.operands[1], expressions);
		auto b = get(op.operands[2], expressions);
		if (not a.known() or not b.known()) return {};
		if (a.offset < b.offset) std::swap(a, b);
		// Align both branches to the finer decimal grid before taking the union.
		while (a.offset > b.offset) {
			if (a.lower < INT64_MIN / 10 or a.upper > INT64_MAX / 10) return {};
			if (a.lower != a.upper) a.divisor *= 10;
			a.lower *= 10;
			a.upper *= 10;
			--a.offset;
		}
		return {std::min(a.lower, b.lower), std::max(a.upper, b.upper), a.offset,
			std::gcd(commonFactor(a), commonFactor(b))};
	}
	return {};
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
	if (carry < 0) return 0; // This endpoint lies on the other side of zero.
	while (carry > 0) {
		width = ++position;
		carry /= radix;
	}
	return width;
}

static void addSteps(Powers &terms, int64_t value, int scale, int radix, int64_t position) {
	// Split before scaling so even twice INT64_MIN is safe.
	while (value != 0) {
		terms[position++] += (value % radix) * scale;
		value /= radix;
	}
}

static int64_t intervalWidth(Powers &lower, Powers &upper, int radix, bool sign) {
	if (sign and radix % 2 == 0) {
		lower[0]--;
		upper[0]++;
	}
	return std::max<int64_t>({1, digitCount(lower, radix), digitCount(upper, radix)});
}

static void sizeInput(Signature &arg, Range range) {
	arg.offset = range.offset;
	arg.isSigned = range.lower < 0;
	Powers lower, upper;
	addSteps(lower, range.lower, -2, arg.radix, 0);
	addSteps(upper, range.upper, arg.isSigned ? 2 : 1, arg.radix, 0);
	arg.width = int(intervalWidth(lower, upper, arg.radix, arg.isSigned));
}

static Signature numericInputs(std::vector<Signature> &args, const std::string &name,
		const NumericContext *context, std::vector<Range> *bounds=nullptr) {
	if (args.empty()) {
		internal("", name + " requires operands", __FILE__, __LINE__);
		return Signature(Signature::UNKNOWN);
	}
	auto first = std::find_if(args.begin(), args.end(), [](const Signature &arg) { return arg.isConcrete(); });
	Signature result = first == args.end() ? args.front() : *first;
	bool fixed = std::any_of(args.begin(), args.end(), [](const Signature &arg) {
		return arg.isConcrete() and arg.kind == Signature::REAL;
	});
	Signature::Kind open = Signature::UNKNOWN;
	for (size_t i = 0; i < args.size(); ++i) {
		Signature &arg = args[i];
		if (arg.empty()) {
			internal("", "unresolved " + name + " operand", __FILE__, __LINE__);
			return Signature(Signature::UNKNOWN);
		}
		if (not numericScalar(arg)) {
			error("", name + " requires numeric scalars", __FILE__, __LINE__);
			return Signature(Signature::UNKNOWN);
		}
		if (arg.isUnconstrained()) {
			if (open != Signature::UNKNOWN and arg.kind != open) {
				error("", "incompatible " + name + " operands, use an explicit cast", __FILE__, __LINE__);
				return Signature(Signature::UNKNOWN);
			}
			open = arg.kind;
			if (first == args.end()) continue;
			Range range;
			if (context and i < context->operands.size()) {
				range = Range::get(context->operands[i], context->ranges).inRadix(first->radix);
			}
			if (not range.known() or (open == Signature::REAL and not fixed)) {
				error("", "cannot infer a finite encoding for " + name + ", use an explicit cast", __FILE__, __LINE__);
				return Signature(Signature::UNKNOWN);
			}
			arg.radix = first->radix;
			sizeInput(arg, range);
			if (bounds) {
				if (bounds->empty()) bounds->resize(args.size());
				(*bounds)[i] = range;
			}
		} else if (not arg.hasNumericEncoding()) {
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

static Signature sumType(std::vector<Signature> &args, bool subtract, const NumericContext *context) {
	const std::string name = subtract ? "subtraction" : "addition";
	std::vector<Range> bounds;
	Signature result = numericInputs(args, name, context, &bounds);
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
		if (arg.isUnconstrained()) {
			addSteps(negative, bounds[i].lower, -2, arg.radix, start);
			addSteps(positive, bounds[i].upper, result.isSigned ? 2 : 1, arg.radix, start);
		} else if (arg.isSigned) {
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
	int64_t width = intervalWidth(lower, upper, result.radix, result.isSigned);
	if (width > std::numeric_limits<int>::max()) {
		error("", name + " result width exceeds the supported range", __FILE__, __LINE__);
		return Signature(Signature::UNKNOWN);
	}
	result.width = int(width);
	result.id = -1;
	return result;
}

Signature add(std::vector<Signature> args, const NumericContext *context) {
	return sumType(args, false, context);
}

Signature subtract(std::vector<Signature> args, const NumericContext *context) {
	return sumType(args, true, context);
}

Signature multiply(std::vector<Signature> args, const NumericContext *context) {
	Signature result = numericInputs(args, "multiplication", context);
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

Signature divide(std::vector<Signature> args, const NumericContext *context) {
	if (args.size() != 2) {
		internal("", "division requires two operands", __FILE__, __LINE__);
		return Signature(Signature::UNKNOWN);
	}
	Signature result = numericInputs(args, "division", context);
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

Signature remainder(std::vector<Signature> args, const NumericContext *context) {
	if (args.size() != 2) {
		internal("", "remainder requires two operands", __FILE__, __LINE__);
		return Signature(Signature::UNKNOWN);
	}
	Signature result = numericInputs(args, "remainder", context);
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
