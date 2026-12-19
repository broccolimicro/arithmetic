#pragma once

#include "value.h"

namespace arithmetic {

struct Operand;
struct Operation;

// Inclusive step counts scaled by radix^offset. Producer ranges use
// decimal until a consumer supplies its concrete radix.
struct Range {
	int64_t lower = 1;
	int64_t upper = 0;
	int offset = 0;
	// Common factor of all possible step counts, including interior choices.
	uint64_t divisor = 1;

	bool known() const;
	static Range decimal(double value);
	Range inRadix(int radix) const;
	static Range get(const Operand &arg, const std::vector<Range> &expressions);
	static Range infer(const Operation &op, const std::vector<Range> &expressions);
};

// Only graph checking has remapped literal payloads and producer bounds.
struct NumericContext {
	const std::vector<Operand> &operands;
	const std::vector<Range> &ranges;
};

bool numericScalar(const Signature &sig);

// Convert a validated numeric constant at an implicit use and diagnose known loss.
void bindNumeric(Value &value, const Signature &target);

// Floor to the encoding grid and wrap in radix complement. No registry or diagnostics.
Value convertNumeric(Value value, const Signature &target);

// Preserve unchanged types. New encodings have id -1 until the operation resolves them.
Signature add(std::vector<Signature> args, const NumericContext *context=nullptr);
Signature subtract(std::vector<Signature> args, const NumericContext *context=nullptr);
Signature multiply(std::vector<Signature> args, const NumericContext *context=nullptr);
Signature divide(std::vector<Signature> args, const NumericContext *context=nullptr);
Signature remainder(std::vector<Signature> args, const NumericContext *context=nullptr);
Signature negation(Signature receiver);
Signature inv(Signature receiver);

}
