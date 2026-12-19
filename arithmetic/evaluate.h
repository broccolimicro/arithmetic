#pragma once

#include "operation_set.h"

namespace arithmetic {

// Attach checked output signatures to a host result. A malformed tuple fails the call.
bool applyCallSignature(Value &value, const Signature &output);

ValRef evaluate(ConstOperationSet expr, Operand top, State values, TypeSet types=TypeSet(), Caller caller=Caller());
vector<ValRef> evaluate(ConstOperationSet expr, const vector<Operand> &roots, State values, TypeSet types=TypeSet(), Caller caller=Caller());
Value evaluateConstExpr(ConstOperationSet expr, Operand top, TypeSet types=TypeSet(), CallerConstExpr caller=CallerConstExpr());

}
