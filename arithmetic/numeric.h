#pragma once

#include "value.h"

namespace arithmetic {

class TypeSet;

bool numericScalar(const Signature &sig);

// Convert a validated numeric constant at an implicit use and diagnose known loss.
void bindNumeric(Value &value, const Signature &target);

// Floor to the encoding grid and wrap in radix complement. No registry or diagnostics.
Value convertNumeric(Value value, const Signature &target);

Signature add(const std::vector<Signature> &args, TypeSet types);
Signature subtract(const std::vector<Signature> &args, TypeSet types);
Signature multiply(const std::vector<Signature> &args, TypeSet types);
Signature negation(Signature receiver, TypeSet types);

}
