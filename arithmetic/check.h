#pragma once

#include "expression.h"

namespace arithmetic {

// Inclusive bounds for unconstrained numbers during one checker traversal.
struct Range {
	double lower = 1;
	double upper = 0;

	bool known() const;
	static Range get(const Operand &arg, const std::vector<Range> &expressions);
	static Range infer(const Operation &op, const std::vector<Range> &expressions);
};

// Check and fold reachable operations in dependency order. Supply all live roots.
// Parameters share variable UIDs. UNDEF slots leave runtime variables unbound.
std::vector<Signature> checkTypes(OperationSet operations, std::vector<Operand> &roots,
	const std::vector<Signature> &variables, TypeSet types=TypeSet(), CallerConstExpr caller=CallerConstExpr(),
	const State &parameters=State());
Signature checkTypes(Expression &expression, const std::vector<Signature> &variables,
	TypeSet types=TypeSet(), CallerConstExpr caller=CallerConstExpr(),
	const State &parameters=State());

// Check one use of an inferred root against a concrete data type.
Signature checkRoot(OperationSet operations, Operand &root, Signature inferred, Signature target, TypeSet types=TypeSet());

}
