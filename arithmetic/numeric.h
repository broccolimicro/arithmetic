#pragma once

#include "value.h"

namespace arithmetic {

bool numericScalar(const Signature &sig);

// Convert a validated numeric constant at an implicit use and diagnose known loss.
void bindNumeric(Value &value, const Signature &target);

// Floor to the encoding grid and wrap in radix complement. No registry or diagnostics.
Value convertNumeric(Value value, const Signature &target);

// Preserve unchanged types. New encodings have id -1 until the operation resolves them.
Signature add(const std::vector<Signature> &args);
Signature subtract(const std::vector<Signature> &args);
Signature multiply(const std::vector<Signature> &args);
Signature divide(const std::vector<Signature> &args);
Signature remainder(const std::vector<Signature> &args);
Signature negation(Signature receiver);
Signature inv(Signature receiver);

}
