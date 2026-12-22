#include "type_fixtures.h"

namespace arithmetic_test {

TEST_F(ArithmeticRegistry, SyncGatesOnlyValidityAcrossBothPhases) {
	Signature number = numeric(Signature::INTEGER, 8);
	Signature wire(Signature::WIRE, wireId);
	Expression expr = sync(Expression::varOf(0), Expression::varOf(1));
	ASSERT_TRUE(checkTypes(expr, {number, wire}, *this) == number);
	EXPECT_EQ(expr.getExpr(expr.top.index)->format({"x", "g"}), "sync(x,g)");
	for (Value gate : {Value::gnd(), Value::vdd(), Value::gnd(), Value::U(), Value::X()}) {
		State state(0, Value::intOf(7));
		state.push_back(gate);
		ValRef result = evaluate(expr, expr.top, state);
		Value folded = Operation::evaluateConstExpr(Operation::SYNC, {state.values[0], gate});
		EXPECT_TRUE(result.ref.isUndef());
		EXPECT_TRUE(result.val.signature == number);
		for (auto &value : {result.val, folded}) {
			EXPECT_EQ(value.type, Value::INT);
			EXPECT_EQ(value.ival, 7);
			EXPECT_EQ(value.state, gate.state);
		}
		EXPECT_EQ(sync(gate, Value::vdd()).state, gate.state);
	}
}

TEST_F(ArithmeticRegistry, SyncRetainsNestedDependenciesAndOperandOrder) {
	Expression g = Expression::varOf(0), h = Expression::varOf(1);
	Expression expr = sync(sync(Expression::intOf(0), g), h);
	Signature wire(Signature::WIRE, wireId);
	for (int pass = 0; pass < 2; ++pass) {
		if (pass) expr.tidy();
		ASSERT_TRUE(checkTypes(expr, {wire, wire}, *this) == Signature(Signature::INTEGER));
		ASSERT_TRUE(expr.top.isExpr());
		auto outer = expr.getExpr(expr.top.index);
		ASSERT_EQ(outer->func, Operation::SYNC);
		ASSERT_EQ(outer->operands.size(), 2u);
		ASSERT_TRUE(outer->operands[0].isExpr());
		EXPECT_EQ(expr.getExpr(outer->operands[0].index)->func, Operation::SYNC);
		for (Value first : {Value::gnd(), Value::vdd()}) {
			for (Value second : {Value::gnd(), Value::vdd()}) {
				State state(0, first);
				state.push_back(second);
				Value result = evaluate(expr, expr.top, state).val;
				EXPECT_EQ(result.type, Value::INT);
				EXPECT_EQ(result.ival, 0);
				EXPECT_EQ(result.state, (first & second).state);
			}
		}
	}
}

TEST(Synchronization, FoldsValidityAndDistinguishesBooleanPredicates) {
	Expression data = Expression::intOf(7), flag = Expression::boolOf(false);
	Expression valid = sync(data, flag), blocked = sync(data, isTrue(flag));
	for (Expression *expr : {&valid, &blocked}) {
		ASSERT_TRUE(checkTypes(*expr, {}) == Signature(Signature::INTEGER));
		ASSERT_TRUE(expr->top.isConst());
		EXPECT_EQ(expr->top.cnst.ival, 7);
	}
	EXPECT_TRUE(valid.top.cnst.isValid());
	EXPECT_TRUE(blocked.top.cnst.isNeutral());
	Expression inverted = ~sync(Expression::vdd(), Expression::gnd());
	inverted.tidy();
	EXPECT_TRUE(evaluate(inverted, inverted.top, State()).val.isValid());
}

TEST(Synchronization, AggregateGateSurvivesValidityReadsWithoutChangingMembers) {
	for (Value data : {Value::arrOf({7, Value::gnd()}), Value::structOf("Pair", {7, Value::gnd()})}) {
		EXPECT_TRUE(wireOf(data).isValid());
		for (Value gate : {Value::gnd(), Value::U(), Value::X(), Value::vdd()}) {
			Value result = sync(data, gate);
			EXPECT_EQ(isValid(result).state, gate.state);
			EXPECT_EQ(sync(Value::vdd(), result).state, gate.state);
			ASSERT_EQ(result.arr.size(), 2u);
			EXPECT_TRUE(sameData(result.arr[0], Value::intOf(7)));
			EXPECT_TRUE(result.arr[1].isNeutral());
		}
	}
}

TEST(Synchronization, RequiresTwoDataOperands) {
	Signature number(Signature::INTEGER), term(Signature::TERM, 7);
	EXPECT_TRUE(Operation::getSignature(Operation::SYNC, {number}).empty());
	EXPECT_FALSE(is_clean());
	flag_internal(-1);
	for (auto args : {vector<Signature>{number, term}, vector<Signature>{term, number}}) {
		EXPECT_TRUE(Operation::getSignature(Operation::SYNC, args).empty());
		EXPECT_FALSE(is_clean());
		flag_errors(-1);
		ASSERT_TRUE(is_clean());
	}
}


TEST_F(ArithmeticRegistry, UnaryComputationsPreserveValuesWithoutExposingStorage) {
	Signature flag(Signature::BOOL, boolId), wire(Signature::WIRE, wireId);
	for (auto func : {Operation::WIRE_AND, Operation::WIRE_OR, Operation::WIRE_XOR,
			Operation::BOOLEAN_AND, Operation::BOOLEAN_OR, Operation::BOOLEAN_XOR,
			Operation::ADD, Operation::SUBTRACT, Operation::MULTIPLY, Operation::CAST, Operation::IDENTITY}) {
		SCOPED_TRACE(func);
		bool boolean = func == Operation::BOOLEAN_AND or func == Operation::BOOLEAN_OR
			or func == Operation::BOOLEAN_XOR or func == Operation::CAST;
		bool gate = func == Operation::WIRE_AND or func == Operation::WIRE_OR or func == Operation::WIRE_XOR;
		Signature element = boolean ? flag : numeric(Signature::INTEGER, 8);
		Signature matrix = element;
		matrix.bounds = {1, 1};
		Expression row(Operation::INDEX, vector<Operand>{Operand::varOf(0), Operand::intOf(0)});
		Expression x(Operation::INDEX, vector<Expression>{row, Expression::intOf(0)});
		Expression expr = func == Operation::CAST ? cast("bool", x) : Expression(func, vector<Expression>{x});
		Signature expected = gate ? wire : element;
		for (int pass = 0; pass < 2; ++pass) {
			if (pass) expr.tidy();
			ASSERT_TRUE(checkTypes(expr, {matrix}, *this) == expected);
			auto type = boolean ? Value::BOOL : Value::INT;
			for (Value v : {boolean ? Value::boolOf(false) : Value::intOf(7),
					Value::gnd(type), Value::U(type), Value::X(type)}) {
				State state(0, Value::arrOf({Value::arrOf({v})}));
				ValRef result = evaluate(expr, expr.top, state);
				EXPECT_TRUE(result.val.signature == expected);
				EXPECT_TRUE(sameData(result.val, gate ? wireOf(v) : v));
				EXPECT_EQ(result.ref.isUndef(), func != Operation::IDENTITY);
				if (func == Operation::IDENTITY) {
					EXPECT_TRUE(sameData(state.get(result.ref), v));
				}
			}
		}
	}
	EXPECT_TRUE(is_clean());
}

TEST_F(ArithmeticType, ChecksBareScalarExpressionsWithoutRegistryLookup) {
	Expression integer = Expression::intOf(3);
	Expression real = Expression::realOf(3.0);
	Expression flag = Expression::boolOf(false);
	Expression wire = Expression::gnd();
	EXPECT_TRUE(arithmetic::checkTypes(integer, {}) == Signature(Signature::INTEGER));
	EXPECT_TRUE(arithmetic::checkTypes(real, {}) == Signature(Signature::REAL));
	EXPECT_TRUE(arithmetic::checkTypes(flag, {}, *this) == Signature(Signature::BOOL));
	EXPECT_TRUE(arithmetic::checkTypes(wire, {}, *this) == Signature(Signature::WIRE));
	EXPECT_TRUE(lookups.empty());
	EXPECT_TRUE(is_clean());
}

TEST(OperandTyping, UsesSeparateVariableAndExpressionIndices) {
	vector<Signature> variables = {{Signature::TYPE, 7}};
	vector<Signature> expressions = {{Signature::INTEGER}, {Signature::TYPE, 9, {4, 0}}};
	EXPECT_TRUE(Operand::varOf(0).getSignature(variables, expressions) == variables[0]);
	EXPECT_TRUE(Operand::exprOf(0).getSignature(variables, expressions) == expressions[0]);
	EXPECT_TRUE(Operand::exprOf(1).getSignature(variables, expressions) == expressions[1]);
	EXPECT_TRUE(Operand::vdd().getSignature() == Signature(Signature::WIRE));
	EXPECT_TRUE(is_clean());
}

TEST(OperandTyping, DistinguishesFailedAndMissingExpressionResults) {
	vector<Signature> expressions = {{Signature::UNKNOWN}};
	EXPECT_TRUE(Operand::exprOf(0).getSignature({}, expressions).empty());
	EXPECT_TRUE(is_clean());
	EXPECT_TRUE(Operand::exprOf(1).getSignature({}, expressions).empty());
	EXPECT_FALSE(is_clean());
	flag_internal(-1);
	EXPECT_TRUE(is_clean());
}

TEST(OperationTyping, IdentityPreservesCompleteSignatures) {
	for (Signature input : {Signature(Signature::TYPE, 7, {4, 0}), Signature(Signature::TERM, 9),
			Signature(Signature::INTEGER), Signature(Signature::REAL),
			Signature(Signature::BOOL), Signature(Signature::WIRE)}) {
		EXPECT_TRUE(Operation::getSignature(Operation::IDENTITY, {input}) == input);
	}
	EXPECT_TRUE(is_clean());
}

TEST(OperationTyping, IdentityReadsEachOperandSource) {
	vector<Signature> variables = {{Signature::TERM, 3}};
	vector<Signature> expressions = {{Signature::TYPE, 7, {2, 4}}};
	Operation variable(Operand::varOf(0));
	Operation expression(Operand::exprOf(0));
	Operation literal(Operand::intOf(42));
	EXPECT_TRUE(variable.getSignature(variables, expressions) == variables[0]);
	EXPECT_TRUE(expression.getSignature(variables, expressions) == expressions[0]);
	EXPECT_TRUE(literal.getSignature(variables, expressions) == Signature(Signature::INTEGER));
	EXPECT_TRUE(is_clean());
}

TEST(OperationTyping, IdentityRejectsInvalidArity) {
	Signature flag(Signature::BOOL);
	for (auto args : {vector<Signature>{}, vector<Signature>{flag, flag}}) {
		EXPECT_TRUE(Operation::getSignature(Operation::IDENTITY, args).empty());
		EXPECT_FALSE(is_clean());
		flag_internal(-1);
		ASSERT_TRUE(is_clean());
	}
}

TEST(OperationTyping, IdentityPropagatesFailureWithoutRepeatingDiagnostics) {
	vector<Signature> variables;
	vector<Signature> expressions = {{Signature::UNKNOWN}};
	Operation failed(Operand::exprOf(0));
	EXPECT_TRUE(failed.getSignature(variables, expressions).empty());
	EXPECT_TRUE(is_clean());
	Operation missing(Operand::varOf(0));
	EXPECT_TRUE(missing.getSignature(variables, expressions).empty());
	EXPECT_FALSE(is_clean());
	flag_internal(-1);
	EXPECT_TRUE(is_clean());
}

TEST(OperationTyping, WireOperationsCheckArityAndPreserveConstantResults) {
	Signature number(Signature::INTEGER);
	Signature wire(Signature::WIRE);
	for (auto func : {Operation::VALIDITY, Operation::WIRE_NOT, Operation::WIRE_AND,
			Operation::WIRE_OR, Operation::WIRE_XOR}) {
		EXPECT_TRUE(Operation::getSignature(func, {number}) == wire);
		EXPECT_TRUE(Operation::getSignature(func, {}).empty());
		EXPECT_FALSE(is_clean());
		flag_internal(-1);
		ASSERT_TRUE(is_clean());
		if (func == Operation::VALIDITY or func == Operation::WIRE_NOT) {
			EXPECT_TRUE(Operation::getSignature(func, {number, wire}).empty());
			EXPECT_FALSE(is_clean());
			flag_internal(-1);
		} else {
			EXPECT_TRUE(Operation::getSignature(func, {number, wire, Signature(Signature::BOOL)}) == wire);
		}
		ASSERT_TRUE(is_clean());
	}
}

TEST_F(ArithmeticType, TraversesMixedWireGatesWithSharedInputs) {
	SimpleOperationSet ops;
	Operand valid = ops.pushExpr(Operation(Operation::VALIDITY, {Operand::varOf(0)}));
	Operand inverted = ops.pushExpr(Operation(Operation::WIRE_NOT, {valid}));
	Operand constants = ops.pushExpr(Operation(Operation::WIRE_AND, {Operand::intOf(2), Operand::gnd()}));
	Operand mixed = ops.pushExpr(Operation(Operation::WIRE_OR, {constants, inverted, valid}));
	Operand result = ops.pushExpr(Operation(Operation::WIRE_XOR, {valid, mixed}));
	vector<Operand> roots = {result, constants, valid, inverted, mixed};
	auto signatures = arithmetic::checkTypes(ops, roots, {{Signature::TYPE, 42, {3}}}, *this);
	ASSERT_EQ(signatures.size(), roots.size());
	EXPECT_TRUE(signatures[1] == Signature(Signature::WIRE));
	for (size_t i : {0, 2, 3, 4}) {
		expectSignature(signatures[i], "wire");
	}
	EXPECT_EQ(lookups.size(), 4u);
	EXPECT_TRUE(is_clean());
}

TEST(RootTyping, WireGatesPropagateOneTermDiagnosticThroughSharedBranches) {
	SimpleOperationSet ops;
	Operand failed = ops.pushExpr(Operation(Operation::WIRE_AND, {Operand::vdd(), Operand::varOf(0)}));
	Operand left = ops.pushExpr(Operation(Operation::WIRE_NOT, {failed}));
	Operand right = ops.pushExpr(Operation(Operation::WIRE_OR, {Operand::gnd(), failed}));
	Operand parent = ops.pushExpr(Operation(Operation::WIRE_XOR, {left, right}));
	vector<Operand> roots = {parent, failed};
	auto results = checkTypes(ops, roots, {{Signature::TERM, 7}});
	ASSERT_EQ(results.size(), roots.size());
	EXPECT_TRUE(results[0].empty());
	EXPECT_TRUE(results[1].empty());
	EXPECT_FALSE(is_clean());
	flag_errors(-1);
	EXPECT_TRUE(is_clean());
}

TEST(RootTyping, FoldsNestedConstantsIntoTheExpressionRoot) {
	Expression expr;
	Operand literal = expr.pushExpr(Operation(Operand::boolOf(false)));
	Operand inverted = expr.pushExpr(Operation(Operation::BOOLEAN_NOT, {literal}));
	Operand valid = expr.pushExpr(Operation(Operation::VALIDITY, {inverted}));
	expr.top = expr.pushExpr(Operation(Operation::WIRE_NOT, {valid}));
	EXPECT_TRUE(checkTypes(expr, {}) == Signature(Signature::WIRE));
	EXPECT_TRUE(expr.top == Operand::gnd());
	EXPECT_EQ(expr.size(), 0u);
	EXPECT_TRUE(checkTypes(expr, {}) == Signature(Signature::WIRE));
	EXPECT_TRUE(is_clean());
}

TEST(RootTyping, KeepsFoldedDependenciesOfUncheckedOperations) {
	SimpleOperationSet ops;
	Operand literal = ops.pushExpr(Operation(Operand::boolOf(true)));
	Operand child = ops.pushExpr(Operation(Operation::BOOLEAN_NOT, {literal}));
	Operand outside = ops.pushExpr(Operation(child));
	vector<Operand> roots = {child};
	EXPECT_TRUE(checkTypes(ops, roots, {}).front() == Signature(Signature::BOOL));
	EXPECT_TRUE(roots.front() == Operand::boolOf(false));
	ASSERT_NE(ops.getExpr(outside.index), nullptr);
	EXPECT_TRUE(ops.getExpr(outside.index)->operands.front() == child);
	ASSERT_NE(ops.getExpr(child.index), nullptr);
	EXPECT_TRUE(ops.getExpr(child.index)->operands.front() == Operand::boolOf(true));
	EXPECT_TRUE(sameData(evaluate(ops, outside, State()).val, Value::boolOf(false)));
	EXPECT_TRUE(is_clean());
}

TEST(RootTyping, RejectsInvalidConstantsBeforeFoldingAndStillRemapsValidRoots) {
	SimpleOperationSet ops;
	Operand number = ops.pushExpr(Operation(Operand::intOf(1)));
	Operand invalid = ops.pushExpr(Operation(Operation::BOOLEAN_AND, {Operand::boolOf(true), number}));
	Operand valid = ops.pushExpr(Operation(Operation::WIRE_XOR, {Operand::vdd(), Operand::gnd()}));
	vector<Operand> roots = {valid, invalid, number, valid};
	auto results = checkTypes(ops, roots, {});
	ASSERT_EQ(results.size(), 4u);
	EXPECT_TRUE(results[1].empty());
	EXPECT_FALSE(is_clean());
	flag_errors(-1);
	EXPECT_TRUE(is_clean());
	EXPECT_TRUE(roots[0] == Operand::vdd());
	EXPECT_TRUE(roots[1] == invalid);
	EXPECT_TRUE(roots[2] == Operand::intOf(1));
	EXPECT_TRUE(roots[3] == roots[0]);
	ASSERT_NE(ops.getExpr(invalid.index), nullptr);
	EXPECT_NE(ops.getExpr(number.index), nullptr);
}

TEST(RootTyping, TraversesIdentityChainsWithoutChangingTheExpression) {
	Expression expr;
	Operand inner = expr.pushExpr(Operation(Operand::varOf(0)));
	expr.top = expr.pushExpr(Operation(inner));
	Operand original = expr.top;
	for (Signature input : {Signature(Signature::TYPE, 7, {2, 0}), Signature(Signature::TERM, 9)}) {
		EXPECT_TRUE(checkTypes(expr, {input}) == input);
		EXPECT_TRUE(expr.top == original);
		EXPECT_TRUE(expr.getExpr(original.index)->operands.front() == inner);
	}
	EXPECT_TRUE(is_clean());
}

TEST(RootTyping, ChecksOnlyReachableOperationsInDependencyOrder) {
	SimpleOperationSet operations;
	operations.pushExpr(Operation(Operand::varOf(99)));
	Operand outer = operations.pushExpr(Operation(Operand::exprOf(2)));
	Operand shared = operations.pushExpr(Operation(Operand::realOf(2.5)));
	ASSERT_EQ(shared.index, 2u);
	Operand other = operations.pushExpr(Operation(shared));
	vector<Operand> roots = {outer, shared, Operand::vdd(), other, outer};
	for (int pass = 0; pass < 2; ++pass) {
		auto results = checkTypes(operations, roots, {});
		ASSERT_EQ(results.size(), roots.size());
		for (size_t i = 0; i < roots.size(); ++i) {
			EXPECT_TRUE(results[i] == Signature(i == 2 ? Signature::WIRE : Signature::REAL));
		}
		std::reverse(roots.begin(), roots.end());
	}
	EXPECT_TRUE(is_clean());
}

TEST(RootTyping, ReportsSharedFailureOnceAndChecksIndependentRoots) {
	SimpleOperationSet operations;
	Operand failed = operations.pushExpr(Operation(Operand::varOf(0)));
	Operand parent = operations.pushExpr(Operation(failed));
	Operand valid = operations.pushExpr(Operation(Operand::boolOf(true)));
	vector<Operand> roots = {failed, parent, valid, failed};
	auto results = checkTypes(operations, roots, {});
	ASSERT_EQ(results.size(), roots.size());
	EXPECT_TRUE(results[0].empty());
	EXPECT_TRUE(results[1].empty());
	EXPECT_TRUE(results[2] == Signature(Signature::BOOL));
	EXPECT_TRUE(results[3].empty());
	EXPECT_FALSE(is_clean());
	flag_internal(-1);
	EXPECT_TRUE(is_clean());
}

TEST(RootTyping, RejectsMissingAndCyclicDependencies) {
	SimpleOperationSet operations;
	Operand cycle = operations.pushExpr(Operation(Operand::exprOf(0)));
	Operand missing = operations.pushExpr(Operation(Operand::exprOf(2)));
	vector<Operand> roots = {cycle, missing};
	auto results = checkTypes(operations, roots, {});
	ASSERT_EQ(results.size(), roots.size());
	EXPECT_TRUE(results[0].empty());
	EXPECT_TRUE(results[1].empty());
	EXPECT_FALSE(is_clean());
	flag_internal(-2);
	EXPECT_TRUE(is_clean());
}

TEST(RootTyping, PreservesUidSignaturesAndRepeatedRootOrder) {
	vector<Signature> variables = {{Signature::TYPE, 17, {4, 0}}, {Signature::TERM, 3}};
	Expression variable = Expression::varOf(1);
	EXPECT_TRUE(checkTypes(variable, variables) == variables[1]);
	EXPECT_TRUE(variable.top == Operand::varOf(1));
	SimpleOperationSet operations;
	vector<Operand> roots = {variable.top, Operand::intOf(7), Operand::varOf(0), variable.top};
	auto original = roots;
	auto results = checkTypes(operations, roots, variables);
	ASSERT_EQ(results.size(), roots.size());
	EXPECT_TRUE(results[0] == variables[1]);
	EXPECT_TRUE(results[1] == Signature(Signature::INTEGER));
	EXPECT_TRUE(results[2] == variables[0]);
	EXPECT_TRUE(results[3] == variables[1]);
	EXPECT_TRUE(roots == original);
	EXPECT_EQ(operations.size(), 0u);
	roots.clear();
	EXPECT_TRUE(checkTypes(operations, roots, variables).empty());
	EXPECT_TRUE(is_clean());
}

TEST(RootTyping, ReportsInvalidVariablesAndContinuesCheckingRoots) {
	vector<Signature> variables = {{Signature::UNKNOWN}, {Signature::BOOL}, {Signature::TYPE, 7}};
	SimpleOperationSet operations;
	vector<Operand> roots = {Operand::varOf(3), Operand::varOf(0), Operand::varOf(2),
		Operand::varOf(1), Operand::vdd()};
	auto results = checkTypes(operations, roots, variables);
	ASSERT_EQ(results.size(), roots.size());
	EXPECT_TRUE(results[0].empty());
	EXPECT_TRUE(results[1].empty());
	EXPECT_TRUE(results[2] == variables[2]);
	EXPECT_TRUE(results[3].empty());
	EXPECT_TRUE(results[4] == Signature(Signature::WIRE));
	EXPECT_FALSE(is_clean());
	flag_internal(-3);
	EXPECT_TRUE(is_clean());
}

TEST(RootTyping, FoldsMatchingNumericEqualityWithoutRegistry) {
	Expression one = Expression::intOf(1);
	for (Expression expr : {one == one, Expression::realOf(2.5) != Expression::realOf(1.0)}) {
		Signature result = checkTypes(expr, {});
		ASSERT_FALSE(result.empty());
		EXPECT_TRUE(result == Signature(Signature::BOOL));
		EXPECT_TRUE(expr.top == Operand::boolOf(true));
		EXPECT_EQ(expr.size(), 0u);
	}
	EXPECT_TRUE(is_clean());
}

TEST(RootTyping, RejectsMixedNumericConstantsBeforeFolding) {
	for (auto op : {Operation::ADD, Operation::SUBTRACT, Operation::MULTIPLY, Operation::INTDIV,
			Operation::INTMOD, Operation::EQUAL, Operation::NOT_EQUAL}) {
		for (bool reverse : {false, true}) {
			SCOPED_TRACE(testing::Message() << "operation " << op << ", reverse " << reverse);
			vector<Operand> args = {Operand::intOf(1), Operand::realOf(1.0)};
			if (reverse) {
				std::swap(args[0], args[1]);
			}
			Expression expr(op, args);
			EXPECT_TRUE(checkTypes(expr, {}).empty());
			EXPECT_TRUE(expr.top.isExpr());
			EXPECT_FALSE(is_clean());
			flag_errors(-1);
			ASSERT_TRUE(is_clean());
		}
	}
}

TEST(RootTyping, TidyPreservesMixedNumericPairsExceptForWireValidity) {
	for (auto op : {Operation::ADD, Operation::SUBTRACT, Operation::MULTIPLY, Operation::INTDIV,
			Operation::INTMOD, Operation::EQUAL, Operation::NOT_EQUAL, Operation::LESS,
			Operation::LESS_EQUAL, Operation::GREATER, Operation::GREATER_EQUAL}) {
		for (bool reverse : {false, true}) {
			SCOPED_TRACE(testing::Message() << "operation " << op << ", reverse " << reverse);
			vector<Operand> args = {Operand::intOf(1), Operand::realOf(2.5)};
			if (reverse) std::swap(args[0], args[1]);
			Expression expr(op, args);
			expr.tidy();
			ASSERT_TRUE(is_clean());
			ASSERT_TRUE(expr.top.isExpr());
			EXPECT_TRUE(expr.getExpr(expr.top.index)->operands == args);
		}
	}
	Expression wire(Operation::WIRE_AND, vector<Operand>{Operand::intOf(1), Operand::realOf(2.5)});
	wire.tidy();
	EXPECT_TRUE(wire.top == Operand::vdd());
	EXPECT_TRUE(is_clean());
}

TEST_F(BooleanTyping, ChecksEqualityWithSharedConstantInEitherTraversalOrder) {
	Signature x = fixedSignature(8).evaluate({}, *this);
	Signature y = fixedSignature(16).evaluate({}, *this);
	Signature flag(Signature::BOOL, boolId);
	for (bool reverse : {false, true}) {
		SimpleOperationSet ops;
		Operand sum = ops.pushExpr(Operation(Operation::ADD, {Operand::intOf(1), Operand::intOf(2)}));
		Operand a = ops.pushExpr(Operation(Operation::EQUAL, {Operand::varOf(0), sum}));
		Operand b = ops.pushExpr(Operation(Operation::NOT_EQUAL, {sum, Operand::varOf(1)}));
		vector<Operand> roots = reverse ? vector<Operand>{b, sum, a} : vector<Operand>{a, sum, b};
		auto results = arithmetic::checkTypes(ops, roots, {x, y}, *this);
		ASSERT_EQ(results.size(), 3u);
		ASSERT_FALSE(results[0].empty());
		ASSERT_FALSE(results[2].empty());
		EXPECT_TRUE(results[0] == flag);
		EXPECT_TRUE(results[2] == flag);
		EXPECT_TRUE(results[1] == Signature(Signature::INTEGER));
		EXPECT_TRUE(roots[1] == Operand::intOf(3));
		EXPECT_EQ(ops.getExpr(sum.index), nullptr);
		ASSERT_NE(ops.getExpr(a.index), nullptr);
		ASSERT_NE(ops.getExpr(b.index), nullptr);
		EXPECT_TRUE(ops.getExpr(a.index)->operands[1].cnst.signature == x);
		EXPECT_TRUE(ops.getExpr(b.index)->operands[0].cnst.signature == y);
		EXPECT_TRUE(arithmetic::checkTypes(ops, roots, {x, y}, *this) == results);
		State inputs(0, Value::realOf(3.0));
		inputs.push_back(Value::intOf(4));
		EXPECT_TRUE(evaluate(ops, a, inputs).val.isTrue());
		EXPECT_TRUE(evaluate(ops, b, inputs).val.isTrue());
	}
	EXPECT_TRUE(is_clean());
}

struct RuntimeBinding : BooleanTyping {
	vector<Signature> termInputs(int) const { return {}; }
	vector<Signature> termOutputs(int id) const {
		EXPECT_EQ(id, 81);
		return {{Signature::BOOL, boolId}};
	}

	int executions = 0;
	ValRef evaluateCall(int id, vector<ValRef> args) {
		EXPECT_EQ(id, 81);
		EXPECT_TRUE(args.empty());
		++executions;
		return Value::boolOf(true);
	}

	Operand runtimeChoice(SimpleOperationSet &ops) {
		Operand flag = ops.pushExpr(Operation(Operation::CALL, {Value::termOf("flag", 81)}));
		return ops.pushExpr(Operation(Operation::TERNARY, {flag, Operand::intOf(200), Operand::intOf(1)}));
	}
};

TEST_F(RuntimeBinding, ChecksEachRootUseIndependently) {
	Signature narrow = fixedSignature(8).evaluate({}, *this);
	Signature wide = fixedSignature(16).evaluate({}, *this);
	SimpleOperationSet ops;
	Operand source = runtimeChoice(ops);
	vector<Operand> roots = {source, source, source};
	auto inferred = checkTypes(ops, roots, {}, *this);
	EXPECT_TRUE(checkRoot(ops, roots[0], inferred[0], narrow) == narrow);
	EXPECT_TRUE(checkRoot(ops, roots[1], inferred[1], wide) == wide);
	EXPECT_TRUE(roots[2] == source);
	vector<Signature> expected = {narrow, wide, Signature(Signature::INTEGER)};
	EXPECT_TRUE(checkTypes(ops, roots, {}, *this) == expected);
	EXPECT_TRUE(checkRoot(ops, roots[0], narrow, narrow) == narrow);
	ASSERT_EQ(ops.size(), 4u);
	for (int i : {0, 1}) {
		ASSERT_TRUE(roots[i].isExpr());
		EXPECT_TRUE(ops.getExpr(roots[i].index)->operands.back() == source);
		EXPECT_TRUE(sameData(evaluate(ops, roots[i], State(), TypeSet(), *this).val, Value::intOf(i ? 200 : -56)));
	}
	expectFailure(checkRoot(ops, roots[2], inferred[2], {Signature::BOOL, boolId}), true);
	EXPECT_TRUE(roots[2] == source);
	EXPECT_EQ(ops.size(), 4u);
	EXPECT_TRUE(is_clean());
}

TEST_F(RuntimeBinding, BindsLiteralAndPreservesExactReferences) {
	SimpleOperationSet ops;
	Signature fixed = fixedSignature(8).evaluate({}, *this);
	Operand literal = Operand::intOf(3);
	Operand copy = literal;
	EXPECT_TRUE(checkRoot(ops, copy, Signature::INTEGER, fixed) == fixed);
	EXPECT_TRUE(copy.cnst.signature == fixed);
	EXPECT_TRUE(literal.cnst.signature.empty());
	vector<Operand> roots = {copy};
	EXPECT_TRUE(checkTypes(ops, roots, {}).front() == fixed);
	Operand variable = Operand::varOf(0);
	fixed.bounds = {2, 3};
	EXPECT_TRUE(checkRoot(ops, variable, fixed, fixed) == fixed);
	EXPECT_EQ(variable.signature().bounds, fixed.bounds);
	Signature wrong = fixed;
	wrong.bounds = {3, 2};
	expectFailure(checkRoot(ops, variable, fixed, wrong), true);
	expectFailure(checkRoot(ops, variable, Signature::UNKNOWN, fixed), false);
	expectFailure(checkRoot(ops, variable, fixed, Signature::INTEGER), false);
	EXPECT_TRUE(variable == Operand::varOf(0));
	EXPECT_EQ(ops.size(), 0u);
	EXPECT_TRUE(is_clean());
}

TEST_F(RuntimeBinding, ConvertsSharedChoiceOnlyAtConsumers) {
	Signature narrow = fixedSignature(8).evaluate({}, *this);
	Signature wide = fixedSignature(16).evaluate({}, *this);
	for (bool reverse : {false, true}) {
		SimpleOperationSet ops;
		Operand source = runtimeChoice(ops);
		Operand a = ops.pushExpr(Operation(Operation::EQUAL, {source, Operand::varOf(0)}));
		Operand b = ops.pushExpr(Operation(Operation::NOT_EQUAL, {Operand::varOf(1), source}));
		Operand both = ops.pushExpr(Operation(Operation::BOOLEAN_AND, {a, b}));
		Operand array = ops.pushExpr(Operation(Operation::ARRAY, {Value::typeOf("fixed", narrow), source, source}));
		vector<Operand> roots = reverse ? vector<Operand>{array, source, both} : vector<Operand>{both, source, array};
		vector<Signature> vars = {narrow, wide};
		auto results = checkTypes(ops, roots, vars, *this);
		EXPECT_TRUE(results[1] == Signature(Signature::INTEGER));
		EXPECT_TRUE(roots[1] == source);
		ASSERT_EQ(ops.size(), 10u);
		auto checkCast = [&](Operand consumer, size_t pos, Signature target) {
			Operand edge = ops.getExpr(consumer.index)->operands.at(pos);
			ASSERT_TRUE(edge.isExpr());
			const Operation *conversion = ops.getExpr(edge.index);
			ASSERT_NE(conversion, nullptr);
			ASSERT_EQ(conversion->func, Operation::CAST);
			ASSERT_EQ(conversion->operands.size(), 2u);
			EXPECT_TRUE(conversion->operands.front().cnst.signature == target);
			EXPECT_TRUE(edge.cnst.signature.empty());
			EXPECT_TRUE(conversion->signature == target);
			EXPECT_TRUE(edge.signature(ops) == target);
			EXPECT_EQ(conversion->operands.back().signature(ops).kind, Signature::INTEGER);
			EXPECT_TRUE(conversion->operands.back().signature(ops).isUnconstrained());
			EXPECT_TRUE(conversion->operands.back() == source);
		};
		checkCast(a, 0, narrow);
		checkCast(b, 1, wide);
		checkCast(array, 1, narrow);
		checkCast(array, 2, narrow);
		EXPECT_TRUE(checkTypes(ops, roots, vars, *this) == results);
		EXPECT_EQ(ops.size(), 10u);
		auto mapping = tidy(ops, roots);
		roots = mapping.map(roots);
		EXPECT_TRUE(checkTypes(ops, roots, vars, *this) == results);
		both = mapping.map(both);
		array = mapping.map(array);
		State inputs(0, Value::intOf(-56));
		inputs.push_back(Value::intOf(-56));
		executions = 0;
		EXPECT_TRUE(evaluate(ops, both, inputs, TypeSet(), *this).val.isTrue());
		EXPECT_EQ(executions, 1);
		EXPECT_TRUE(sameData(evaluate(ops, array, inputs, TypeSet(), *this).val, Value::arrOf({-56, -56})));
		EXPECT_EQ(executions, 2);
	}
	EXPECT_TRUE(is_clean());
}

TEST_F(RuntimeBinding, RejectsIncompatibleUseWithoutInsertingCast) {
	SimpleOperationSet ops;
	Operand source = runtimeChoice(ops);
	Operand comparison = ops.pushExpr(Operation(Operation::EQUAL, {source, Operand::varOf(0)}));
	Signature narrow = fixedSignature(8).evaluate({}, *this);
	Operand array = ops.pushExpr(Operation(Operation::ARRAY,
		{Value::typeOf("fixed", narrow), source, Operand::varOf(0)}));
	for (Operand consumer : {comparison, array}) {
		vector<Operand> roots = {consumer};
		auto results = checkTypes(ops, roots, {{Signature::BOOL, boolId}}, *this);
		expectFailure(results.front(), true);
		EXPECT_EQ(ops.size(), 4u);
	}
}

TEST_F(BooleanTyping, SharesFoldedValueAcrossArrayAndComparison) {
	Signature narrow = fixedSignature(8).evaluate({}, *this);
	Signature wide = fixedSignature(16).evaluate({}, *this);
	SimpleOperationSet ops;
	Operand sum = ops.pushExpr(Operation(Operation::ADD, {Operand::intOf(1), Operand::intOf(2)}));
	Operand array = ops.pushExpr(Operation(Operation::ARRAY, {Value::typeOf("fixed", narrow), sum}));
	Operand comparison = ops.pushExpr(Operation(Operation::NOT_EQUAL, {sum, Operand::varOf(0)}));
	vector<Operand> roots = {array, comparison, sum};
	auto results = arithmetic::checkTypes(ops, roots, {wide}, *this);
	ASSERT_TRUE(roots[0].isConst());
	ASSERT_EQ(roots[0].cnst.arr.size(), 1u);
	EXPECT_TRUE(roots[0].cnst.arr[0].signature == narrow);
	ASSERT_NE(ops.getExpr(comparison.index), nullptr);
	EXPECT_TRUE(ops.getExpr(comparison.index)->operands[0].cnst.signature == wide);
	EXPECT_TRUE(roots[2] == Operand::intOf(3));
	EXPECT_TRUE(roots[2].cnst.signature.empty());
	EXPECT_EQ(roots[2].signature().kind, Signature::INTEGER);
	EXPECT_TRUE(arithmetic::checkTypes(ops, roots, {wide}, *this) == results);
	EXPECT_TRUE(is_clean());
}

TEST_F(BooleanTyping, SortedComparisonsRetainLiteralBindings) {
	Signature word = fixedSignature(8).evaluate({}, *this);
	Signature flag(Signature::BOOL, boolId);
	Operand x = Operand::varOf(0), zero = Operand::intOf(0);
	for (auto func : {Operation::EQUAL, Operation::NOT_EQUAL}) {
		SimpleOperationSet ops;
		vector<Operand> roots = {ops.pushExpr(Operation(func, {x, zero})),
			ops.pushExpr(Operation(func, {zero, x}))};
		auto results = checkTypes(ops, roots, {word}, *this);
		ASSERT_TRUE(results == vector<Signature>({flag, flag}));
		roots = tidy(ops, roots).map(roots);
		ASSERT_TRUE(roots[0] == roots[1]);
		const auto &args = ops.getExpr(roots[0].index)->operands;
		ASSERT_TRUE(args.front().isConst());
		EXPECT_TRUE(args.front().cnst.signature == word);
		EXPECT_TRUE(args.back() == x);
		EXPECT_TRUE(checkTypes(ops, roots, {word}, *this) == results);
	}
}

TEST_F(BooleanTyping, ChecksEqualityAgainstConcreteData) {
	Signature word = fixedSignature(8).evaluate({}, *this);
	Signature flag(Signature::BOOL, boolId);
	Expression x = Expression::varOf(0);
	for (Expression literal : {Expression::intOf(0), Expression::realOf(1.5)}) {
		Expression expr = x == literal;
		Signature result = arithmetic::checkTypes(expr, {word}, *this);
		ASSERT_FALSE(result.empty());
		EXPECT_TRUE(result == flag);
		ASSERT_TRUE(expr.top.isExpr());
		EXPECT_TRUE(expr.getExpr(expr.top.index)->operands[1].cnst.signature == word);
	}
	Expression bits = arithmetic::array(Expression(Value::typeOf("bool", Signature(Signature::BOOL, boolId))), {Expression::boolOf(true)});
	Expression expr = bits != bits;
	Signature result = arithmetic::checkTypes(expr, {}, *this);
	ASSERT_FALSE(result.empty());
	EXPECT_TRUE(result == flag);
	ASSERT_TRUE(expr.top.isConst());
	EXPECT_TRUE(expr.top.cnst.signature == flag);
	EXPECT_TRUE(sameData(expr.top.cnst, Value::boolOf(false)));
	EXPECT_TRUE(arithmetic::checkTypes(expr, {}) == flag);
	EXPECT_TRUE(is_clean());
}

TEST_F(BooleanTyping, RejectsIncompatibleEqualityBeforeEvaluation) {
	Signature x = fixedSignature(8).evaluate({}, *this);
	Signature y = fixedSignature(16).evaluate({}, *this);
	Expression a = Expression::varOf(0);
	Expression b = Expression::varOf(1);
	for (Expression expr : {a == b, a != b}) {
		expectFailure(arithmetic::checkTypes(expr, {x, y}, *this), true);
		expectFailure(arithmetic::checkTypes(expr, {{Signature::INTEGER, SignedInteger}, {Signature::REAL, Real}}, *this), true);
		expectFailure(arithmetic::checkTypes(expr, {{Signature::REAL, x.id, {4}}, {Signature::REAL, x.id, {3}}}, *this), true);
	}
	Expression invalid = a == Expression::intOf(1);
	expectFailure(arithmetic::checkTypes(invalid, {{Signature::BOOL, boolId}}, *this), true);
	Expression parent = invalid != Expression::boolOf(false);
	expectFailure(arithmetic::checkTypes(parent, {{Signature::BOOL, boolId}}, *this), true);
	EXPECT_TRUE(parent.top.isExpr());
}

TEST_F(BooleanTyping, ChecksBothTernaryBranchesBeforeFolding) {
	SimpleOperationSet ops;
	auto select = [&](Operand condition, Operand a, Operand b) {
		return ops.pushExpr(Operation(Operation::TERNARY, {condition, a, b}));
	};
	Operand one = Operand::intOf(1), two = Operand::intOf(2);
	Operand yes = Operand::boolOf(true), no = Operand::boolOf(false);
	vector<Operand> roots = {select(yes, one, two), select(no, one, two),
		select(Operand::varOf(0), Operand::realOf(1), Operand::realOf(2))};
	auto results = checkTypes(ops, roots, {{Signature::BOOL, boolId}}, *this);
	EXPECT_TRUE(roots[0] == one);
	EXPECT_TRUE(roots[1] == two);
	EXPECT_TRUE(roots[2].isExpr());
	EXPECT_TRUE(results[2] == Signature(Signature::REAL));
	for (Operand bad : {select(one, one, two), select(yes, one, Operand::realOf(2)),
			select(no, Operand::realOf(1), two)}) {
		vector<Operand> invalid = {bad};
		expectFailure(checkTypes(ops, invalid, {}, *this).front(), true);
	}
}

TEST_F(BooleanTyping, PropagatesTernaryConditionDuringFoldingAndEvaluation) {
	for (Value flag : {Value::gnd(Value::BOOL), Value::U(Value::BOOL), Value::X(Value::BOOL)}) {
		SimpleOperationSet ops;
		Operand choice = ops.pushExpr(Operation(Operation::TERNARY, {flag, Operand::intOf(1), Operand::intOf(3)}));
		vector<Operand> roots = {choice};
		auto result = checkTypes(ops, roots, {});
		EXPECT_TRUE(result.front() == Signature(Signature::INTEGER));
		ASSERT_TRUE(roots.front().isConst());
		EXPECT_EQ(roots.front().cnst.type, Value::INT);
		EXPECT_EQ(roots.front().cnst.state, flag.state);
		Operand dynamic = ops.pushExpr(Operation(Operation::TERNARY, {Operand::varOf(0), Operand::intOf(1), Operand::intOf(3)}));
		vector<Operand> live = {dynamic};
		ASSERT_TRUE(checkTypes(ops, live, {{Signature::BOOL, boolId}}, *this).front() == result.front());
		Value runtime = evaluate(ops, live.front(), State(0, flag)).val;
		EXPECT_EQ(runtime.type, Value::INT);
		EXPECT_EQ(runtime.state, flag.state);
		Value array = Value::arrOf({1, 2});
		Value selected = Operation::evaluateConstExpr(Operation::TERNARY, {flag, array, array});
		ASSERT_EQ(selected.arr.size(), 2u);
		EXPECT_EQ(selected.arr[1].state, flag.state);
	}
	EXPECT_TRUE(is_clean());
}

TEST_F(RuntimeBinding, BindsOnlyTheOpenTernaryBranch) {
	Signature narrow = fixedSignature(8).evaluate({}, *this);
	SimpleOperationSet ops;
	Operand choice = runtimeChoice(ops);
	Operand flag = Operand::varOf(0), word = Operand::varOf(1);
	Operand a = ops.pushExpr(Operation(Operation::TERNARY, {flag, choice, word}));
	Operand b = ops.pushExpr(Operation(Operation::TERNARY, {flag, word, Operand::intOf(1)}));
	vector<Operand> roots = {a, b};
	vector<Signature> vars = {{Signature::BOOL, boolId}, narrow};
	auto result = checkTypes(ops, roots, vars, *this);
	EXPECT_TRUE(result[0] == narrow);
	EXPECT_TRUE(result[1] == narrow);
	Operand cast = ops.getExpr(a.index)->operands[1];
	ASSERT_TRUE(cast.isExpr());
	EXPECT_EQ(ops.getExpr(cast.index)->func, Operation::CAST);
	EXPECT_TRUE(ops.getExpr(b.index)->operands[2].cnst.signature == narrow);
	EXPECT_TRUE(checkTypes(ops, roots, vars, *this) == result);
	EXPECT_EQ(ops.size(), 5u);
	EXPECT_TRUE(is_clean());
}

struct TernaryTyping : BooleanTyping {
	vector<Signature> termInputs(int) const { return {}; }
	int executions = 0;
	vector<Signature> termOutputs(int) const { return {{Signature::BOOL, boolId}}; }
	ValRef evaluateCall(int, vector<ValRef>) {
		++executions;
		return Value::boolOf(true);
	}
};

TEST_F(TernaryTyping, SharesRuntimeSelectionAcrossRootEncodings) {
	SimpleOperationSet ops;
	Operand flag = ops.pushExpr(Operation(Operation::CALL, {Value::termOf("flag", 81)}));
	Operand choice = ops.pushExpr(Operation(Operation::TERNARY, {flag, Operand::intOf(200), Operand::intOf(1)}));
	vector<Operand> roots = {choice, choice, choice};
	auto inferred = checkTypes(ops, roots, {}, *this);
	Signature narrow = fixedSignature(8).evaluate({}, *this);
	Signature wide = fixedSignature(16).evaluate({}, *this);
	ASSERT_TRUE(inferred[2] == Signature(Signature::INTEGER));
	EXPECT_TRUE(checkRoot(ops, roots[0], inferred[0], narrow) == narrow);
	EXPECT_TRUE(checkRoot(ops, roots[1], inferred[1], wide) == wide);
	vector<Signature> expected = {narrow, wide, inferred[2]};
	EXPECT_TRUE(checkTypes(ops, roots, {}, *this) == expected);
	roots = tidy(ops, roots).map(roots);
	EXPECT_TRUE(checkTypes(ops, roots, {}, *this) == expected);
	ASSERT_EQ(ops.size(), 4u);
	for (int i : {0, 1}) {
		EXPECT_TRUE(ops.getExpr(roots[i].index)->operands.back() == roots[2]);
	}
	Operand both = ops.pushExpr(Operation(Operation::STRUCT, {Value::typeOf("Results", 50), roots[0], roots[1], roots[2]}));
	EXPECT_TRUE(sameData(evaluate(ops, both, State(), TypeSet(), *this).val, Value::structOf("Results", {-56, 200, 200}, 50)));
	EXPECT_EQ(executions, 1);
	EXPECT_TRUE(is_clean());
}

struct StructTyping : TernaryTyping {
	Signature specializeType(int id, vector<Value> params) {
		const string &name = declarations.at(id);
		if (name == "Pair" or name == "Empty") {
			lookups.push_back({name, params});
			return Signature(Signature::TYPE, name == "Pair" ? 50 : 51);
		}
		return TernaryTyping::specializeType(id, params);
	}

	Member resolveMember(int type, string name) const {
		if (type == -1 and name == "Missing") {
			error("", "missing structure", __FILE__, __LINE__);
			return {};
		}
		if (type == 50 and (name == "left" or name == "right")) {
			int index = name == "left" ? 0 : 1;
			return {sample(index == 0 ? SignedInteger : UnsignedInteger), index};
		}
		return TernaryTyping::resolveMember(type, name);
	}

	mutable int layoutQueries = 0;

	TypeSignature typeSignature(int type) const {
		++layoutQueries;
		if (type == 50) return {{sample(SignedInteger), sample(UnsignedInteger)}};
		EXPECT_EQ(type, 51);
		return {};
	}
};

TEST_F(StructTyping, EvaluationRequiresResolvedStructureType) {
	Value type = Value::typeOf("Empty", 51);
	Value folded = Operation::evaluateConstExpr(Operation::STRUCT, {type});
	Value runtime = Operation::evaluate(Operation::STRUCT, {type}).val;
	for (const Value &value : {folded, runtime}) {
		EXPECT_EQ(value.type, Value::STRUCT);
		EXPECT_EQ(value.sval, "Empty");
		EXPECT_EQ(value.signature.id, 51);
	}
	EXPECT_TRUE(is_clean());

	for (Value target : {Value::labelOf("Empty", 7), Value::typeOf("Empty"), Value::typeOf("", 51),
			Value::typeOf("Empty", 51, {2}), Value::typeOf("Number", sample(SignedInteger))}) {
		EXPECT_TRUE(Operation::evaluateConstExpr(Operation::STRUCT, {target}).isUndef());
		EXPECT_FALSE(is_clean());
		flag_internal(-1);
		EXPECT_TRUE(is_clean());
		EXPECT_TRUE(Operation::evaluate(Operation::STRUCT, {target}).val.isUndef());
		EXPECT_FALSE(is_clean());
		flag_internal(-1);
		EXPECT_TRUE(is_clean());
	}
}

TEST_F(StructTyping, StopsBeforeConsumingAnUncheckedStructure) {
	Expression expr = isValid(construct("Empty", {}));
	EXPECT_TRUE(evaluate(expr, expr.top, State()).val.isUndef());
	EXPECT_FALSE(is_clean());
	flag_internal(-1);
	EXPECT_TRUE(is_clean());
}

TEST_F(StructTyping, AnonymousConstructionUsesOnlyLocalFields) {
	Expression pair = construct({Expression::varOf(0), Expression::varOf(1)});
	vector<Signature> fields = {sample(SignedInteger), sample(UnsignedInteger)};
	Signature result = arithmetic::checkTypes(pair, fields, *this);
	ASSERT_EQ(result.kind, Signature::ANONYMOUS);
	EXPECT_TRUE(result.members == fields);
	EXPECT_EQ(layoutQueries, 0);
}

TEST_F(StructTyping, FoldsFieldsInDeclarationOrder) {
	Expression pair = construct("Pair", {Expression::intOf(1), Expression::intOf(2)});
	Signature expected(Signature::TYPE, 50);
	ASSERT_TRUE(arithmetic::checkTypes(pair, {}, *this) == expected);
	EXPECT_EQ(layoutQueries, 1);
	ASSERT_TRUE(pair.top.isConst());
	const Value &value = pair.top.cnst;
	ASSERT_EQ(value.type, Value::STRUCT);
	EXPECT_EQ(value.sval, "Pair");
	EXPECT_TRUE(value.signature == expected);
	ASSERT_EQ(value.arr.size(), 2u);
	EXPECT_TRUE(value.arr[0].signature == sample(SignedInteger));
	EXPECT_TRUE(value.arr[1].signature == sample(UnsignedInteger));
	EXPECT_TRUE(arithmetic::checkTypes(pair, {}) == expected);

	Expression empty = construct("Empty", {});
	EXPECT_TRUE(arithmetic::checkTypes(empty, {}, *this) == Signature(Signature::TYPE, 51));
	ASSERT_TRUE(empty.top.isConst());
	EXPECT_TRUE(empty.top.cnst.arr.empty());
	EXPECT_EQ(layoutQueries, 2);
	EXPECT_TRUE(is_clean());
}

TEST_F(StructTyping, RechecksResolvedTargetAndSharesRuntimeInput) {
	SimpleOperationSet ops;
	Operand flag = ops.pushExpr(Operation(Operation::CALL, {Value::termOf("flag", 81)}));
	Operand choice = ops.pushExpr(Operation(Operation::TERNARY, {flag, Operand::intOf(70000), Operand::intOf(1)}));
	Operand pair = ops.pushExpr(Operation(Operation::STRUCT, {Value::labelOf("Pair"), choice, choice}));
	vector<Operand> roots = {pair, choice};
	vector<Signature> expected = {{Signature::TYPE, 50}, Signature(Signature::INTEGER)};
	ASSERT_TRUE(checkTypes(ops, roots, {}, *this) == expected);
	const Operand &target = ops.getExpr(roots[0].index)->operands[0];
	ASSERT_EQ(target.cnst.type, Value::TYPE);
	EXPECT_TRUE(target.cnst.signature == expected[0]);
	roots = tidy(ops, roots).map(roots);
	ASSERT_TRUE(checkTypes(ops, roots, {}, *this) == expected);
	EXPECT_EQ(lookups.size(), 1u);
	EXPECT_EQ(ops.size(), 5u);
	Value result = evaluate(ops, roots[0], State(), TypeSet(), *this).val;
	EXPECT_EQ(executions, 1);
	EXPECT_TRUE(result.signature == expected[0]);
	ASSERT_EQ(result.arr.size(), 2u);
	expectInteger(result.arr[0], 70000);
	expectInteger(result.arr[1], 4464);
	EXPECT_TRUE(is_clean());
}

TEST_F(StructTyping, OnlyStoredPairsForwardTheirFieldLocations) {
	Signature pair(Signature::TYPE, 50);
	Signature first = sample(SignedInteger), second = sample(UnsignedInteger);
	SimpleOperationSet ops;
	Operand stored = Operand::varOf(0);
	Operand left = ops.pushExpr(Operation(Operation::MEMBER, {stored, Operand::labelOf("left")}));
	Operand right = ops.pushExpr(Operation(Operation::MEMBER, {stored, Operand::labelOf("right")}));
	Operand rebuilt = ops.pushExpr(Operation(Operation::STRUCT, {Operand::labelOf("Pair"), left, right}));
	Operand folded = ops.pushExpr(Operation(Operation::STRUCT, {Operand::labelOf("Pair"), -1, 65535}));
	vector<Operand> roots = {left, right, rebuilt, folded};
	for (Operand source : {rebuilt, folded}) {
		roots.push_back(ops.pushExpr(Operation(Operation::MEMBER, {source, Operand::labelOf("left")})));
		roots.push_back(ops.pushExpr(Operation(Operation::MEMBER, {source, Operand::labelOf("right")})));
	}
	vector<Signature> expected = {first, second, pair, pair, first, second, first, second};
	Value value = Value::structOf("Pair", {-1, 65535}, pair.id);
	State state(0, value);
	vector<Value> values = {-1, 65535, value, value, -1, 65535, -1, 65535};
	ASSERT_TRUE(checkTypes(ops, roots, {pair}, *this) == expected);
	auto results = evaluate(ops, roots, state, *this);
	ASSERT_EQ(results.size(), roots.size());
	for (size_t i = 0; i < roots.size(); ++i) {
		SCOPED_TRACE(i);
		EXPECT_EQ(roots[i].isConst(), i == 3 or i >= 6);
		EXPECT_TRUE(results[i].val.signature == expected[i]);
		EXPECT_TRUE(sameData(results[i].val, values[i]));
		if (i < 2) {
			EXPECT_EQ(results[i].ref.uid, 0u);
			EXPECT_TRUE(sameData(state.get(results[i].ref), values[i]));
		} else {
			EXPECT_TRUE(results[i].ref.isUndef());
		}
	}
	EXPECT_TRUE(checkTypes(ops, roots, {pair}, *this) == expected);
	EXPECT_TRUE(is_clean());
}

TEST_F(StructTyping, NamedConstructorDoesNotCollectMemberReferences) {
	Expression pair = construct("Pair", {Expression::varOf(0), Expression::varOf(1)});
	ASSERT_TRUE(checkTypes(pair, {sample(SignedInteger), sample(UnsignedInteger)}, *this).isConcrete());
	State state(0, Value::intOf(1));
	state.push_back(Value::intOf(2));
	EXPECT_TRUE(evaluate(pair, pair.top, state).ref.isUndef());
	EXPECT_TRUE(is_clean());
}

TEST_F(StructTyping, RejectsUnknownTypeArityAndFieldMismatches) {
	Expression one = Expression::intOf(1);
	for (Expression expr : {construct("Missing", {}), construct("Pair", {one}),
			construct("Pair", {one, one, one}), construct("Pair", {one, Expression::realOf(1.5)}),
			construct("Pair", {one, Expression::varOf(0)})}) {
		EXPECT_TRUE(arithmetic::checkTypes(expr, {sample(SignedInteger)}, *this).empty());
		EXPECT_FALSE(is_clean());
		flag_errors(-1);
		EXPECT_TRUE(is_clean());
	}
}

struct ModuleSelection : ArithmeticType {
	vector<int> selections;

	Signature specializeType(int id, vector<Value> params) {
		selections.push_back(id);
		if (params.empty()) {
			error("", "missing Buffer width", __FILE__, __LINE__);
			return Signature(Signature::UNKNOWN);
		}
		if ((id != 42 and id != 43) or params.size() != 1) {
			internal("", "invalid Buffer specialization", __FILE__, __LINE__);
			return Signature(Signature::UNKNOWN);
		}
		expectInteger(params[0], 8);
		EXPECT_TRUE(params[0].signature.empty());
		return Signature(Signature::TYPE, id + 100);
	}

	Member resolveMember(int module, string name) const {
		if ((module == 10 or module == 11) and name == "Buffer") {
			return {Signature(Signature::TYPE_TEMPLATE, module == 10 ? 42 : 43)};
		}
		if (module == 10 and name == "Point") return {Signature(Signature::TYPE, 20)};
		if (module == 10 and name == "distance") return {Signature(Signature::OVERLOAD, 0)};
		if (module == 20 and name == "x") return {numeric(Signature::INTEGER, 8, 0, 2, false, 7), 0};
		if (module == 20 and name == "Row") {
			return {Signature(Signature::TYPE, 21, {4, 8})};
		}
		return ArithmeticType::resolveMember(module, name);
	}

	TypeSignature typeSignature(int type) const {
		if (type == 20 or type == 142 or type == 143) {
			return {{numeric(Signature::INTEGER, 8, 0, 2, false, 7)}};
		}
		return {};
	}
};

TEST_F(ModuleSelection, FoldsNestedTypesAliasesAndOverloadsWithoutStorage) {
	Expression scope(Value::typeOf("A", 10));
	Expression point = member(scope, "Point");
	Expression row = member(point, "Row");
	Expression distance = member(scope, "distance");
	for (auto &expr : {&point, &row, &distance}) {
		ASSERT_FALSE(checkTypes(*expr, {}, *this).empty());
		ASSERT_TRUE(expr->top.isConst());
		EXPECT_TRUE(expr->exprIndex().empty());
		EXPECT_TRUE(evaluate(*expr, expr->top, State()).ref.isUndef());
		EXPECT_FALSE(expr->top.cnst.isValid());
	}
	EXPECT_TRUE(areSame(point.top.cnst, Value::typeOf("Point", 20)));
	EXPECT_TRUE(areSame(row.top.cnst, Value::typeOf("Matrix", 21, {4, 8})));
	EXPECT_TRUE(areSame(distance.top.cnst, Value::overload(0)));
	EXPECT_TRUE(lookups.empty());
	EXPECT_TRUE(is_clean());
}

TEST_F(ModuleSelection, RejectsFieldsWithoutInstancesAndReportsLookupFailureOnce) {
	Expression scope(Value::typeOf("A", 10));
	Expression missing = member(scope, "missing");
	for (Expression expr : {member(member(scope, "Point"), "x"), member(missing, "Row"),
			invoke(missing, {Expression::intOf(8)}), construct(missing, {})}) {
		EXPECT_TRUE(checkTypes(expr, {}, *this).empty());
		EXPECT_FALSE(is_clean());
		flag_errors(-1);
		ASSERT_TRUE(is_clean());
	}
	EXPECT_TRUE(selections.empty());
	EXPECT_TRUE(lookups.empty());
}

TEST_F(ModuleSelection, PreservesTemplateIdentityAcrossCheckingAndCleanup) {
	for (int module : {10, 11}) {
		Signature decl(Signature::TYPE_TEMPLATE, module == 10 ? 42 : 43);
		Value buffer = Value::typeOf("Buffer", decl);
		Value scope = Value::typeOf(module == 10 ? "A" : "B", module);
		for (bool tidyFirst : {false, true}) {
			Expression expr = member(Expression(scope), "Buffer");
			if (tidyFirst) expr.tidy(*this);
			ASSERT_TRUE(checkTypes(expr, {}, *this) == decl);
			ASSERT_TRUE(expr.top.isConst());
			EXPECT_TRUE(areSame(expr.top.cnst, buffer));
			expr.tidy(*this);
			EXPECT_TRUE(checkTypes(expr, {}, *this) == decl);
			ASSERT_TRUE(expr.top.isConst());
			EXPECT_EQ(expr.top.cnst.type, Value::TYPE);
			EXPECT_EQ(expr.top.cnst.sval, "Buffer");
			EXPECT_TRUE(areSame(expr.top.cnst, buffer));
			EXPECT_FALSE(areSame(expr.top.cnst, Value::typeOf("Buffer", decl.id)));
		}
	}
	EXPECT_TRUE(lookups.empty());
	EXPECT_TRUE(is_clean());
}

TEST_F(ModuleSelection, InvokesSelectedTemplateWithoutLookingUpTheLocalName) {
	for (int module : {10, 11}) {
		int id = module == 10 ? 42 : 43;
		Value scope = Value::typeOf(module == 10 ? "A" : "B", module);
		Expression expr = invoke(member(Expression(scope), "Buffer"), {Expression::intOf(4) + Expression::intOf(4)});
		Signature expected(Signature::TYPE, id + 100);
		EXPECT_TRUE(checkTypes(expr, {}, *this) == expected);
		ASSERT_TRUE(expr.top.isConst());
		EXPECT_TRUE(areSame(expr.top.cnst, Value::typeOf("Buffer", expected)));
		expr.tidy(*this);
		EXPECT_TRUE(checkTypes(expr, {}, *this) == expected);
	}
	EXPECT_EQ(selections, vector<int>({42, 43}));
	EXPECT_TRUE(lookups.empty());
	EXPECT_TRUE(is_clean());
}

TEST_F(ModuleSelection, PartialCleanupPreservesDeclarationAndBounds) {
	Signature decl(Signature::TYPE_TEMPLATE, 42);
	decl.bounds = {3};
	Expression expr = invoke(Expression(Value::typeOf("Buffer", decl)), {Expression::varOf(0)});
	expr.tidy(*this);
	EXPECT_TRUE(expr.top.isExpr());
	EXPECT_TRUE(selections.empty());
	expr.substitute({0}, {Expression::intOf(8)});
	expr.tidy(*this, true);
	ASSERT_TRUE(expr.top.isConst());
	EXPECT_TRUE(areSame(expr.top.cnst, Value::typeOf("Buffer", 142, {3})));
	EXPECT_EQ(selections, vector<int>({42}));
	EXPECT_TRUE(lookups.empty());
	EXPECT_TRUE(is_clean());
}

TEST_F(ModuleSelection, FailedSpecializationNeverFallsBackToLocalName) {
	Value target = Value::typeOf("Buffer", Signature(Signature::TYPE_TEMPLATE, 99));
	Expression expr = invoke(Expression(target), {Expression::intOf(8)});
	EXPECT_TRUE(checkTypes(expr, {}, *this).empty());
	EXPECT_FALSE(is_clean());
	flag_internal(-1);
	EXPECT_TRUE(is_clean());
	EXPECT_TRUE(expr.top.isUndef());
	EXPECT_EQ(selections, vector<int>({99}));
	EXPECT_TRUE(lookups.empty());
}

TEST_F(ModuleSelection, ConstructsQualifiedStructuresWithConstantAndRuntimeFields) {
	Signature field = numeric(Signature::INTEGER, 8, 0, 2, false, 7);
	for (int module : {10, 11}) {
		int id = module == 10 ? 42 : 43;
		Value scope = Value::typeOf(module == 10 ? "A" : "B", module);
		Expression type = invoke(member(Expression(scope), "Buffer"), {Expression::intOf(8)});
		Signature expected(Signature::TYPE, id + 100);

		Expression folded = construct(type, {Expression::intOf(5)});
		ASSERT_TRUE(checkTypes(folded, {}, *this) == expected);
		ASSERT_TRUE(folded.top.isConst());
		const Value &value = folded.top.cnst;
		ASSERT_EQ(value.type, Value::STRUCT);
		EXPECT_EQ(value.sval, "Buffer");
		EXPECT_TRUE(value.signature == expected);
		ASSERT_EQ(value.arr.size(), 1u);
		EXPECT_TRUE(value.arr[0].signature == field);
		expectInteger(value.arr[0], 5);

		Expression runtime = construct(type, {Expression::varOf(0)});
		ASSERT_TRUE(checkTypes(runtime, {field}, *this) == expected);
		runtime.tidy(*this);
		ASSERT_TRUE(checkTypes(runtime, {field}, *this) == expected);
		ValRef result = evaluate(runtime, runtime.top, State(0, Value::intOf(5)));
		EXPECT_TRUE(result.ref.isUndef());
		EXPECT_TRUE(areSame(result.val, value));
	}
	EXPECT_EQ(selections, vector<int>({42, 42, 43, 43}));
	EXPECT_TRUE(lookups.empty());
	EXPECT_TRUE(is_clean());
}

TEST_F(ModuleSelection, ValidatesFieldsOfSelectedSpecialization) {
	Value scope = Value::typeOf("A", 10);
	Expression type = invoke(member(Expression(scope), "Buffer"), {Expression::intOf(8)});
	for (Expression expr : {construct(type, {}), construct(type, {Expression::realOf(1.5)})}) {
		EXPECT_TRUE(checkTypes(expr, {}, *this).empty());
		EXPECT_FALSE(is_clean());
		flag_errors(-1);
		EXPECT_TRUE(is_clean());
	}
	EXPECT_EQ(selections, vector<int>({42, 42}));
	EXPECT_TRUE(lookups.empty());
}

TEST_F(ModuleSelection, RequiresSpecializationBeforeConstructingData) {
	Value buffer = Value::typeOf("Buffer", Signature(Signature::TYPE_TEMPLATE, 42));
	for (Expression expr : {Expression(Operation::STRUCT, vector<Operand>{buffer}),
			arithmetic::array(Expression(buffer), {}),
			cast(Expression(buffer), Expression::intOf(1))}) {
		EXPECT_TRUE(checkTypes(expr, {}, *this).empty());
		flag_errors(-1);
		ASSERT_TRUE(is_clean());
	}
	// A pre-resolved cast must carry the specialization, even with no arguments to bind.
	Operation checked(Operation::CAST, {buffer, Value::intOf(1)});
	checked.signature = Signature(Signature::TYPE, 142);
	Expression castExpr;
	castExpr.top = castExpr.pushExpr(checked);
	EXPECT_TRUE(checkTypes(castExpr, {}, *this).empty());
	flag_internal(-1);
	EXPECT_TRUE(is_clean());
	EXPECT_TRUE(lookups.empty());
}

struct MemberResolution : ArithmeticType {
	TypeSignature typeSignature(int type) const {
		Signature field(Signature::TYPE, 20);
		switch (type) {
		case 10: return {{Signature(Signature::TYPE, 20, {4, 8})}};
		case 11: return {{field, field, Signature(Signature::TYPE, 21)}};
		case 12: return {{field, Signature(Signature::TYPE, 11)}};
		default: return {};
		}
	}

	Member resolveMember(int type, string name) const {
		if (type == 12 and name == "inner") return {Signature(Signature::TYPE, 11), 1};
		if (type == 10 and name == "data") return {Signature(Signature::TYPE, 20, {4, 8}), 0};
		if (type == 11 and name == "data") return {Signature(Signature::TYPE, 21), 2};
		return ArithmeticType::resolveMember(type, name);
	}
};

struct NamedSelection : ArithmeticType {
	Member resolveMember(int receiver, string name) const {
		EXPECT_EQ(receiver, 10);
		EXPECT_EQ(name, "data");
		return {Signature(Signature::TYPE, 20, {4, 8}), 0};
	}

	TypeSignature typeSignature(int) const {
		ADD_FAILURE() << "named selection queried the full layout";
		return {};
	}
};

TEST_F(NamedSelection, UsesOnlyTheReturnedSignatureAndPosition) {
	Expression field = member(Expression::varOf(0), "data");
	Signature result = arithmetic::checkTypes(field, {{Signature::TYPE, 10}}, *this);
	ASSERT_FALSE(result.empty());
	EXPECT_TRUE(result == Signature(Signature::TYPE, 20, {4, 8}));
	ASSERT_TRUE(field.top.isExpr());
	EXPECT_EQ(field.getExpr(field.top.index)->operands[1].cnst.memberIndex, 0);
	EXPECT_TRUE(is_clean());
}

TEST_F(MemberResolution, CountsMembersByResolvedType) {
	const TypeSet types(*this);
	EXPECT_EQ(types.typeSignature(13).members.size(), 0u);
	EXPECT_EQ(types.typeSignature(10).members.size(), 1u);
	EXPECT_EQ(types.typeSignature(11).members.size(), 3u);
	EXPECT_EQ(types.typeSignature(12).members.size(), 2u);
	Signature record(Signature::TYPE, 12);
	EXPECT_EQ(record.memberCount(types), 2);
	EXPECT_TRUE(record.memberType(1, types) == Signature(Signature::TYPE, 11));
	EXPECT_TRUE(record.memberType(-1, types).empty());
	EXPECT_TRUE(record.memberType(2, types).empty());
	EXPECT_TRUE(is_clean());
}

TEST_F(ArithmeticType, ChecksFoldedArrayIndicesWithoutRegistry) {
	Expression row = Expression::varOf(0)(Expression::intOf(1) + Expression::intOf(2));
	Expression element = row(Operand::intOf(7));
	vector<Signature> variables = {{Signature::TYPE, 42, {4, 8}}};
	Signature result = arithmetic::checkTypes(row, variables);
	ASSERT_FALSE(result.empty());
	EXPECT_TRUE(result == Signature(Signature::TYPE, 42, {8}));
	result = arithmetic::checkTypes(element, variables);
	ASSERT_FALSE(result.empty());
	EXPECT_TRUE(result == Signature(Signature::TYPE, 42));
	EXPECT_TRUE(is_clean());
}

TEST_F(ArithmeticType, RejectsInvalidArrayIndices) {
	Expression array = Expression::varOf(0);
	for (Expression idx : {Expression::intOf(-1), Expression::intOf(2) + Expression::intOf(2),
			Expression::realOf(1.0), Expression::boolOf(true)}) {
		Expression expr = array(idx);
		EXPECT_TRUE(arithmetic::checkTypes(expr, {{Signature::TYPE, 42, {4}}}).empty());
		EXPECT_FALSE(is_clean());
		flag_errors(-1);
		ASSERT_TRUE(is_clean());
	}
	for (Signature idx : {Signature(Signature::REAL, Fixed), Signature(Signature::REAL, UFixed),
			Signature(Signature::TYPE, 42), Signature(Signature::INTEGER, SignedInteger, {1}),
			Signature(Signature::TERM, SignedInteger)}) {
		Expression expr = array(Expression::varOf(1));
		EXPECT_TRUE(arithmetic::checkTypes(expr, {{Signature::TYPE, 42, {4}}, idx}, *this).empty());
		EXPECT_FALSE(is_clean());
		flag_errors(-1);
		ASSERT_TRUE(is_clean());
	}
}

TEST_F(MemberResolution, ChecksWritableArrayMemberWithIntegerVariables) {
	Expression data = member(Expression::varOf(0), "data");
	Expression expr = data(Expression::varOf(1))(Expression::varOf(2));
	vector<Signature> variables = {{Signature::TYPE, 10}, {Signature::INTEGER, SignedInteger},
		{Signature::INTEGER, UnsignedInteger}};
	Signature result = arithmetic::checkTypes(expr, variables, *this);
	ASSERT_FALSE(result.empty());
	EXPECT_TRUE(result == Signature(Signature::TYPE, 20));

	EXPECT_TRUE(checkWritable(expr, expr.top));
	Value matrix = Value::arrOf(vector<Value>(4, Value::arrOf(vector<Value>(8, Value::intOf(0)))));
	State values(0, Value::structOf("Bundle", {matrix}, 10));
	values.push_back(Value::intOf(3));
	values.push_back(Value::intOf(7));
	ValRef selected = evaluate(expr, expr.top, values);
	ASSERT_FALSE(selected.ref.isUndef());
	values.set(selected.ref, Value::intOf(9));
	EXPECT_TRUE(areSame(values.get(0).arr[0].arr[3].arr[7], Value::intOf(9)));
	values.set(1, Value::intOf(4));
	EXPECT_TRUE(evaluate(expr, expr.top, values).val.isUnstable());
	EXPECT_TRUE(is_clean());
}

TEST_F(MemberResolution, RechecksIndexedConstantMember) {
	Value matrix = Value::arrOf(vector<Value>(4, Value::arrOf(vector<Value>(8, Value::intOf(5)))));
	Expression data = member(Expression(Value::structOf("Bundle", {matrix}, 10)), "data");
	Expression element = data(Operand::intOf(3))(Operand::intOf(7));
	for (int pass = 0; pass < 2; ++pass) {
		Signature result = arithmetic::checkTypes(element, {}, *this);
		ASSERT_FALSE(result.empty());
		EXPECT_TRUE(result == Signature(Signature::TYPE, 20));
		ASSERT_TRUE(element.top.isConst());
		EXPECT_TRUE(element.top.cnst.signature == result);
		EXPECT_TRUE(sameData(evaluateConstExpr(element, element.top), Value::intOf(5)));
	}
	EXPECT_TRUE(is_clean());
}

TEST_F(MemberResolution, RechecksFoldedEmptySliceWithoutRegistry) {
	Value matrix = Value::arrOf(vector<Value>(4, Value::arrOf(vector<Value>(8, Value::intOf(5)))));
	Expression data = member(Expression(Value::structOf("Bundle", {matrix}, 10)), "data");
	Expression empty = data(Operand::intOf(4), Operand::intOf(0));
	Signature result = arithmetic::checkTypes(empty, {}, *this);
	ASSERT_FALSE(result.empty());
	EXPECT_TRUE(result == Signature(Signature::TYPE, 20, {0, 8}));
	ASSERT_TRUE(empty.top.isConst());
	EXPECT_TRUE(empty.top.cnst.arr.empty());
	EXPECT_TRUE(empty.top.cnst.signature == result);
	EXPECT_TRUE(arithmetic::checkTypes(empty, {}) == result);
	EXPECT_TRUE(is_clean());
}

TEST_F(MemberResolution, PropagatesFailedArrayReceiverOnce) {
	Expression expr = member(Expression::varOf(0), "missing")(Operand::intOf(0));
	EXPECT_TRUE(arithmetic::checkTypes(expr, {{Signature::TYPE, 10}}, *this).empty());
	EXPECT_FALSE(is_clean());
	flag_errors(-1);
	EXPECT_TRUE(is_clean());
}

TEST_F(MemberResolution, ChecksMemberAgainWithChangedLayout) {
	Expression field = member(Expression::varOf(0), "data");
	for (int id : {10, 11, 11}) {
		Signature result = arithmetic::checkTypes(field, {{Signature::TYPE, id}}, *this);
		ASSERT_FALSE(result.empty());
		int index = id == 10 ? 0 : 2;
		EXPECT_TRUE(result == typeSignature(id).members.at(index));
		ASSERT_TRUE(field.top.isExpr());
		EXPECT_EQ(field.getExpr(field.top.index)->operands[1].cnst.memberIndex, index);
	}
	EXPECT_TRUE(arithmetic::checkTypes(field, {{Signature::TYPE, 12}}, *this).empty());
	EXPECT_EQ(field.getExpr(field.top.index)->operands[1].cnst.memberIndex, -1);
	EXPECT_FALSE(is_clean());
	flag_errors(-1);
	EXPECT_TRUE(is_clean());
}

TEST_F(MemberResolution, ChecksNestedWritableMember) {
	Expression field = member(member(Expression::varOf(0), "inner"), "data");
	Signature result = arithmetic::checkTypes(field, {{Signature::TYPE, 12}}, *this);
	ASSERT_FALSE(result.empty());
	EXPECT_TRUE(result == Signature(Signature::TYPE, 21));

	EXPECT_TRUE(checkWritable(field, field.top));
	Value inner = Value::structOf("Inner", {1, 2, 3}, 11);
	State values(0, Value::structOf("Outer", {0, inner}, 12));
	ValRef selected = evaluate(field, field.top, values);
	ASSERT_FALSE(selected.ref.isUndef());
	EXPECT_TRUE(sameData(selected.val, Value::intOf(3)));
	EXPECT_TRUE(selected.val.signature == result);
	values.set(selected.ref, Value::intOf(4));
	inner.arr[2] = Value::intOf(4);
	EXPECT_TRUE(areSame(values.get(0), Value::structOf("Outer", {0, inner}, 12)));
	EXPECT_TRUE(is_clean());
}

TEST_F(MemberResolution, ReportsMissingMemberOnceInChain) {
	Expression field = member(member(Expression::varOf(0), "missing"), "data");
	EXPECT_TRUE(arithmetic::checkTypes(field, {{Signature::TYPE, 12}}, *this).empty());
	EXPECT_FALSE(is_clean());
	flag_errors(-1);
	EXPECT_TRUE(is_clean());
}

TEST_F(MemberResolution, FoldsMemberBeforeTemplateLookup) {
	Expression inner(Value::structOf("Inner", {1, 2, 3}, 11));
	Expression expr = member(inner, "data");
	Operand field = expr.top;
	expr.push(Operation::INVOKE, {Operand(Value::typeOf("fixed")), field});
	vector<Operand> roots = {field, expr.top};
	auto results = arithmetic::checkTypes(expr, roots, {}, *this);
	ASSERT_EQ(results.size(), 2u);
	ASSERT_TRUE(roots[0].isConst());
	EXPECT_TRUE(roots[0].cnst.signature == results[0]);
	EXPECT_TRUE(sameData(roots[0].cnst, Value::intOf(3)));
	expectSignature(results[1], "fixed", {roots[0].cnst});
	EXPECT_TRUE(roots[1].isConst());
	ASSERT_FALSE(results[0].empty());
	EXPECT_TRUE(results[0] == Signature(Signature::TYPE, 21));
	auto rechecked = arithmetic::checkTypes(expr, roots, {}, *this);
	ASSERT_FALSE(rechecked[0].empty());
	EXPECT_TRUE(rechecked[0] == results[0]);
	EXPECT_TRUE(is_clean());
}

TEST_F(MemberResolution, RejectsLiteralReceiverAndMalformedSelection) {
	Expression literal = member(Expression::intOf(1), "data");
	EXPECT_TRUE(arithmetic::checkTypes(literal, {}, *this).empty());
	EXPECT_FALSE(is_clean());
	flag_errors(-1);
	ASSERT_TRUE(is_clean());

	Expression malformed(Operation::MEMBER, vector<Operand>{Operand::varOf(0)});
	EXPECT_TRUE(arithmetic::checkTypes(malformed, {{Signature::TYPE, 10}}, *this).empty());
	EXPECT_FALSE(is_clean());
	flag_internal(-1);
	EXPECT_TRUE(is_clean());
}

TEST_F(MemberResolution, RefreshesIndexAndPreservesMemberBounds) {
	Value label = Value::labelOf("data", 9);
	Signature first = arithmetic::resolveMember(Signature(Signature::TYPE, 10), label, *this);
	EXPECT_EQ(label.memberIndex, 0);
	EXPECT_EQ(first.kind, Signature::TYPE);
	EXPECT_EQ(first.id, 20);
	EXPECT_EQ(first.bounds, (vector<int>{4, 8}));

	Signature second = arithmetic::resolveMember(Signature(Signature::TYPE, 11), label, *this);
	EXPECT_EQ(label.sval, "data");
	EXPECT_EQ(label.memberIndex, 2);
	EXPECT_EQ(second.id, 21);
	EXPECT_TRUE(second.bounds.empty());
	EXPECT_TRUE(is_clean());
}

TEST_F(MemberResolution, ReportsInvalidSelectionsAsCompilerErrors) {
	for (Signature receiver : {Signature(Signature::TYPE, 10), Signature(Signature::TYPE, 10, {2}),
			Signature(Signature::TERM, 10)}) {
		ASSERT_TRUE(is_clean());
		Value label = Value::labelOf(receiver.kind == Signature::TYPE and receiver.bounds.empty() ? "absent" : "data", 0);
		EXPECT_TRUE(arithmetic::resolveMember(receiver, label, *this).empty());
		EXPECT_EQ(label.memberIndex, -1);
		EXPECT_FALSE(is_clean());
		flag_errors(-1);
		ASSERT_TRUE(is_clean());
	}
}

TEST_F(MemberResolution, ReportsInvalidCompilerInputsAsInternalFailures) {
	Signature receiver(Signature::TYPE, 10);
	Value label = Value::labelOf("data", 0);
	Value nonLabel = Value::typeOf("Point", 7);
	ASSERT_TRUE(is_clean());
	EXPECT_TRUE(arithmetic::resolveMember(Signature(Signature::UNKNOWN), label, *this).empty());
	EXPECT_EQ(label.memberIndex, -1);
	EXPECT_TRUE(arithmetic::resolveMember(receiver, nonLabel, *this).empty());
	EXPECT_EQ(nonLabel.signature.id, 7);
	EXPECT_TRUE(arithmetic::resolveMember(receiver, label, TypeSet()).empty());
	flag_internal(-3);
	EXPECT_TRUE(is_clean());
}

}
