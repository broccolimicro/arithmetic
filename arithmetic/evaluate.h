#pragma once

#include "operation_set.h"

namespace arithmetic {

ValRef evaluate(ConstOperationSet expr, Operand top, State values, TypeSet types=TypeSet(), Caller caller=Caller());
vector<ValRef> evaluate(ConstOperationSet expr, const vector<Operand> &roots, State values, TypeSet types=TypeSet(), Caller caller=Caller());
Value evaluateConstExpr(ConstOperationSet expr, Operand top, TypeSet types=TypeSet(), CallerConstExpr caller=CallerConstExpr());

}
