#include "type_fixtures.h"

namespace arithmetic_test {

TEST_F(ArithmeticType, ValidityAndWireNotProduceOneWire) {
	for (Signature input : {wireSignature().evaluate({}, *this), boolSignature().evaluate({}, *this),
			fixedSignature(8).evaluate({}, *this), SignatureTemplate("Point").evaluate({}, *this)}) {
		expectSignature(isValid(input, *this), "wire");
		expectSignature(wireNot(input, *this), "wire");
		input.bounds = {4};
		expectSignature(isValid(input, *this), "wire");
		expectSignature(wireNot(input, *this), "wire");
		input.bounds = {2, 0};
		expectSignature(isValid(input, *this), "wire");
		expectSignature(wireNot(input, *this), "wire");
	}
	EXPECT_TRUE(is_clean());
}

TEST_F(BooleanTyping, TruthinessChecksInputsBeforeFolding) {
	for (Value input : {Value::boolOf(false), Value::boolOf(true), Value::vdd(), Value::gnd(), Value::U(), Value::X()}) {
		Expression folded = isTrue(Expression(input));
		EXPECT_TRUE(checkTypes(folded, {}) == Signature(Signature::WIRE));
		ASSERT_TRUE(folded.top.isConst());
		EXPECT_TRUE(sameData(folded.top.cnst, isTrue(input)));

		Expression dynamic = isTrue(Expression::varOf(0));
		Signature source = input.type == Value::BOOL ? Signature(Signature::BOOL, boolId) : Signature(Signature::WIRE, wireId);
		EXPECT_TRUE(checkTypes(dynamic, {source}, *this) == Signature(Signature::WIRE, wireId));
		EXPECT_TRUE(sameData(evaluate(dynamic, dynamic.top, State(0, input)).val, folded.top.cnst));
	}
	for (Signature bad : {Signature(Signature::INTEGER), Signature(Signature::REAL), Signature(Signature::TYPE, 1),
			Signature(Signature::TERM, 2), Signature(Signature::BOOL, boolId, {1}), Signature(Signature::WIRE, wireId, {0})}) {
		expectFailure(Operation::getSignature(Operation::TRUTHINESS, {bad}, *this), true);
	}
	Expression number = isTrue(Expression::intOf(1));
	expectFailure(checkTypes(number, {}, *this), true);
	expectFailure(Operation::getSignature(Operation::TRUTHINESS, {}, *this), false);
}

using Gate = Signature (*)(vector<Signature>, TypeSet);
const Gate wireGates[] = {wireAnd, wireOr, wireXor};
const Gate booleanGates[] = {booleanAnd, booleanOr, booleanXor};

TEST_F(BooleanTyping, ExplicitScalarCastsPreserveTarget) {
	for (auto to : {Signature::INTEGER, Signature::REAL, Signature::BOOL, Signature::WIRE}) {
		for (auto from : {Signature::INTEGER, Signature::REAL, Signature::BOOL, Signature::WIRE}) {
			EXPECT_TRUE(cast(Signature(to), Signature(from), TypeSet()) == Signature(to));
		}
	}
	Signature narrow = fixedSignature(8).evaluate({}, *this);
	Signature wide = fixedSignature(16).evaluate({}, *this);
	Signature flag(Signature::BOOL, boolId);
	Signature wire(Signature::WIRE, wireId);
	for (Signature target : {narrow, wide, flag, wire}) {
		for (Signature source : {wide, narrow, flag, wire, Signature(Signature::INTEGER)}) {
			EXPECT_TRUE(cast(target, source, *this) == target);
		}
	}
	EXPECT_TRUE(cast(Signature(Signature::INTEGER), wide, *this) == Signature(Signature::INTEGER));
	expectFailure(bindConstant(Signature(Signature::INTEGER), flag, *this), true);
	expectFailure(bindConstant(Signature(Signature::WIRE), flag, *this), true);
	EXPECT_TRUE(is_clean());
}

TEST_F(BooleanTyping, AggregateCastsPreserveIdentityOrTakeValidity) {
	Signature point = SignatureTemplate("Point").evaluate({}, *this);
	Signature matrix(Signature::TYPE, point.id, {2, 0});
	Signature wire(Signature::WIRE, wireId);
	Signature flag(Signature::BOOL, boolId);
	Signature tuple(Signature::ANONYMOUS);
	tuple.members = {wire, wire};
	for (Signature data : {point, matrix, tuple}) {
		EXPECT_TRUE(cast(data, data, TypeSet()) == data);
		EXPECT_TRUE(cast(wire, data, *this) == wire);
		expectFailure(cast(flag, data, *this), true);
		expectFailure(cast(data, flag, *this), true);
		for (Signature number : {Signature(Signature::INTEGER), Signature(Signature::REAL)}) {
			expectFailure(cast(number, data, *this), true);
			expectFailure(cast(data, number, *this), true);
		}
	}
	expectFailure(cast(matrix, Signature(Signature::TYPE, point.id, {0, 2}), *this), true);
	EXPECT_TRUE(is_clean());
}

TEST_F(BooleanTyping, CastDistinguishesInvalidOperandsFromMissingTypeInformation) {
	Signature flag(Signature::BOOL, boolId);
	Signature term(Signature::TERM, boolId);
	Signature unknown(Signature::UNKNOWN);
	Signature candidates(Signature::OVERLOAD, boolId);
	expectFailure(cast(candidates, flag, *this), true);
	expectFailure(cast(Signature(Signature::WIRE), candidates, *this), true);
	expectFailure(isValid(candidates, *this), true);
	expectFailure(cast(term, term, *this), true);
	expectFailure(cast(term, flag, *this), true);
	expectFailure(cast(Signature(Signature::WIRE), term, *this), true);
	expectFailure(cast(unknown, flag, *this), false);
	expectFailure(cast(flag, unknown, *this), false);
	EXPECT_TRUE(cast(flag, Signature(Signature::INTEGER), TypeSet()) == flag);
	expectFailure(cast(flag, Signature(Signature::TYPE, 999), *this), true);
}

TEST(ConstantTyping, CommonTypeForEveryOrderedPair) {
	using K = Signature::Kind;
	const K kinds[] = {K::INTEGER, K::REAL, K::BOOL, K::WIRE};
	const K expected[4][4] = {
		{K::INTEGER, K::UNKNOWN, K::UNKNOWN, K::UNKNOWN},
		{K::UNKNOWN, K::REAL, K::UNKNOWN, K::UNKNOWN},
		{K::UNKNOWN, K::UNKNOWN, K::BOOL, K::UNKNOWN},
		{K::UNKNOWN, K::UNKNOWN, K::UNKNOWN, K::WIRE}
	};
	for (size_t i = 0; i < 4; ++i) {
		for (size_t j = 0; j < 4; ++j) {
			SCOPED_TRACE(testing::Message() << "row " << i << ", column " << j);
			Signature result = commonType(Signature(kinds[i]), Signature(kinds[j]));
			if (expected[i][j] == K::UNKNOWN) {
				EXPECT_TRUE(result.empty());
				EXPECT_FALSE(is_clean());
				flag_errors(-1);
			} else {
				EXPECT_TRUE(result == Signature(expected[i][j]));
			}
			ASSERT_TRUE(is_clean());
		}
	}
}

TEST(ConstantTyping, CommonTypeRequiresUnconstrainedScalars) {
	Signature integer(Signature::INTEGER);
	for (Signature other : {Signature(Signature::UNKNOWN), Signature(Signature::TYPE, 0),
			Signature(Signature::TERM, 0), Signature(Signature::INTEGER, -1, {2})}) {
		EXPECT_TRUE(commonType(integer, other).empty());
		EXPECT_FALSE(is_clean());
		flag_internal(-1);
		ASSERT_TRUE(is_clean());
	}
}

TEST_F(ArithmeticType, NumericLiteralsKeepTheirKindWithoutLookup) {
	for (Value value : {Value::intOf(1), Value::gnd(Value::INT), Value::U(Value::INT), Value::X(Value::INT)}) {
		EXPECT_TRUE(scalarLiteral(value) == Signature(Signature::INTEGER));
	}
	for (Value value : {Value::realOf(1.0), Value::realOf(1.5), Value::gnd(Value::REAL),
			Value::U(Value::REAL), Value::X(Value::REAL)}) {
		EXPECT_TRUE(scalarLiteral(value) == Signature(Signature::REAL));
	}
	EXPECT_TRUE(lookups.empty());
	EXPECT_TRUE(is_clean());
}

TEST_F(ArithmeticType, BooleanAndWireLiteralsAreUnconstrained) {
	for (Value value : {Value::boolOf(false), Value::boolOf(true), Value::gnd(Value::BOOL),
			Value::U(Value::BOOL), Value::X(Value::BOOL)}) {
		EXPECT_TRUE(scalarLiteral(value) == Signature(Signature::BOOL));
	}
	for (Value value : {Value::vdd(), Value::gnd(), Value::U(), Value::X()}) {
		EXPECT_TRUE(scalarLiteral(value) == Signature(Signature::WIRE));
	}
	EXPECT_TRUE(is_clean());
}

TEST_F(ArithmeticType, BooleanAndWireDeclarationsResolveIndependentlyOfLiterals) {
	for (Value value : {Value::boolOf(true), Value::vdd()}) {
		SignatureTemplate declaration = value.type == Value::BOOL ? boolSignature() : wireSignature();
		const string expected = value.type == Value::BOOL ? "bool" : "wire";
		Signature literal = scalarLiteral(value);
		Signature scalar = declaration.evaluate({}, *this);
		expectSignature(scalar, expected);
		EXPECT_TRUE(scalar != literal);
		declaration.bounds.push_back(Expression::intOf(2));
		Signature pair = declaration.evaluate({}, *this);
		expectSignature(pair, expected, {}, {2});
		EXPECT_TRUE(arithmetic::index(pair) != literal);
	}
	EXPECT_TRUE(is_clean());
}

TEST_F(BooleanTyping, ScalarLiteralReportsUnsupportedKinds) {
	expectFailure(scalarLiteral(Value::undef()), false);
}

TEST_F(BooleanTyping, BooleanDispatchChecksArityAndConstantKinds) {
	Signature flag(Signature::BOOL);
	for (auto func : {Operation::BOOLEAN_NOT, Operation::BOOLEAN_AND,
			Operation::BOOLEAN_OR, Operation::BOOLEAN_XOR}) {
		expectFailure(Operation::getSignature(func, {}), false);
		EXPECT_TRUE(Operation::getSignature(func, {flag}) == flag);
		for (auto kind : {Signature::WIRE, Signature::INTEGER, Signature::REAL}) {
			expectFailure(Operation::getSignature(func, {Signature(kind)}), true);
		}
		if (func == Operation::BOOLEAN_NOT) {
			expectFailure(Operation::getSignature(func, {flag, flag}), false);
		} else {
			EXPECT_TRUE(Operation::getSignature(func, {flag, flag, flag}) == flag);
		}
	}
	EXPECT_TRUE(is_clean());
}

TEST_F(BooleanTyping, TidyLeavesInvalidBooleanConstantsForChecking) {
	Signature flag(Signature::BOOL, boolId);
	auto reject = [&](int func, vector<Operand> args) {
		Expression original(func, args);
		Expression cleaned = original;
		cleaned.tidy();
		ASSERT_TRUE(is_clean());
		ASSERT_TRUE(cleaned.top.isExpr());
		expectFailure(checkTypes(original, {flag}, *this), true);
		expectFailure(checkTypes(cleaned, {flag}, *this), true);
	};
	Operand one = Operand::intOf(1);
	reject(Operation::BOOLEAN_NOT, {one});
	reject(Operation::BOOLEAN_NOT, {Operand::vdd()});
	Value other = Value::boolOf(true);
	other.signature = Signature(Signature::BOOL, boolId + 1);
	for (int func : {Operation::BOOLEAN_AND, Operation::BOOLEAN_OR, Operation::BOOLEAN_XOR}) {
		reject(func, {one});
		reject(func, {Operand::boolOf(true), one});
		reject(func, {one, Operand::boolOf(false)});
		reject(func, {Operand::varOf(0), one});
		reject(func, {other, Operand::boolOf(true)});
	}
}

TEST_F(BooleanTyping, TidyStillFoldsBooleanLiteralsAndWireValidity) {
	for (int func : {Operation::BOOLEAN_AND, Operation::BOOLEAN_OR, Operation::BOOLEAN_XOR}) {
		Expression expr(func, vector<Operand>{Operand::boolOf(true), Operand::boolOf(false)});
		expr.tidy();
		EXPECT_TRUE(expr.top == Operand::boolOf(func != Operation::BOOLEAN_AND));
	}
	Expression inverted = !Expression::boolOf(true);
	inverted.tidy();
	EXPECT_TRUE(inverted.top == Operand::boolOf(false));
	Expression wire(Operation::WIRE_AND, vector<Operand>{Operand::intOf(1), Operand::vdd()});
	wire.tidy();
	EXPECT_TRUE(wire.top == Operand::vdd());
	EXPECT_TRUE(is_clean());
}

TEST_F(BooleanTyping, BooleanGateFoldingMatchesRuntimeAcrossAllStates) {
	Signature flag(Signature::BOOL, boolId), wire(Signature::WIRE, wireId);
	Value f = Value::boolOf(false), t = Value::boolOf(true);
	Value n = Value::gnd(Value::BOOL), u = Value::U(Value::BOOL), x = Value::X(Value::BOOL);
	vector<Value> inputs = {f, t, n, u, x};
	vector<Value> inverted = {t, f, n, u, x};
	vector<Value> valid = {Value::vdd(), Value::vdd(), Value::gnd(), Value::U(), Value::X()};
	vector<Value> truth = {Value::gnd(), Value::vdd(), Value::gnd(), Value::U(), Value::X()};
	vector<Signature> expected = {flag, flag, flag, flag, wire, wire, wire};

	for (size_t i = 0; i < inputs.size(); ++i) {
		for (size_t j = 0; j < inputs.size(); ++j) {
			SCOPED_TRACE(testing::Message() << "Boolean pair " << i << ", " << j);
			SimpleOperationSet ops;
			auto gates = [&](Operand a, Operand b) {
				Operand sum = ops.pushExpr(Operation(Operation::BOOLEAN_XOR, {a, b}));
				return vector<Operand>{
					ops.pushExpr(Operation(Operation::BOOLEAN_AND, {a, b})),
					ops.pushExpr(Operation(Operation::BOOLEAN_OR, {a, b})),
					sum, ops.pushExpr(Operation(Operation::BOOLEAN_NOT, {a})),
					ops.pushExpr(Operation(Operation::VALIDITY, {a})),
					ops.pushExpr(Operation(Operation::TRUTHINESS, {a})),
					ops.pushExpr(Operation(Operation::VALIDITY, {sum}))};
			};
			Value a = inputs[i], b = inputs[j];
			a.signature = b.signature = flag;
			auto folded = gates(a, b);
			auto runtime = gates(Operand::varOf(0), Operand::varOf(1));
			ASSERT_TRUE(checkTypes(ops, runtime, {flag, flag}, *this) == expected);
			ASSERT_TRUE(checkTypes(ops, folded, {flag, flag}, *this) == expected);
			State state(0, inputs[i]);
			state.push_back(inputs[j]);
			auto results = evaluate(ops, runtime, state);
			ASSERT_EQ(results.size(), expected.size());
			for (size_t k = 0; k < results.size(); ++k) {
				SCOPED_TRACE(k);
				ASSERT_TRUE(folded[k].isConst());
				EXPECT_TRUE(folded[k].signature() == expected[k]);
				EXPECT_TRUE(results[k].val.signature == expected[k]);
				EXPECT_TRUE(areSame(folded[k].cnst, results[k].val));
				EXPECT_TRUE(results[k].ref.isUndef());
			}
			// Encoded gates require both inputs.
			if (i < 2 and j < 2) {
				EXPECT_TRUE(sameData(results[0].val, Value::boolOf(i and j)));
				EXPECT_TRUE(sameData(results[1].val, Value::boolOf(i or j)));
				EXPECT_TRUE(sameData(results[2].val, Value::boolOf(i != j)));
			} else {
				Value phase = i == 4 or j == 4 ? x : (i == 2 or j == 2 ? n : u);
				for (size_t k = 0; k < 3; ++k) {
					SCOPED_TRACE(k);
					EXPECT_EQ(results[k].val.state, phase.state);
					EXPECT_EQ(folded[k].cnst.state, phase.state);
				}
			}
			EXPECT_TRUE(sameData(results[3].val, inverted[i]));
			EXPECT_TRUE(sameData(results[4].val, valid[i]));
			EXPECT_TRUE(sameData(results[5].val, truth[i]));
			EXPECT_EQ(results[6].val.state, results[2].val.state);
		}
	}
	EXPECT_TRUE(is_clean());
}

TEST_F(BooleanTyping, WireGateFoldingMatchesRuntimeAcrossAllStates) {
	Signature wire(Signature::WIRE, wireId);
	Value v = Value::vdd(), n = Value::gnd(), u = Value::U(), x = Value::X();
	vector<Value> inputs = {v, n, u, x};
	vector<Value> inverted = {n, v, u, x};
	// A controlling wire masks both U and X in either operand order.
	Value conjunction[4][4] = {{v, n, u, x}, {n, n, n, n}, {u, n, u, x}, {x, n, x, x}};
	Value disjunction[4][4] = {{v, v, v, v}, {v, n, u, x}, {v, u, u, x}, {v, x, x, x}};
	Value parity[4][4] = {{n, v, u, x}, {v, n, u, x}, {u, u, u, x}, {x, x, x, x}};
	vector<Signature> expected(5, wire);

	for (size_t i = 0; i < inputs.size(); ++i) {
		for (size_t j = 0; j < inputs.size(); ++j) {
			SCOPED_TRACE(testing::Message() << "wire pair " << i << ", " << j);
			SimpleOperationSet ops;
			auto gates = [&](Operand a, Operand b) {
				return vector<Operand>{
					ops.pushExpr(Operation(Operation::WIRE_AND, {a, b})),
					ops.pushExpr(Operation(Operation::WIRE_OR, {a, b})),
					ops.pushExpr(Operation(Operation::WIRE_XOR, {a, b})),
					ops.pushExpr(Operation(Operation::WIRE_NOT, {a})),
					ops.pushExpr(Operation(Operation::TRUTHINESS, {a}))};
			};
			Value a = inputs[i], b = inputs[j];
			a.signature = b.signature = wire;
			auto folded = gates(a, b);
			auto runtime = gates(Operand::varOf(0), Operand::varOf(1));
			ASSERT_TRUE(checkTypes(ops, runtime, {wire, wire}, *this) == expected);
			ASSERT_TRUE(checkTypes(ops, folded, {wire, wire}, *this) == expected);
			State state(0, inputs[i]);
			state.push_back(inputs[j]);
			auto results = evaluate(ops, runtime, state);
			vector<Value> values = {conjunction[i][j], disjunction[i][j], parity[i][j], inverted[i], inputs[i]};
			ASSERT_EQ(results.size(), values.size());
			for (size_t k = 0; k < results.size(); ++k) {
				SCOPED_TRACE(k);
				ASSERT_TRUE(folded[k].isConst());
				EXPECT_TRUE(folded[k].signature() == wire);
				EXPECT_TRUE(results[k].val.signature == wire);
				EXPECT_TRUE(areSame(folded[k].cnst, results[k].val));
				EXPECT_TRUE(results[k].ref.isUndef());
				EXPECT_TRUE(sameData(results[k].val, values[k]));
				EXPECT_TRUE(sameData(folded[k].cnst, values[k]));
			}
		}
	}
	EXPECT_TRUE(is_clean());
}

TEST_F(BooleanTyping, BooleanGatesRejectWireInputsBeforeFoldingOrExecution) {
	Signature flag(Signature::BOOL, boolId), wire(Signature::WIRE, wireId);
	for (int gate : {Operation::BOOLEAN_AND, Operation::BOOLEAN_OR, Operation::BOOLEAN_XOR}) {
		SCOPED_TRACE(gate);
		SimpleOperationSet ops;
		vector<Operand> roots = {
			ops.pushExpr(Operation(gate, {Value::boolOf(false), Value::vdd()})),
			ops.pushExpr(Operation(gate, {Operand::varOf(0), Operand::varOf(1)}))};
		for (auto root : roots) {
			vector<Operand> single = {root};
			auto result = checkTypes(ops, single, {flag, wire}, *this);
			ASSERT_EQ(result.size(), 1u);
			expectFailure(result.front(), true);
		}
	}
}

TEST_F(BooleanTyping, TraversesBooleanGatesWithMixedAndConstantInputs) {
	SimpleOperationSet ops;
	Operand literal = Operand::boolOf(true);
	Operand constants = ops.pushExpr(Operation(Operation::BOOLEAN_AND, {literal, Operand::boolOf(false)}));
	Operand mixed = ops.pushExpr(Operation(Operation::BOOLEAN_OR, {constants, Operand::varOf(0)}));
	Operand inverted = ops.pushExpr(Operation(Operation::BOOLEAN_NOT, {mixed}));
	Operand result = ops.pushExpr(Operation(Operation::BOOLEAN_XOR, {inverted, mixed, literal}));
	vector<Operand> roots = {result, inverted, mixed, constants};
	Signature flag(Signature::BOOL, boolId);
	auto signatures = arithmetic::checkTypes(ops, roots, {flag}, *this);
	ASSERT_EQ(signatures.size(), roots.size());
	EXPECT_TRUE(signatures[0] == flag);
	EXPECT_TRUE(signatures[1] == flag);
	EXPECT_TRUE(signatures[2] == flag);
	EXPECT_TRUE(signatures[3] == Signature(Signature::BOOL));
	EXPECT_TRUE(roots[3] == Operand::boolOf(false));
	EXPECT_EQ(ops.getExpr(constants.index), nullptr);
	ASSERT_NE(ops.getExpr(mixed.index), nullptr);
	EXPECT_TRUE(ops.getExpr(mixed.index)->operands[0] == roots[3]);
	EXPECT_TRUE(ops.getExpr(mixed.index)->operands[1] == Operand::varOf(0));
	EXPECT_TRUE(arithmetic::checkTypes(ops, roots, {flag}, *this) == signatures);
	EXPECT_TRUE(is_clean());
}

TEST_F(BooleanTyping, RejectsSharedWireInputWithoutRepeatingDiagnostics) {
	SimpleOperationSet ops;
	Operand wire = ops.pushExpr(Operation(Operation::VALIDITY, {Operand::varOf(0)}));
	Operand invalid = ops.pushExpr(Operation(Operation::BOOLEAN_NOT, {wire}));
	Operand parent = ops.pushExpr(Operation(Operation::BOOLEAN_AND, {invalid, Operand::boolOf(true)}));
	vector<Operand> roots = {parent, invalid, wire};
	auto signatures = arithmetic::checkTypes(ops, roots, {{Signature::BOOL, boolId}}, *this);
	ASSERT_EQ(signatures.size(), roots.size());
	EXPECT_TRUE(signatures[0].empty());
	expectFailure(signatures[1], true);
	EXPECT_TRUE(signatures[2] == Signature(Signature::WIRE, wireId));
}

TEST_F(BooleanTyping, ConstantGatesInferBoolWithoutRegistry) {
	Signature flag(Signature::BOOL);
	EXPECT_TRUE(booleanNot(flag, TypeSet()) == flag);
	for (Gate gate : booleanGates) {
		EXPECT_TRUE(gate({flag}, TypeSet()) == flag);
		EXPECT_TRUE(gate({flag, flag}, TypeSet()) == flag);
		EXPECT_TRUE(gate({flag, flag, flag}, TypeSet()) == flag);
	}
	EXPECT_TRUE(is_clean());
}

TEST_F(BooleanTyping, ConstantGatesRequireOnlyScalarBooleanConstants) {
	Signature flag(Signature::BOOL);
	for (Signature other : {Signature(Signature::WIRE), Signature(Signature::INTEGER),
			Signature(Signature::REAL), Signature(Signature::BOOL, -1, {1})}) {
		expectFailure(booleanNot(other, TypeSet()), true);
		for (Gate gate : booleanGates) {
			expectFailure(gate({flag, other, flag}, TypeSet()), true);
		}
	}
	for (Gate gate : booleanGates) {
		expectFailure(gate({flag, Signature(Signature::UNKNOWN)}, TypeSet()), false);
	}
}

TEST_F(BooleanTyping, MixedGatesInferRegisteredBoolInEitherOrder) {
	Signature literal(Signature::BOOL);
	Signature concrete(Signature::BOOL, boolId);
	for (Gate gate : booleanGates) {
		EXPECT_TRUE(gate({literal, concrete}, *this) == concrete);
		EXPECT_TRUE(gate({concrete, literal}, *this) == concrete);
		EXPECT_TRUE(gate({literal, concrete, literal}, *this) == concrete);
		expectFailure(gate({literal, concrete}, TypeSet()), false);
		for (Signature other : {Signature(Signature::WIRE), Signature(Signature::INTEGER),
				Signature(Signature::REAL), Signature(Signature::BOOL, -1, {1}),
				Signature(Signature::BOOL, boolId + 1)}) {
			expectFailure(gate({literal, other, concrete}, *this), true);
		}
	}
	EXPECT_TRUE(is_clean());
}

TEST_F(BooleanTyping, ReturnsScalarBoolForEveryArity) {
	Signature flag = boolSignature().evaluate({}, *this);
	EXPECT_TRUE(booleanNot(flag, *this) == flag);
	for (Gate gate : booleanGates) {
		EXPECT_TRUE(gate({flag}, *this) == flag);
		EXPECT_TRUE(gate({flag, flag}, *this) == flag);
		EXPECT_TRUE(gate({flag, flag, flag}, *this) == flag);
	}
	EXPECT_TRUE(is_clean());
}

TEST_F(BooleanTyping, RejectsNonBooleanOperandsWithoutConversion) {
	Signature flag = boolSignature().evaluate({}, *this);
	for (Signature other : {wireSignature().evaluate({}, *this), fixedSignature(8).evaluate({}, *this),
			ufixedSignature(16).evaluate({}, *this), SignatureTemplate("Point").evaluate({}, *this),
			Signature(Signature::BOOL, boolId, {4}), Signature(Signature::BOOL, boolId, {0}),
			Signature(Signature::TERM, boolId)}) {
		expectFailure(booleanNot(other, *this), true);
		for (Gate gate : booleanGates) {
			expectFailure(gate({flag, other, flag}, *this), true);
		}
	}
}

TEST_F(BooleanTyping, ReportsMissingInputsAndRegistryAsInternalFailures) {
	Signature unresolved(Signature::UNKNOWN);
	Signature flag(Signature::BOOL, boolId);
	expectFailure(booleanNot(unresolved, *this), false);
	for (Gate gate : booleanGates) {
		expectFailure(gate({}, *this), false);
		expectFailure(gate({flag, unresolved}, *this), false);
	}
	expectFailure(booleanNot(flag, TypeSet()), false);
	boolId = -1;
	expectFailure(booleanNot(flag, *this), false);
}

TEST_F(BooleanTyping, ConstantEqualityInfersBoolWithoutRegistry) {
	using K = Signature::Kind;
	for (auto compare : {arithmetic::equal, arithmetic::notEqual}) {
		for (K lhs : {K::INTEGER, K::REAL, K::BOOL, K::WIRE}) {
			for (K rhs : {K::INTEGER, K::REAL, K::BOOL, K::WIRE}) {
				SCOPED_TRACE(testing::Message() << "lhs " << lhs << ", rhs " << rhs);
				Signature result = compare(Signature(lhs), Signature(rhs), TypeSet());
				if (lhs == rhs) {
					EXPECT_TRUE(result == Signature(K::BOOL));
					EXPECT_TRUE(is_clean());
				} else {
					expectFailure(result, true);
				}
			}
		}
	}
}

TEST_F(BooleanTyping, BindsConstantsOnlyToMatchingRegisteredScalars) {
	Signature flag(Signature::BOOL, boolId);
	Signature wire(Signature::WIRE, wireId);
	Signature literal(Signature::BOOL);
	Signature high(Signature::WIRE);
	EXPECT_TRUE(bindConstant(literal, flag, *this) == flag);
	EXPECT_TRUE(bindConstant(high, wire, *this) == wire);
	expectFailure(bindConstant(literal, wire, *this), true);
	expectFailure(bindConstant(high, flag, *this), true);
	expectFailure(bindConstant(high, Signature(Signature::WIRE, wireId, {1}), *this), true);
	expectFailure(bindConstant(literal, Signature(Signature::TERM, boolId), *this), true);
	expectFailure(bindConstant(literal, Signature(Signature::UNKNOWN), *this), false);
	expectFailure(bindConstant(flag, flag, *this), false);
	expectFailure(bindConstant(literal, flag, TypeSet()), false);
	wireId = -1;
	expectFailure(bindConstant(high, wire, *this), false);
}

TEST_F(BooleanTyping, BindsSeparateLiteralCopiesWithoutMergingThem) {
	Value zero = Value::intOf(0);
	Value a = zero;
	Value b = zero;
	Signature narrow = fixedSignature(8).evaluate({}, *this);
	Signature wide = fixedSignature(16).evaluate({}, *this);
	ASSERT_TRUE(bindConstant(a, narrow, *this) == narrow);
	ASSERT_TRUE(bindConstant(b, wide, *this) == wide);
	EXPECT_TRUE(zero.signature.empty());
	EXPECT_FALSE(areSame(zero, a));
	EXPECT_FALSE(areSame(a, b));
	EXPECT_TRUE(Operand(a).getSignature() == narrow);
	EXPECT_TRUE(Operand(b).getSignature() == wide);
	Expression expr;
	expr.push(Operation::IDENTITY, {Operand(a)});
	Operand first = expr.top;
	expr.push(Operation::IDENTITY, {Operand(b)});
	EXPECT_NE(first.index, expr.top.index);
	EXPECT_TRUE(arithmetic::checkTypes(expr, {}) == wide);
	EXPECT_TRUE(expr.top.isConst());
	EXPECT_TRUE(areSame(expr.top.cnst, b));
	EXPECT_TRUE(is_clean());
	expectFailure(bindConstant(zero, Signature(Signature::BOOL, boolId), *this), true);
	EXPECT_TRUE(zero.signature.empty());
}

TEST_F(BooleanTyping, NumericEqualityBindsOperandsAndReturnsRegisteredBool) {
	Signature flag(Signature::BOOL, boolId);
	Signature x = fixedSignature(8).evaluate({}, *this);
	Signature y = fixedSignature(16).evaluate({}, *this);
	Signature zero = scalarLiteral(Value::intOf(0));
	EXPECT_TRUE(bindConstant(zero, x, *this) == x);
	EXPECT_TRUE(bindConstant(zero, y, *this) == y);
	for (auto compare : {arithmetic::equal, arithmetic::notEqual}) {
		EXPECT_TRUE(compare(x, zero, *this) == flag);
		EXPECT_TRUE(compare(Signature(Signature::REAL), x, *this) == flag);
		expectFailure(compare(x, y, *this), true);
	}
	EXPECT_TRUE(is_clean());
}

TEST_F(BooleanTyping, MixedEqualityBindsEitherOperandAndReturnsRegisteredBool) {
	Signature flag(Signature::BOOL, boolId);
	Signature wire(Signature::WIRE, wireId);
	for (auto compare : {arithmetic::equal, arithmetic::notEqual}) {
		for (Signature target : {flag, wire}) {
			Signature literal(target.id == boolId ? Signature::BOOL : Signature::WIRE);
			EXPECT_TRUE(compare(target, literal, *this) == flag);
			EXPECT_TRUE(compare(literal, target, *this) == flag);
			expectFailure(compare(target, Signature(Signature::INTEGER), *this), true);
			expectFailure(compare(Signature(Signature::REAL), target, *this), true);
		}
		expectFailure(compare(flag, Signature(Signature::WIRE), *this), true);
		expectFailure(compare(Signature(Signature::BOOL), wire, *this), true);
	}
	EXPECT_TRUE(is_clean());
}

TEST_F(BooleanTyping, EqualityRequiresMatchingDataAndReturnsBool) {
	Signature flag(Signature::BOOL, boolId);
	Signature point = SignatureTemplate("Point").evaluate({}, *this);
	Signature matrix(Signature::TYPE, point.id, {2, 3});
	Signature term(Signature::TERM, point.id);
	for (auto compare : {arithmetic::equal, arithmetic::notEqual}) {
		for (Signature data : {flag, point, matrix, Signature(Signature::TYPE, point.id, {0})}) {
			EXPECT_TRUE(compare(data, data, *this) == flag);
		}
		expectFailure(compare(point, flag, *this), true);
		expectFailure(compare(matrix, Signature(Signature::TYPE, point.id, {3, 2}), *this), true);
		expectFailure(compare(term, term, *this), true);
		expectFailure(compare(Signature(Signature::UNKNOWN), point, *this), false);
		expectFailure(compare(point, Signature(Signature::UNKNOWN), *this), false);
		expectFailure(compare(point, point, TypeSet()), false);
	}
	EXPECT_TRUE(is_clean());
}

TEST_F(BooleanTyping, EqualityRequiresTwoOperands) {
	Signature literal(Signature::INTEGER);
	for (auto op : {Operation::EQUAL, Operation::NOT_EQUAL}) {
		expectFailure(Operation::getSignature(op, {}), false);
		expectFailure(Operation::getSignature(op, {literal}), false);
		expectFailure(Operation::getSignature(op, {literal, literal, literal}), false);
	}
}

TEST(IntrinsicEquality, ComparesMixedNumbersExactlyInBothOrders) {
	auto check = [](int64_t integer, double real, bool equal) {
		Value a = Value::intOf(integer);
		Value b = Value::realOf(real);
		for (auto op : {Operation::EQUAL, Operation::NOT_EQUAL}) {
			Value expected = Value::boolOf(op == Operation::EQUAL ? equal : not equal);
			EXPECT_TRUE(areSame(Operation::evaluateConstExpr(op, {a, b}), expected));
			EXPECT_TRUE(areSame(Operation::evaluateConstExpr(op, {b, a}), expected));
			EXPECT_TRUE(areSame(Operation::evaluate(op, {a, b}).val, expected));
			EXPECT_TRUE(areSame(Operation::evaluate(op, {b, a}).val, expected));
		}
	};
	check(1, 1.0, true);
	check(1, 2.5, false);
	check(-2, -2.5, false);
	check(0, -0.0, true);
	check(9007199254740993LL, 9007199254740992.0, false);
	check(std::numeric_limits<int64_t>::min(), -0x1p63, true);
	check(std::numeric_limits<int64_t>::max(), 0x1p63, false);
	check(0, std::numeric_limits<double>::infinity(), false);
	check(0, std::numeric_limits<double>::quiet_NaN(), false);
	EXPECT_FALSE(areSame(Value::intOf(1), Value::realOf(1.0)));
	EXPECT_TRUE(is_clean());
}

TEST(IntrinsicEquality, PreservesSignalStatesForMixedNumbers) {
	for (Value state : {Value::X(Value::REAL), Value::gnd(Value::REAL), Value::U(Value::REAL)}) {
		Value integer = Value::intOf(1);
		for (Value result : {integer == state, state == integer, integer != state, state != integer}) {
			EXPECT_EQ(result.type, Value::BOOL);
			EXPECT_EQ(result.state, state.state);
		}
	}
	EXPECT_TRUE(is_clean());
}

TEST(IntrinsicEquality, ComparesNestedPayloadsIndependentlyOfCompileTimeIdentity) {
	Value data = Value::arrOf({Value::structOf("Packet", {true, Value::vdd(), Value::arrOf({1, 2})}, 3)});
	Value other = data;
	EXPECT_TRUE(areSame(data == other, Value::boolOf(true)));
	EXPECT_TRUE(areSame(data != other, Value::boolOf(false)));
	other.arr[0].arr[2].arr[1] = 3;
	EXPECT_TRUE(areSame(data == other, Value::boolOf(false)));
	EXPECT_TRUE(areSame(data != other, Value::boolOf(true)));
	other = data;
	other.arr[0].signature.id = 4;
	EXPECT_FALSE(areSame(data, other));
	EXPECT_TRUE((data == other).isTrue());
	Value empty = Value::arrOf({});
	EXPECT_TRUE((empty == empty).isTrue());
	Value anonymous = Value::structOf("", {1});
	EXPECT_TRUE((anonymous != anonymous).isTrue());
}

TEST(IntrinsicEquality, MismatchDoesNotMaskNonValidMembers) {
	Value data = Value::arrOf({1, 2});
	for (Value member : {Value::X(Value::INT), Value::U(Value::INT), Value::gnd(Value::INT)}) {
		Value other = Value::arrOf({0, member});
		for (Value result : {data == other, data != other}) {
			EXPECT_EQ(result.type, Value::BOOL);
			EXPECT_EQ(result.state, member.state);
		}
	}
}

TEST_F(BooleanTyping, ConstantTernaryInfersCommonBranchTypeWithoutRegistry) {
	Signature flag(Signature::BOOL);
	Signature integer(Signature::INTEGER);
	Signature real(Signature::REAL);
	Signature wire(Signature::WIRE);
	for (Signature data : {integer, real, flag, wire}) {
		EXPECT_TRUE(ternary(flag, data, data, TypeSet()) == data);
	}
	expectFailure(ternary(flag, integer, real, TypeSet()), true);
	expectFailure(ternary(flag, real, integer, TypeSet()), true);
	expectFailure(ternary(flag, integer, flag, TypeSet()), true);
	expectFailure(ternary(flag, flag, wire, TypeSet()), true);
	for (Signature condition : {wire, integer, real, Signature(Signature::BOOL, -1, {1})}) {
		expectFailure(ternary(condition, integer, integer, TypeSet()), true);
	}
	EXPECT_TRUE(is_clean());
}

TEST_F(BooleanTyping, ConstantConditionPreservesMatchingConcreteBranches) {
	Signature flag(Signature::BOOL);
	Signature word(Signature::TYPE, 42);
	Signature matrix(Signature::TYPE, 42, {2, 0});
	EXPECT_TRUE(ternary(flag, word, word, TypeSet()) == word);
	EXPECT_TRUE(ternary(flag, matrix, matrix, TypeSet()) == matrix);
	expectFailure(ternary(flag, word, matrix, TypeSet()), true);
	expectFailure(ternary(flag, word, Signature(Signature::INTEGER), TypeSet()), true);
	EXPECT_TRUE(is_clean());
}

TEST_F(BooleanTyping, RuntimeConditionPreservesUnconstrainedBranches) {
	Signature flag(Signature::BOOL, boolId);
	for (Signature::Kind kind : {Signature::INTEGER, Signature::REAL, Signature::BOOL, Signature::WIRE}) {
		Signature branch(kind);
		EXPECT_TRUE(ternary(flag, branch, branch, *this) == branch);
	}
	expectFailure(ternary(flag, Signature(Signature::INTEGER), Signature(Signature::REAL), *this), true);
	expectFailure(ternary(flag, Signature(Signature::WIRE), Signature(Signature::BOOL), *this), true);
	EXPECT_TRUE(is_clean());
}

TEST_F(BooleanTyping, TernaryBindsEitherBranchToItsConcretePeer) {
	Signature flag(Signature::BOOL, boolId);
	Signature wire(Signature::WIRE, wireId);
	Signature word = fixedSignature(8).evaluate({}, *this);
	Signature other = fixedSignature(16).evaluate({}, *this);
	for (Signature condition : {flag, Signature(Signature::BOOL)}) {
		for (Signature literal : {Signature(Signature::INTEGER), Signature(Signature::REAL)}) {
			EXPECT_TRUE(ternary(condition, word, literal, *this) == word);
			EXPECT_TRUE(ternary(condition, literal, word, *this) == word);
		}
		EXPECT_TRUE(ternary(condition, Signature(Signature::BOOL), flag, *this) == flag);
		EXPECT_TRUE(ternary(condition, wire, Signature(Signature::WIRE), *this) == wire);
		expectFailure(ternary(condition, word, other, *this), true);
		expectFailure(ternary(condition, flag, Signature(Signature::INTEGER), *this), true);
		expectFailure(ternary(condition, Signature(Signature::BOOL), wire, *this), true);
	}
	EXPECT_TRUE(is_clean());
}

TEST_F(BooleanTyping, TernaryPreservesBranchSignature) {
	Signature flag(Signature::BOOL, boolId);
	Signature word = fixedSignature(8).evaluate({}, *this);
	for (Signature data : {word, Signature(Signature::REAL, word.id, {2, 3}),
			Signature(Signature::REAL, word.id, {0})}) {
		EXPECT_TRUE(ternary(flag, data, data, *this) == data);
	}
	EXPECT_TRUE(is_clean());
}

TEST_F(BooleanTyping, TernaryRequiresScalarBoolAndMatchingData) {
	Signature flag(Signature::BOOL, boolId);
	Signature word = fixedSignature(8).evaluate({}, *this);
	Signature term(Signature::TERM, boolId);
	for (Signature condition : {wireSignature().evaluate({}, *this), word, term,
			Signature(Signature::BOOL, boolId, {1})}) {
		expectFailure(ternary(condition, word, word, *this), true);
	}
	expectFailure(ternary(flag, word, flag, *this), true);
	expectFailure(ternary(flag, term, term, *this), true);
	Signature matrix(Signature::REAL, word.id, {2, 3});
	expectFailure(ternary(flag, matrix, Signature(Signature::REAL, word.id, {3, 2}), *this), true);
}

TEST_F(BooleanTyping, TernaryReportsUnresolvedInputsAsInternalFailures) {
	Signature flag(Signature::BOOL, boolId);
	Signature unknown(Signature::UNKNOWN);
	expectFailure(ternary(unknown, flag, flag, *this), false);
	expectFailure(ternary(flag, unknown, flag, *this), false);
	expectFailure(ternary(flag, flag, unknown, *this), false);
	expectFailure(ternary(flag, flag, flag, TypeSet()), false);
}

TEST(ConstantTyping, ValidityAndWireGatesInferWireWithoutRegistry) {
	Signature wire(Signature::WIRE);
	vector<Signature> constants = {wire, Signature(Signature::BOOL),
		Signature(Signature::INTEGER), Signature(Signature::REAL)};
	for (Signature value : constants) {
		EXPECT_TRUE(isValid(value, TypeSet()) == wire);
		EXPECT_TRUE(wireNot(value, TypeSet()) == wire);
		for (Gate gate : wireGates) {
			EXPECT_TRUE(gate({value}, TypeSet()) == wire);
		}
	}
	for (Gate gate : wireGates) {
		EXPECT_TRUE(gate(constants, TypeSet()) == wire);
	}
	EXPECT_TRUE(is_clean());
}

TEST_F(ArithmeticType, WireGatesResolveMixedConstantsAndConcreteData) {
	Signature data(Signature::TYPE, 42, {4});
	Signature flag(Signature::BOOL);
	Signature number(Signature::INTEGER);
	for (Gate gate : wireGates) {
		size_t before = lookups.size();
		expectSignature(gate({data, flag, number}, *this), "wire");
		expectSignature(gate({flag, data, number}, *this), "wire");
		expectSignature(gate({flag, number, data}, *this), "wire");
		EXPECT_EQ(lookups.size(), before + 3);
	}
	EXPECT_TRUE(is_clean());
}

TEST_F(ArithmeticType, WireGatesResolveOneWireForMixedData) {
	Signature wire = wireSignature().evaluate({}, *this);
	Signature flag = boolSignature().evaluate({}, *this);
	Signature word = fixedSignature(8).evaluate({}, *this);
	Signature point = SignatureTemplate("Point").evaluate({}, *this);
	Signature flags(Signature::BOOL, flag.id, {4});
	for (Gate gate : wireGates) {
		size_t before = lookups.size();
		expectSignature(gate({flags}, *this), "wire");
		expectSignature(gate({wire, wire}, *this), "wire");
		expectSignature(gate({flag, word}, *this), "wire");
		expectSignature(gate({point, flags}, *this), "wire");
		expectSignature(gate({wire, flag, word}, *this), "wire");
		EXPECT_EQ(lookups.size(), before + 5);
	}
	EXPECT_TRUE(is_clean());
}

TEST_F(ArithmeticType, WireGatesRejectInvalidOperandsBeforeLookup) {
	Signature data(Signature::TYPE, 0);
	for (Gate gate : wireGates) {
		ASSERT_TRUE(is_clean());
		EXPECT_TRUE(gate({data, Signature(Signature::TERM, 1), data}, *this).empty());
		EXPECT_FALSE(is_clean());
		flag_errors(-1);
		ASSERT_TRUE(is_clean());
		EXPECT_TRUE(gate({data, Signature(Signature::UNKNOWN)}, *this).empty());
		EXPECT_FALSE(is_clean());
		flag_internal(-1);
		ASSERT_TRUE(is_clean());
		EXPECT_TRUE(gate({}, *this).empty());
		EXPECT_FALSE(is_clean());
		flag_internal(-1);
		ASSERT_TRUE(is_clean());
	}
	EXPECT_TRUE(lookups.empty());
}

TEST_F(ArithmeticType, WireNotRejectsTermsAndUnresolvedInputs) {
	ASSERT_TRUE(is_clean());
	EXPECT_TRUE(wireNot(Signature(Signature::TERM, 42), *this).empty());
	EXPECT_FALSE(is_clean());
	flag_errors(-1);
	ASSERT_TRUE(is_clean());
	EXPECT_TRUE(wireNot(Signature(Signature::UNKNOWN), *this).empty());
	EXPECT_FALSE(is_clean());
	flag_internal(-1);
	EXPECT_TRUE(is_clean());
	EXPECT_TRUE(lookups.empty());
}

TEST_F(ArithmeticType, ValidityRejectsTermsBeforeLookup) {
	ASSERT_TRUE(is_clean());
	EXPECT_TRUE(isValid(Signature(Signature::TERM, 42), *this).empty());
	EXPECT_FALSE(is_clean());
	flag_errors(-1);
	EXPECT_TRUE(is_clean());
	EXPECT_TRUE(lookups.empty());
}

TEST_F(ArithmeticType, ValidityRequiresResolvedInputAndRegistry) {
	ASSERT_TRUE(is_clean());
	EXPECT_TRUE(isValid(Signature(Signature::UNKNOWN), *this).empty());
	EXPECT_FALSE(is_clean());
	flag_internal(-1);
	ASSERT_TRUE(is_clean());
	EXPECT_TRUE(isValid(Signature(Signature::TYPE, 0), TypeSet()).empty());
	EXPECT_FALSE(is_clean());
	flag_internal(-1);
	EXPECT_TRUE(is_clean());
	EXPECT_TRUE(lookups.empty());
}

TEST(ArrayConstruction, PreservesDeclaredTypeAndInnerBounds) {
	Signature bit(Signature::TYPE, 42);
	Signature empty = arithmetic::array(bit, {});
	EXPECT_TRUE(empty == Signature(Signature::TYPE, 42, {0}));
	EXPECT_TRUE(arithmetic::array(empty, {empty, empty}) == Signature(Signature::TYPE, 42, {2, 0}));
	Signature row = arithmetic::array(bit, {bit, bit, bit});
	EXPECT_TRUE(row == Signature(Signature::TYPE, 42, {3}));
	EXPECT_TRUE(arithmetic::array(row, {row, row}) == Signature(Signature::TYPE, 42, {2, 3}));
	EXPECT_TRUE(bit.bounds.empty());
}

TEST(ArrayConstruction, RequiresConcreteElementEncodingEvenWhenEmpty) {
	ASSERT_TRUE(is_clean());
	Signature row(Signature::INTEGER, -1, {3});
	EXPECT_TRUE(arithmetic::array(row, {}).empty());
	EXPECT_FALSE(is_clean());
	flag_errors(-1);
	EXPECT_TRUE(is_clean());
}

TEST(ArrayConstruction, RejectsIncompatibleAndUnresolvedElements) {
	Signature row(Signature::TYPE, 42, {3});
	for (Signature other : {Signature(Signature::TYPE, 41, {3}), Signature(Signature::TYPE, 42, {4}),
			Signature(Signature::TERM, 42, {3})}) {
		ASSERT_TRUE(is_clean());
		EXPECT_TRUE(arithmetic::array(row, {row, other}).empty());
		EXPECT_FALSE(is_clean());
		flag_errors(-1);
		ASSERT_TRUE(is_clean());
	}
	EXPECT_TRUE(arithmetic::array(row, {Signature(Signature::UNKNOWN)}).empty());
	EXPECT_FALSE(is_clean());
	flag_internal(-1);
	EXPECT_TRUE(is_clean());
}

TEST(ArrayConstruction, ExcludesTypeFromPayloadAndKeepsEmptyDeclaration) {
	Expression type(Value::typeOf("fixed", 42));
	Expression empty = arithmetic::array(type, {});
	empty.tidy();
	ASSERT_TRUE(empty.top.isExpr());
	EXPECT_TRUE(areSame(evaluate(empty, empty.top, State()).val, Value::arrOf({})));
	Expression expr = arithmetic::array(type, {Expression::varOf(0), Expression::intOf(2)});
	EXPECT_TRUE(sameData(evaluate(expr, expr.top, State(0, Value::intOf(1))).val, Value::arrOf({1, 2})));
	Expression parsed = arithmetic::array({type, Expression::intOf(3)});
	EXPECT_TRUE(sameData(evaluate(parsed, parsed.top, State()).val, Value::arrOf({3})));
	EXPECT_TRUE(areSame(Operation::evaluateConstExpr(Operation::ARRAY, {Value::typeOf("fixed", 42), 1, 2}), Value::arrOf({1, 2})));
}

TEST(ArrayConstruction, RequiresExplicitType) {
	ASSERT_TRUE(is_clean());
	EXPECT_TRUE(arithmetic::array(vector<Expression>{}).isUndef());
	flag_errors(-1);
	ASSERT_TRUE(is_clean());
	Expression expr = arithmetic::array({Expression::intOf(1), Expression::intOf(2)});
	EXPECT_TRUE(arithmetic::checkTypes(expr, {}).empty());
	EXPECT_FALSE(is_clean());
	flag_errors(-1);
	EXPECT_TRUE(is_clean());
}

TEST(ArrayConstruction, EvaluationRequiresConcreteElementType) {
	for (vector<Operand> args : vector<vector<Operand>>{
			{}, {Value::intOf(1)}, {Value::typeOf("fixed")},
			{Value::typeOf("fixed", Signature(Signature::REAL))}}) {
		Operation op(Operation::ARRAY, args);
		EXPECT_TRUE(op.evaluateConstExpr({}).isUndef());
		EXPECT_FALSE(is_clean());
		flag_internal(-1);
		ASSERT_TRUE(is_clean());
		EXPECT_TRUE(op.evaluate(State(), {}).val.isUndef());
		EXPECT_FALSE(is_clean());
		flag_internal(-1);
		ASSERT_TRUE(is_clean());
	}

	Expression pending = arithmetic::array(Expression(Value::typeOf("fixed")), {});
	Expression consumer = isValid(pending);
	EXPECT_TRUE(evaluate(consumer, consumer.top, State()).val.isUndef());
	EXPECT_FALSE(is_clean());
	flag_internal(-1);
	EXPECT_TRUE(is_clean());
}

TEST(ArrayConstruction, EvaluatesEmptyArrayOfRows) {
	Operation rows(Operation::ARRAY, {Value::typeOf("fixed", 42, {4})});
	EXPECT_TRUE(areSame(rows.evaluateConstExpr({}), Value::arrOf({})));
	EXPECT_TRUE(areSame(rows.evaluate(State(), {}).val, Value::arrOf({})));
	EXPECT_TRUE(is_clean());
}

TEST_F(BooleanTyping, ChecksTypedArrayConstantsAndEmptyShapes) {
	Expression flag(Value::typeOf("bool", Signature(Signature::BOOL, boolId)));
	Expression pair = arithmetic::array(flag, {Expression::boolOf(true), Expression::boolOf(false)});
	Signature result = arithmetic::checkTypes(pair, {}, *this);
	ASSERT_FALSE(result.empty());
	EXPECT_TRUE(result == Signature(Signature::BOOL, boolId, {2}));
	ASSERT_TRUE(pair.top.isConst());
	ASSERT_EQ(pair.top.cnst.arr.size(), 2u);
	EXPECT_TRUE(sameData(pair.top.cnst, Value::arrOf({true, false})));
	for (const Value &element : pair.top.cnst.arr) {
		EXPECT_TRUE(element.signature == Signature(Signature::BOOL, boolId));
	}
	EXPECT_TRUE(arithmetic::checkTypes(pair, {}) == result);

	Expression empty = arithmetic::array(flag, {});
	Expression rows = arithmetic::array(Expression(Value::typeOf("bool", Signature(Signature::BOOL, boolId, {0}))), {empty, empty});
	result = arithmetic::checkTypes(rows, {});
	ASSERT_FALSE(result.empty());
	EXPECT_TRUE(result == Signature(Signature::BOOL, boolId, {2, 0}));
	ASSERT_TRUE(rows.top.isConst());
	ASSERT_EQ(rows.top.cnst.arr.size(), 2u);
	EXPECT_TRUE(rows.top.cnst.arr[0].signature == Signature(Signature::BOOL, boolId, {0}));
	EXPECT_TRUE(arithmetic::checkTypes(rows, {}) == result);
	EXPECT_TRUE(is_clean());
}

TEST_F(BooleanTyping, ResolvesArrayElementTypeBeforeBindingPayload) {
	Expression word = invoke(Expression(Value::typeOf("fixed")), {Expression::intOf(8)});
	Expression pair = arithmetic::array(word, {Expression::intOf(1), Expression::realOf(2.5)});
	Signature result = arithmetic::checkTypes(pair, {}, *this);
	expectSignature(result, "fixed", {Value::intOf(8)}, {2});
	ASSERT_TRUE(pair.top.isConst());
	ASSERT_EQ(pair.top.cnst.arr.size(), 2u);
	for (const Value &element : pair.top.cnst.arr) {
		EXPECT_TRUE(element.signature == Signature(Signature::REAL, result.id));
	}
	EXPECT_TRUE(sameData(pair.top.cnst, Value::arrOf({1, 2.0})));
	EXPECT_TRUE(arithmetic::checkTypes(pair, {}) == result);

	Expression empty = arithmetic::array(Expression(Value::typeOf("fixed", Signature(Signature::REAL, result.id, {4}))), {});
	Signature shape = arithmetic::checkTypes(empty, {});
	ASSERT_FALSE(shape.empty());
	EXPECT_TRUE(shape == Signature(Signature::REAL, result.id, {0, 4}));
	ASSERT_TRUE(empty.top.isConst());
	EXPECT_TRUE(empty.top.cnst.arr.empty());
	EXPECT_TRUE(arithmetic::checkTypes(empty, {}) == shape);
	EXPECT_TRUE(is_clean());
}

TEST_F(BooleanTyping, BindsSharedArrayElementsIndependently) {
	Signature narrow = fixedSignature(8).evaluate({}, *this);
	Signature wide = fixedSignature(16).evaluate({}, *this);
	for (bool reverse : {false, true}) {
		SimpleOperationSet ops;
		Operand sum = ops.pushExpr(Operation(Operation::ADD, {Operand::intOf(1), Operand::intOf(2)}));
		Operand a = ops.pushExpr(Operation(Operation::ARRAY, {Value::typeOf("fixed", narrow), sum}));
		Operand b = ops.pushExpr(Operation(Operation::ARRAY, {Value::typeOf("fixed", wide), sum, Operand::varOf(0)}));
		vector<Operand> roots = reverse ? vector<Operand>{b, sum, a} : vector<Operand>{a, sum, b};
		auto results = arithmetic::checkTypes(ops, roots, {wide}, *this);
		ASSERT_EQ(results.size(), 3u);
		ASSERT_TRUE(roots[reverse ? 2 : 0].isConst());
		const Value &folded = roots[reverse ? 2 : 0].cnst;
		ASSERT_EQ(folded.arr.size(), 1u);
		EXPECT_TRUE(folded.arr[0].signature == narrow);
		ASSERT_TRUE(roots[1].isConst());
		EXPECT_TRUE(roots[1].cnst.signature.empty());
		EXPECT_TRUE(areSame(roots[1].cnst, Value::intOf(3)));
		const Operation *runtime = ops.getExpr(b.index);
		ASSERT_NE(runtime, nullptr);
		EXPECT_TRUE(runtime->operands[1].cnst.signature == wide);
		EXPECT_TRUE(results[reverse ? 0 : 2] == Signature(Signature::REAL, wide.id, {2}));
		EXPECT_TRUE(arithmetic::checkTypes(ops, roots, {wide}) == results);
		EXPECT_TRUE(sameData(evaluate(ops, b, State(0, Value::intOf(4))).val, Value::arrOf({3, 4})));
	}
	EXPECT_TRUE(is_clean());
}

TEST_F(BooleanTyping, RejectsInvalidTypedArraysBeforeFolding) {
	Expression flag(Value::typeOf("bool", Signature(Signature::BOOL, boolId)));
	Expression x = Expression::varOf(0);
	Expression y = Expression::varOf(1);
	Expression word(Value::typeOf("fixed", Signature(Signature::REAL, Fixed)));
	Expression row(Value::typeOf("fixed", Signature(Signature::REAL, Fixed, {4})));
	for (Expression expr : {arithmetic::array(flag, {Expression::boolOf(true), Expression::intOf(1)}),
			arithmetic::array(flag, {flag}), arithmetic::array(x, {x}), arithmetic::array(word, {x, y}),
			arithmetic::array(row, {x}), arithmetic::array(word, {Expression(Value::termOf("f", Fixed))})}) {
		expectFailure(arithmetic::checkTypes(expr, {{Signature::REAL, Fixed}, {Signature::REAL, UFixed}}, *this), true);
		EXPECT_TRUE(expr.top.isExpr());
	}
	Expression pending = arithmetic::array(Expression(Value::typeOf("fixed")), {});
	expectFailure(arithmetic::checkTypes(pending, {}, *this), false);
	Expression failed = invoke(Expression(Value::typeOf("")), {});
	Expression parent = arithmetic::array(failed, {Expression::intOf(1)});
	expectFailure(arithmetic::checkTypes(parent, {}, *this), false);
}

TEST(SignatureIndex, RemovesOneOuterDimensionWithoutChangingReceiver) {
	Signature array(Signature::TYPE, 42, {4, 8});
	Signature row = arithmetic::index(array);
	EXPECT_EQ(array.bounds, (vector<int>{4, 8}));
	EXPECT_EQ(row.kind, Signature::TYPE);
	EXPECT_EQ(row.id, 42);
	EXPECT_EQ(row.bounds, (vector<int>{8}));

	Signature element = arithmetic::index(row);
	EXPECT_EQ(element.kind, Signature::TYPE);
	EXPECT_EQ(element.id, 42);
	EXPECT_TRUE(element.bounds.empty());
	EXPECT_TRUE(is_clean());
}

TEST(SignatureIndex, ChecksEachConstantIndexAgainstItsOwnDimension) {
	Signature matrix(Signature::TYPE, 42, {4, 8});
	Signature row = arithmetic::index(matrix);
	EXPECT_TRUE(arithmetic::index(matrix, 0) == row);
	EXPECT_TRUE(arithmetic::index(matrix, 3) == row);
	Signature element = arithmetic::index(arithmetic::index(matrix, 2), 7);
	EXPECT_TRUE(element == Signature(Signature::TYPE, 42));
	EXPECT_EQ(matrix.bounds, (vector<int>{4, 8}));
	EXPECT_TRUE(is_clean());
}

TEST(SignatureIndex, RejectsOutOfBoundsConstantsWithoutNarrowing) {
	auto expectError = [](Signature receiver, int64_t idx) {
		ASSERT_TRUE(is_clean());
		EXPECT_TRUE(arithmetic::index(receiver, idx).empty());
		EXPECT_FALSE(is_clean());
		flag_errors(-1);
		ASSERT_TRUE(is_clean());
	};
	Signature matrix(Signature::TYPE, 42, {4, 8});
	expectError(matrix, -1);
	expectError(matrix, 4);
	expectError(matrix, int64_t{1} << 32);
	expectError(matrix, std::numeric_limits<int64_t>::min());
	expectError(arithmetic::index(matrix, 2), 8);
	expectError(Signature(Signature::TYPE, 42, {0}), 0);
	expectError(Signature(Signature::TYPE, 42), 0);
}

TEST(SignatureIndex, ReportsExcessIndexAsCompilerError) {
	ASSERT_TRUE(is_clean());
	Signature element = arithmetic::index(Signature(Signature::TYPE, 42, {8}));
	ASSERT_FALSE(element.empty());
	ASSERT_TRUE(is_clean());
	EXPECT_TRUE(arithmetic::index(element).empty());
	EXPECT_FALSE(is_clean());
	flag_errors(-1);
	EXPECT_TRUE(is_clean());
}

TEST(SignatureIndex, ReportsUnresolvedReceiverAsInternalFailure) {
	ASSERT_TRUE(is_clean());
	EXPECT_TRUE(arithmetic::index(Signature(Signature::UNKNOWN), 0).empty());
	EXPECT_FALSE(is_clean());
	flag_internal(-1);
	ASSERT_TRUE(is_clean());
	EXPECT_TRUE(arithmetic::index(Signature(Signature::UNKNOWN)).empty());
	EXPECT_FALSE(is_clean());
	flag_internal(-1);
	EXPECT_TRUE(is_clean());
}

TEST_F(ArithmeticType, ChecksSliceWithVariableStartAndFoldedLength) {
	Expression a = Expression::varOf(0);
	Expression expr = a(Expression::varOf(1), Expression::intOf(1) + Expression::intOf(2));
	for (int id : {SignedInteger, UnsignedInteger}) {
		Signature result = arithmetic::checkTypes(expr, {{Signature::TYPE, 42, {5}}, {Signature::INTEGER, id}}, *this);
		ASSERT_FALSE(result.empty());
		EXPECT_TRUE(result == Signature(Signature::TYPE, 42, {3}));
	}
	State values(0, Value::arrOf({1, 2, 3, 4, 5}));
	values.push_back(Value::intOf(2));
	ValRef selected = evaluate(expr, expr.top, values);
	ASSERT_FALSE(selected.ref.isUndef());
	EXPECT_TRUE(sameData(selected.val, Value::arrOf({3, 4, 5})));
	values.set(selected.ref, Value::arrOf({6, 7, 8}));
	EXPECT_TRUE(areSame(values.get(0), Value::arrOf({1, 2, 6, 7, 8})));
	values.set(1, Value::intOf(3));
	ValRef invalid = evaluate(expr, expr.top, values);
	EXPECT_TRUE(invalid.val.isUnstable());
	EXPECT_TRUE(invalid.ref.isUndef());
	EXPECT_TRUE(is_clean());
}

TEST_F(ArithmeticType, ChecksEmptyAndConstantSlicesWithoutRegistry) {
	Expression a = Expression::varOf(0);
	for (int length : {0, 2, 4}) {
		Expression expr = a(Operand::intOf(4 - length), Operand::intOf(length));
		Signature result = arithmetic::checkTypes(expr, {{Signature::TYPE, 42, {4, 8}}});
		ASSERT_FALSE(result.empty());
		EXPECT_TRUE(result == Signature(Signature::TYPE, 42, {length, 8}));
	}
	EXPECT_TRUE(is_clean());
}

TEST_F(ArithmeticType, ChecksEmptySliceAtVariableStart) {
	Expression expr = Expression::varOf(0)(Expression::varOf(1), Operand::intOf(0));
	Signature result = arithmetic::checkTypes(expr, {{Signature::TYPE, 42, {4}}, {Signature::INTEGER, SignedInteger}}, *this);
	ASSERT_FALSE(result.empty());
	EXPECT_TRUE(result == Signature(Signature::TYPE, 42, {0}));
	State values(0, Value::arrOf({1, 2, 3, 4}));
	values.push_back(Value::intOf(4));
	EXPECT_TRUE(sameData(evaluate(expr, expr.top, values).val, Value::arrOf({})));
	values.set(1, Value::intOf(5));
	EXPECT_TRUE(evaluate(expr, expr.top, values).val.isUnstable());
	EXPECT_TRUE(is_clean());
}

TEST_F(ArithmeticType, RejectsInvalidSlices) {
	Expression a = Expression::varOf(0);
	Expression i = Expression::varOf(1);
	Expression real = Expression::realOf(1.0);
	Operand zero = Operand::intOf(0);
	Operand two = Operand::intOf(2);
	Operand huge = Operand::intOf(std::numeric_limits<int64_t>::max());
	for (Expression expr : {a(i, i), a(i, real), a(real, two), a(i, Operand::intOf(-1)),
			a(Operand::intOf(-1), two), a(Operand::intOf(3), two), a(i, Operand::intOf(5)),
			a(zero, huge), a(huge, two), a(zero, Expression::U(Value::INT))}) {
		EXPECT_TRUE(arithmetic::checkTypes(expr, {{Signature::TYPE, 42, {4}}, {Signature::INTEGER, SignedInteger}}, *this).empty());
		EXPECT_FALSE(is_clean());
		flag_errors(-1);
		ASSERT_TRUE(is_clean());
	}
}

TEST(SignatureSlice, PreservesRankAndAcceptsEmptyRanges) {
	Signature array(Signature::TYPE, 42, {4, 8});
	for (int from = 0; from <= 4; ++from) {
		for (int length = 0; length <= 4 - from; ++length) {
			Signature result = arithmetic::slice(array, from, length);
			EXPECT_EQ(result.kind, array.kind);
			EXPECT_EQ(result.id, array.id);
			EXPECT_EQ(result.bounds, (vector<int>{length, 8}));
		}
	}
	EXPECT_EQ(array.bounds, (vector<int>{4, 8}));
	Signature empty = arithmetic::slice(array, 4, 0);
	EXPECT_EQ(arithmetic::slice(empty, 0, 0).bounds, (vector<int>{0, 8}));
	EXPECT_TRUE(is_clean());
}

TEST(SignatureSlice, RejectsInvalidRangesAndScalars) {
	Signature array(Signature::TYPE, 42, {4});
	auto expectError = [](Signature receiver, int from, int length) {
		ASSERT_TRUE(is_clean());
		EXPECT_TRUE(arithmetic::slice(receiver, from, length).empty());
		EXPECT_FALSE(is_clean());
		flag_errors(-1);
		ASSERT_TRUE(is_clean());
	};
	expectError(array, -1, 2);
	expectError(array, 3, 2);
	expectError(array, 0, 5);
	expectError(array, 5, 0);
	expectError(array, 0, -1);
	expectError(Signature(Signature::TYPE, 42), 0, 0);
}

TEST(SignatureSlice, ReportsUnresolvedReceiverAsInternalFailure) {
	ASSERT_TRUE(is_clean());
	EXPECT_TRUE(arithmetic::slice(Signature(Signature::UNKNOWN), 0, 0).empty());
	EXPECT_FALSE(is_clean());
	flag_internal(-1);
	EXPECT_TRUE(is_clean());
}

}
