#pragma once

#include "expression.h"

namespace arithmetic {

// Check and fold reachable operations in dependency order. Supply all live roots.
std::vector<Signature> checkTypes(OperationSet operations, std::vector<Operand> &roots,
	const std::vector<Signature> &variables, TypeSet types=TypeSet(), CallerConstExpr caller=CallerConstExpr());
Signature checkTypes(Expression &expression, const std::vector<Signature> &variables, TypeSet types=TypeSet(), CallerConstExpr caller=CallerConstExpr());

// Check one use of an inferred root against a concrete data type.
Signature checkRoot(OperationSet operations, Operand &root, Signature inferred, Signature target, TypeSet types=TypeSet());

}
