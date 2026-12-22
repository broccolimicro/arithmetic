#include "type_fixtures.h"

namespace arithmetic_test {

TEST_F(ArithmeticRegistry, ArithmeticRequiresBothInputsEvenWithZero) {
	Signature input = numeric(Signature::INTEGER, 4, 0, 2, false, 7);
	Value zero = Value::intOf(0), n = Value::gnd(Value::INT);
	Value u = Value::U(Value::INT), x = Value::X(Value::INT);
	vector<Value> inputs = {zero, n, u, x};
	Value expected[4][4] = {{zero, n, u, x}, {n, n, n, x}, {u, n, u, x}, {x, x, x, x}};
	for (int op : {Operation::ADD, Operation::SUBTRACT, Operation::MULTIPLY}) {
		for (size_t i = 0; i < inputs.size(); ++i) {
			for (size_t j = 0; j < inputs.size(); ++j) {
				SCOPED_TRACE(testing::Message() << op << " pair " << i << ", " << j);
				SimpleOperationSet ops;
				Value a = inputs[i], b = inputs[j];
				a.signature = b.signature = input;
				vector<Operand> roots = {ops.pushExpr(Operation(op, {a, b})),
					ops.pushExpr(Operation(op, {Operand::varOf(0), Operand::varOf(1)}))};
				auto types = checkTypes(ops, roots, {input, input}, *this);
				ASSERT_EQ(types.size(), 2u);
				ASSERT_TRUE(roots[0].isConst());
				ASSERT_TRUE(roots[1].isExpr());
				EXPECT_TRUE(types[0].isConcrete());
				EXPECT_TRUE(types[0] == types[1]);
				State state(0, inputs[i]);
				state.push_back(inputs[j]);
				auto runtime = evaluate(ops, roots[1], state);
				EXPECT_TRUE(runtime.ref.isUndef());
				EXPECT_TRUE(areSame(roots[0].cnst, runtime.val));
				for (const auto &value : {roots[0].cnst, runtime.val}) {
					EXPECT_TRUE(value.signature == types[0]);
					EXPECT_TRUE(sameData(value, expected[i][j]));
				}
			}
		}
	}
	EXPECT_TRUE(is_clean());
}

TEST_F(ArithmeticRegistry, DerivedInvalidCountsFailCheckingOrProduceTypedXAtRuntime) {
	Signature input = numeric(Signature::INTEGER, 4, 0, 2, false, 7);
	for (int op : {Operation::SHIFT_LEFT, Operation::SHIFT_RIGHT, Operation::DIGIT}) {
		SCOPED_TRACE(op);
		auto build = [&](Expression x) {
			return Expression(op, vector<Expression>{x, x - Expression::intOf(1)});
		};
		Value zero = Value::intOf(0);
		zero.signature = input;
		auto folded = build(Expression(zero));
		expectFailure(checkTypes(folded, {}, *this), true);

		auto runtime = build(Expression::varOf(0));
		auto type = checkTypes(runtime, {input}, *this);
		ASSERT_TRUE(type.isConcrete());
		auto result = evaluate(runtime, runtime.top, State(0, Value::intOf(0)));
		EXPECT_TRUE(result.ref.isUndef());
		EXPECT_TRUE(result.val.isUnstable());
		EXPECT_TRUE(result.val.signature == type);
	}
	EXPECT_TRUE(is_clean());
}

TEST_F(ArithmeticRegistry, SharedCarrySurvivesFoldingAndRuntimeEvaluation) {
	Signature input = numeric(Signature::INTEGER, 4, 0, 2, false, 7);
	for (int x = 0; x < 16; ++x) {
		SCOPED_TRACE(x);
		SimpleOperationSet ops;
		Value literal = Value::intOf(x);
		literal.signature = input;
		vector<Operand> roots;
		for (Operand arg : {Operand(literal), Operand::varOf(0)}) {
			Operand sum = ops.pushExpr(Operation(Operation::ADD, {1, arg}));
			roots.push_back(sum);
			roots.push_back(ops.pushExpr(Operation(Operation::DIGIT, {sum, 4})));
			roots.push_back(ops.pushExpr(Operation(Operation::SHIFT_LEFT, {sum, 1})));
			roots.push_back(ops.pushExpr(Operation(Operation::SUBTRACT, {sum, 2})));
			roots.push_back(ops.pushExpr(Operation(Operation::MULTIPLY, {sum, 2})));
		}
		auto types = checkTypes(ops, roots, {input}, *this);
		auto results = evaluate(ops, roots, State(0, Value::intOf(x)));
		int sum = x + 1;
		vector<int> expected = {sum, sum / 16, (sum * 2) % 32, sum - 2, sum * 2};
		// Subtraction sees the full five-bit sum range, including 0 and 31.
		vector<int> widths = {5, 1, 5, 6, 7};
		ASSERT_EQ(types.size(), roots.size());
		ASSERT_EQ(results.size(), roots.size());
		for (size_t i = 0; i < expected.size(); ++i) {
			SCOPED_TRACE(i);
			size_t j = i + expected.size();
			ASSERT_TRUE(roots[i].isConst());
			ASSERT_TRUE(roots[j].isExpr());
			EXPECT_TRUE(types[i].isConcrete());
			EXPECT_TRUE(types[i] == types[j]);
			for (size_t k : {i, j}) {
				EXPECT_EQ(types[k].kind, Signature::INTEGER);
				EXPECT_EQ(types[k].width, widths[i]);
				EXPECT_EQ(types[k].offset, 0);
				EXPECT_EQ(types[k].radix, 2);
				EXPECT_EQ(types[k].isSigned, i == 3);
				EXPECT_TRUE(results[k].ref.isUndef());
				EXPECT_TRUE(results[k].val.signature == types[k]);
				EXPECT_TRUE(sameData(results[k].val, Value::intOf(expected[i])));
			}
			EXPECT_TRUE(areSame(roots[i].cnst, results[j].val));
		}
		EXPECT_TRUE(checkTypes(ops, roots, {input}, *this) == types);
	}
	EXPECT_TRUE(is_clean());
}

TEST_F(ArithmeticRegistry, SharedFractionalSumUsesItsOwnGridAtEveryUse) {
	Signature input = numeric(Signature::REAL, 4, -1, 2, true, 7);
	for (int steps = -8; steps <= 7; ++steps) {
		SCOPED_TRACE(steps);
		SimpleOperationSet ops;
		double x = steps * 0.5;
		Value literal = Value::realOf(x);
		literal.signature = input;
		vector<Operand> roots;
		for (Operand arg : {Operand(literal), Operand::varOf(0)}) {
			Operand sum = ops.pushExpr(Operation(Operation::ADD, {arg, 0.25}));
			roots.push_back(sum);
			roots.push_back(ops.pushExpr(Operation(Operation::SHIFT_RIGHT, {sum, 1})));
			roots.push_back(ops.pushExpr(Operation(Operation::MULTIPLY, {sum, 0.5})));
		}
		auto types = checkTypes(ops, roots, {input}, *this);
		auto results = evaluate(ops, roots, State(0, Value::realOf(x)));
		// The shift floors to quarters. Multiplication retains the eighth.
		vector<double> expected = {x + 0.25, x / 2, x / 2 + 0.125};
		ASSERT_EQ(types.size(), roots.size());
		ASSERT_EQ(results.size(), roots.size());
		for (size_t i = 0; i < expected.size(); ++i) {
			SCOPED_TRACE(i);
			size_t j = i + expected.size();
			ASSERT_TRUE(roots[i].isConst());
			ASSERT_TRUE(roots[j].isExpr());
			EXPECT_TRUE(types[i].isConcrete());
			EXPECT_TRUE(types[i] == types[j]);
			for (size_t k : {i, j}) {
				EXPECT_EQ(types[k].kind, Signature::REAL);
				EXPECT_EQ(types[k].width, i == 2 ? 6 : 5);
				EXPECT_EQ(types[k].offset, i == 2 ? -3 : -2);
				EXPECT_EQ(types[k].radix, 2);
				EXPECT_TRUE(types[k].isSigned);
				EXPECT_TRUE(results[k].ref.isUndef());
				EXPECT_TRUE(results[k].val.signature == types[k]);
				EXPECT_TRUE(sameData(results[k].val, Value::realOf(expected[i])));
			}
			EXPECT_TRUE(areSame(roots[i].cnst, results[j].val));
		}
		EXPECT_TRUE(checkTypes(ops, roots, {input}, *this) == types);
	}
	EXPECT_TRUE(is_clean());
}

TEST_F(ArithmeticRegistry, DigitReadsStoredDigitsWithoutForwardingReferences) {
	Signature count = numeric(Signature::INTEGER, 8, 0, 2, true, 9);
	auto check = [&](Signature sig, Value data, int position, int expected) {
		data.signature = sig;
		Expression folded = digit(Expression(data), Expression::intOf(position));
		Signature output = checkTypes(folded, {}, *this);
		ASSERT_TRUE(output.isConcrete());
		EXPECT_EQ(output.kind, Signature::INTEGER);
		EXPECT_EQ(output.width, 1);
		EXPECT_EQ(output.offset, 0);
		EXPECT_EQ(output.radix, sig.radix);
		EXPECT_FALSE(output.isSigned);
		EXPECT_EQ(requests.back().first, sig.id);
		ASSERT_TRUE(folded.top.isConst());
		EXPECT_TRUE(sameData(folded.top.cnst, Value::intOf(expected)));
		Expression dynamic = digit(Expression::varOf(0), Expression::varOf(1));
		ASSERT_TRUE(checkTypes(dynamic, {sig, count}, *this) == output);
		data.signature = Signature(Signature::UNKNOWN);
		State state(0, data);
		state.push_back(Value::intOf(position));
		auto result = evaluate(dynamic, dynamic.top, state);
		EXPECT_TRUE(result.ref.isUndef());
		EXPECT_TRUE(areSame(result.val, folded.top.cnst));
		for (int i : {-1, sig.width}) {
			state.values[1] = Value::intOf(i);
			EXPECT_TRUE(evaluate(dynamic, dynamic.top, state).val.isUnstable());
		}
		for (Value v : {Value::gnd(Value::INT), Value::U(Value::INT), Value::X(Value::INT)}) {
			state.values[1] = v;
			EXPECT_EQ(evaluate(dynamic, dynamic.top, state).val.state, v.state);
			state.values[1] = Value::intOf(position);
			state.values[0] = v;
			EXPECT_EQ(evaluate(dynamic, dynamic.top, state).val.state, v.state);
			state.values[0] = data;
		}
	};
	Signature fixed = numeric(Signature::REAL, 4, -1, 2, true, 7);
	check(fixed, -1.5, 0, 1);
	check(fixed, -1.5, 1, 0);
	check(fixed, -1.5, 3, 1);
	check(fixed, 2, 2, 1);
	check(numeric(Signature::INTEGER, 64, 0, 2, true, 8), INT64_MIN, 63, 1);
	Signature decimal = numeric(Signature::REAL, 3, -1, 10, true, 10);
	check(decimal, 12.3, 0, 3);
	check(decimal, 12.3, 1, 2);
	check(decimal, 12.3, 2, 1);
	// -123 steps are stored as 877 in three decimal digits.
	check(decimal, -12.3, 0, 7);
	check(decimal, -12.3, 1, 7);
	check(decimal, -12.3, 2, 8);
	check(decimal, -2, 0, 0);
	check(decimal, -2, 1, 8);
	check(numeric(Signature::INTEGER, 3, 0, 3, true, 11), -5, 1, 1);
	check(numeric(Signature::REAL, 2, 1, 10, false, 12), 370, 0, 7);
	EXPECT_TRUE(is_clean());
}

TEST_F(ArithmeticRegistry, DigitRejectsInvalidEncodingsAndFoldedPositions) {
	Signature byte = numeric(Signature::INTEGER, 8);
	Signature integer(Signature::INTEGER);
	Signature array = byte;
	array.bounds = {2};
	for (auto bad : {integer, array, numeric(Signature::REAL, 8, -1, 1), Signature(Signature::BOOL, boolId)}) {
		expectFailure(Operation::getSignature(Operation::DIGIT, {bad, integer}, *this), true);
	}
	for (auto bad : {array, Signature(Signature::REAL), Signature(Signature::BOOL)}) {
		expectFailure(Operation::getSignature(Operation::DIGIT, {byte, bad}, *this), true);
	}
	for (int i : {-1, 8}) {
		auto expr = digit(Expression::varOf(0), Expression::intOf(i-1) + Expression::intOf(1));
		expectFailure(checkTypes(expr, {byte}, *this), true);
	}
}

TEST_F(ArithmeticRegistry, ShiftsObserveTheEncodingBeforeTheShift) {
	Signature byte = numeric(Signature::INTEGER, 8, 0, 2, false, 1);
	Signature wide = numeric(Signature::INTEGER, 9, 0, 2, false, 2);
	Signature count = numeric(Signature::INTEGER, 16, 0, 2, true, 3);
	SimpleOperationSet ops;
	Operand x = Operand::varOf(0), n = Operand::varOf(1);
	Operand target = Value::typeOf("", wide);
	Operand widened = ops.pushExpr(Operation(Operation::CAST, {target, x}));
	Operand shifted = ops.pushExpr(Operation(Operation::SHIFT_LEFT, {x, Operand::intOf(1)}));
	vector<Operand> roots = {shifted, ops.pushExpr(Operation(Operation::SHIFT_LEFT, {x, n})),
		ops.pushExpr(Operation(Operation::SHIFT_LEFT, {widened, n})),
		ops.pushExpr(Operation(Operation::CAST, {target, shifted}))};
	vector<Signature> expected = {byte, byte, wide, wide};
	ASSERT_TRUE(checkTypes(ops, roots, {byte, count}, *this) == expected);
	State state(0, Value::intOf(200));
	state.values[0].signature = wide;
	state.push_back(Value::intOf(1));
	for (size_t i = 0; i < roots.size(); ++i) {
		Value result = evaluate(ops, roots[i], state).val;
		EXPECT_TRUE(result.signature == expected[i]);
		EXPECT_EQ(result.signature.width, expected[i].width);
		EXPECT_EQ(result.ival, i == 2 ? 400 : 144);
	}
	for (Value countValue : {Value::gnd(Value::INT), Value::U(Value::INT), Value::X(Value::INT)}) {
		state.values[1] = countValue;
		EXPECT_TRUE(sameData(evaluate(ops, roots[1], state).val, countValue));
	}
	state.values[1] = Value::intOf(-1);
	EXPECT_TRUE(evaluate(ops, roots[1], state).val.isUnstable());
	EXPECT_TRUE(is_clean());
}

TEST_F(ArithmeticRegistry, ShiftsFoldAndEvaluateOnTheSameGrid) {
	Signature byte = numeric(Signature::INTEGER, 8);
	Signature sign = numeric(Signature::INTEGER, 8, 0, 2, true, 1);
	Signature fixed = numeric(Signature::REAL, 4, -1, 2, true, 2);
	auto check = [&](int op, Signature sig, Value input, int count, Value expected) {
		SimpleOperationSet ops;
		input.signature = sig;
		Operand n = Operand::intOf(count);
		vector<Operand> roots = {ops.pushExpr(Operation(op, {input, n})),
			ops.pushExpr(Operation(op, {Operand::varOf(0), n}))};
		ASSERT_TRUE(checkTypes(ops, roots, {sig}, *this) == vector<Signature>({sig, sig}));
		ASSERT_TRUE(roots[0].isConst());
		EXPECT_TRUE(roots[0].cnst.signature == sig);
		EXPECT_TRUE(sameData(roots[0].cnst, expected));
		input.signature = Signature(Signature::UNKNOWN);
		Value result = evaluate(ops, roots[1], State(0, input)).val;
		EXPECT_TRUE(areSame(result, roots[0].cnst));
		EXPECT_EQ(result.signature.offset, sig.offset);
		EXPECT_EQ(result.signature.isSigned, sig.isSigned);
	};
	Signature wide = numeric(Signature::INTEGER, 64, 0, 2, true, 3);
	check(Operation::SHIFT_LEFT, wide, 1, 63, std::numeric_limits<int64_t>::min());
	check(Operation::SHIFT_LEFT, wide, std::numeric_limits<int64_t>::max(), 1, -2);
	check(Operation::SHIFT_RIGHT, wide, -1, 64, -1);
	check(Operation::SHIFT_LEFT, byte, 200, 0, 200);
	check(Operation::SHIFT_LEFT, byte, 200, 1, 144);
	check(Operation::SHIFT_LEFT, byte, 200, 8, 0);
	check(Operation::SHIFT_RIGHT, byte, 200, 1, 100);
	check(Operation::SHIFT_RIGHT, byte, 200, 80, 0);
	check(Operation::SHIFT_LEFT, sign, 64, 1, -128);
	check(Operation::SHIFT_LEFT, sign, -128, 1, 0);
	check(Operation::SHIFT_RIGHT, sign, -3, 1, -2);
	check(Operation::SHIFT_RIGHT, sign, -3, 8, -1);
	check(Operation::SHIFT_RIGHT, sign, 127, 8, 0);
	check(Operation::SHIFT_LEFT, fixed, 2.5, 1, -3.0);
	check(Operation::SHIFT_RIGHT, fixed, 3, 1, 1.5);
	check(Operation::SHIFT_RIGHT, fixed, -1.5, 1, -1.0);
	check(Operation::SHIFT_RIGHT, fixed, -1.5, 99, -0.5);
	Signature decimal = numeric(Signature::REAL, 3, -1, 10, true, 4);
	check(Operation::SHIFT_LEFT, decimal, 12.3, 1, 23.0);
	check(Operation::SHIFT_LEFT, decimal, 4.9, 1, 49.0);
	check(Operation::SHIFT_LEFT, decimal, 5.0, 1, -50.0);
	check(Operation::SHIFT_RIGHT, decimal, -1.1, 1, -0.2);
	check(Operation::SHIFT_RIGHT, decimal, 0.3, 0, 0.3);
	check(Operation::SHIFT_RIGHT, decimal, -0.1, 3, -0.1);
	Signature ternary = numeric(Signature::INTEGER, 3, 0, 3, true, 5);
	check(Operation::SHIFT_LEFT, ternary, 5, 1, -12);
	check(Operation::SHIFT_RIGHT, ternary, -5, 1, -2);
	check(Operation::SHIFT_LEFT, ternary, -5, 3, 0);
	EXPECT_TRUE(is_clean());
}

TEST_F(BooleanTyping, ShiftsRejectInvalidOperandsAndFoldedNegativeCounts) {
	Signature byte = numeric(Signature::INTEGER, 8);
	Signature integer(Signature::INTEGER);
	Signature array = byte;
	array.bounds = {2};
	for (int op : {Operation::SHIFT_LEFT, Operation::SHIFT_RIGHT}) {
		expectFailure(Operation::getSignature(op, {byte}), false);
		for (auto bad : {integer, array, Signature(Signature::INTEGER, 1), numeric(Signature::REAL, 8, -1, 1)}) {
			expectFailure(Operation::getSignature(op, {bad, integer}), true);
		}
		for (auto bad : {array, Signature(Signature::REAL), Signature(Signature::BOOL)}) {
			expectFailure(Operation::getSignature(op, {byte, bad}), true);
		}
		SimpleOperationSet ops;
		Operand count = ops.pushExpr(Operation(Operation::NEGATION, {Operand::intOf(1)}));
		vector<Operand> roots = {ops.pushExpr(Operation(op, {Operand::varOf(0), count}))};
		expectFailure(checkTypes(ops, roots, {byte}, *this).front(), true);
	}
}

TEST(NumericConversion, OnlyQuantizesAfterResolution) {
	Signature request(Signature::INTEGER);
	request.width = 8;
	EXPECT_TRUE(request.hasNumericEncoding());
	EXPECT_FALSE(request.isConcrete());
	EXPECT_EQ(convertNumeric(256, request).ival, 256);
	request.id = 42;
	EXPECT_EQ(convertNumeric(256, request).ival, 0);
}

TEST_F(BooleanTyping, OrderingChecksKindsAndConcreteRadices) {
	Signature integer(Signature::INTEGER), real(Signature::REAL), flag(Signature::BOOL, boolId);
	Signature byte = numeric(Signature::INTEGER, 8);
	Signature fixed = numeric(Signature::REAL, 16, -3, 2, true, 2);
	Signature decimal = numeric(Signature::REAL, 8, -1, 10, false, 3);
	for (auto op : {Operation::LESS, Operation::LESS_EQUAL, Operation::GREATER, Operation::GREATER_EQUAL}) {
		expectFailure(Operation::getSignature(op, {integer}), false);
		expectFailure(Operation::getSignature(op, {integer, byte}), false);
		for (auto kind : {integer, real}) {
			EXPECT_TRUE(Operation::getSignature(op, {kind, kind}) == Signature(Signature::BOOL));
			EXPECT_TRUE(Operation::getSignature(op, {kind, fixed}, *this) == flag);
			expectFailure(Operation::getSignature(op, {kind, kind, kind}), false);
		}
		EXPECT_TRUE(Operation::getSignature(op, {byte, fixed}, *this) == flag);
		EXPECT_TRUE(Operation::getSignature(op, {fixed, byte}, *this) == flag);
		EXPECT_TRUE(Operation::getSignature(op, {decimal, integer}, *this) == flag);
		expectFailure(Operation::getSignature(op, {decimal, fixed}, *this), true);
		expectFailure(Operation::getSignature(op, {integer, real}, *this), true);
		expectFailure(Operation::getSignature(op, {real, byte}, *this), true);
		for (auto bad : {Signature(Signature::BOOL), Signature(Signature::WIRE), Signature(Signature::TYPE, 7),
				Signature(Signature::TERM, 8), Signature(Signature::INTEGER, 9, {2})}) {
			expectFailure(Operation::getSignature(op, {byte, bad}, *this), true);
		}
	}
}

TEST_F(BooleanTyping, OrderingPreservesLargeLiteralsAndFoldsMixedPayloads) {
	SimpleOperationSet ops;
	Signature byte = numeric(Signature::INTEGER, 8);
	Signature flag(Signature::BOOL, boolId);
	Value fraction = Value::realOf(-0.25);
	fraction.signature = numeric(Signature::REAL, 8, -2, 2, true, 2);
	vector<Operand> roots;
	for (auto op : {Operation::LESS, Operation::LESS_EQUAL, Operation::GREATER, Operation::GREATER_EQUAL}) {
		roots.push_back(ops.pushExpr(Operation(op, {Operand::varOf(0), 1000})));
		roots.push_back(ops.pushExpr(Operation(op, {fraction, 0})));
		roots.push_back(ops.pushExpr(Operation(op, {0, 0})));
	}
	auto results = checkTypes(ops, roots, {byte}, *this);
	for (size_t i = 0; i < roots.size(); i += 3) {
		EXPECT_TRUE(results[i] == flag);
		EXPECT_TRUE(results[i+1] == flag);
		EXPECT_TRUE(results[i+2] == Signature(Signature::BOOL));
		ASSERT_TRUE(roots[i].isExpr());
		EXPECT_TRUE(ops.getExpr(roots[i].index)->operands[1] == Operand::intOf(1000));
		EXPECT_TRUE(sameData(evaluate(ops, roots[i], State(0, Value::intOf(255))).val, Value::boolOf(i < 6)));
		ASSERT_TRUE(roots[i+1].isConst());
		EXPECT_TRUE(sameData(roots[i+1].cnst, Value::boolOf(i < 6)));
		EXPECT_TRUE(roots[i+2] == Operand::boolOf(i == 3 or i == 9));
	}
	EXPECT_TRUE(checkTypes(ops, roots, {byte}, *this) == results);
	EXPECT_TRUE(is_clean());
}

TEST_F(BooleanTyping, OrderingComparesMixedPayloadsWithoutRounding) {
	Value larger = Value::intOf(9007199254740993LL);
	Value smaller = Value::realOf(0x1p53);
	EXPECT_TRUE((larger > smaller).isTrue());
	EXPECT_TRUE((smaller < larger).isTrue());
	EXPECT_TRUE(sameData(larger <= smaller, Value::boolOf(false)));
	EXPECT_TRUE(sameData(smaller >= larger, Value::boolOf(false)));
	EXPECT_TRUE((Value::intOf(INT64_MAX) < Value::realOf(0x1p63)).isTrue());
	EXPECT_TRUE((Value::realOf(-0x1p63) >= Value::intOf(INT64_MIN)).isTrue());
	for (Value input : {Value::gnd(Value::REAL), Value::U(Value::REAL), Value::X(Value::REAL)}) {
		Value result = larger <= input;
		EXPECT_EQ(result.type, Value::BOOL);
		EXPECT_EQ(result.state, input.state);
	}
}

TEST_F(BooleanTyping, SignTestRequiresOneNumericScalar) {
	Signature integer(Signature::INTEGER);
	expectFailure(Operation::getSignature(Operation::NEGATIVE, {}), false);
	expectFailure(Operation::getSignature(Operation::NEGATIVE, {integer, integer}), false);
	expectFailure(Operation::getSignature(Operation::NEGATIVE, {numeric(Signature::INTEGER, 8)}), false);
	for (Signature bad : {Signature(Signature::BOOL), Signature(Signature::WIRE),
			Signature(Signature::TYPE, 7), Signature(Signature::TERM, 8), Signature(Signature::INTEGER, 9, {2})}) {
		expectFailure(Operation::getSignature(Operation::NEGATIVE, {bad}, *this), true);
	}
}

TEST_F(ArithmeticRegistry, MixedArithmeticUsesRemappedValuesAndSharedBounds) {
	Signature byte = numeric(Signature::INTEGER, 8, 0, 2, false, 7);
	Signature flag(Signature::BOOL, boolId);
	SimpleOperationSet ops;
	Operand x = Operand::varOf(0);
	Operand thousand = ops.pushExpr(Operation(Operation::ADD, {400, 600}));
	Operand choice = ops.pushExpr(Operation(Operation::TERNARY, {Operand::varOf(1), thousand, 2000}));
	vector<Operand> roots = {
		ops.pushExpr(Operation(Operation::ADD, {x, 0})),
		ops.pushExpr(Operation(Operation::ADD, {1, x})),
		ops.pushExpr(Operation(Operation::ADD, {x, thousand})),
		ops.pushExpr(Operation(Operation::ADD, {1000, x})),
		ops.pushExpr(Operation(Operation::ADD, {choice, x})),
		ops.pushExpr(Operation(Operation::SUBTRACT, {x, 1})),
		ops.pushExpr(Operation(Operation::SUBTRACT, {1000, 1, x})),
		ops.pushExpr(Operation(Operation::SUBTRACT, {x, 1000, 1})),
		ops.pushExpr(Operation(Operation::MULTIPLY, {choice, x})),
		ops.pushExpr(Operation(Operation::MULTIPLY, {x, 0})),
		ops.pushExpr(Operation(Operation::INTDIV, {x, 2})),
		ops.pushExpr(Operation(Operation::INTMOD, {1000, x})), choice};
	auto expected = checkTypes(ops, roots, {byte, flag}, *this);
	for (auto &request : requests) EXPECT_EQ(request.first, byte.id);
	vector<int> widths = {8, 9, 11, 11, 12, 9, 11, 11, 19, 9, 8, 8, 0};
	for (int pass = 0; pass < 3; ++pass) {
		auto types = checkTypes(ops, roots, {byte, flag}, *this);
		ASSERT_TRUE(types == expected);
		for (int n : {1000, 2000}) {
			State state(0, Value::intOf(255));
			state.push_back(Value::boolOf(n == 1000));
			vector<int> values = {255, 256, 1255, 1255, 255+n, 254, 744, -746, n*255, 0, 127, 235, n};
			for (size_t i = 0; i < roots.size(); ++i) {
				SCOPED_TRACE(i);
				EXPECT_EQ(types[i].width, widths[i]);
				EXPECT_EQ(types[i].isSigned, i >= 5 and i <= 7);
				EXPECT_EQ(types[i].offset, 0);
				EXPECT_EQ(types[i].radix, 2);
				EXPECT_EQ(evaluate(ops, roots[i], state).val.ival, values[i]);
			}
		}
		for (Value v : {Value::gnd(Value::INT), Value::U(Value::INT), Value::X(Value::INT)}) {
			EXPECT_TRUE(sameData(evaluate(ops, roots[9], State(0, v)).val, v));
		}
		roots = tidy(ops, roots).map(roots);
	}
	EXPECT_TRUE(is_clean());
}

TEST_F(ArithmeticRegistry, MixedBoundsKeepExactIntegerEndpoints) {
	Signature bit = numeric(Signature::INTEGER, 1);
	Expression x = Expression::varOf(0);
	Expression sum = x + Expression::intOf(INT64_MAX - 1);
	EXPECT_EQ(checkTypes(sum, {bit}, *this).width, 63);
	Expression negative = Expression::intOf(INT64_MIN) + x;
	EXPECT_EQ(checkTypes(negative, {bit}, *this).width, 64);
	Expression difference = x - Expression::intOf(INT64_MIN);
	EXPECT_EQ(checkTypes(difference, {bit}, *this).width, 65);
	EXPECT_TRUE(is_clean());
	Expression unknown = x + Expression::U(Value::INT);
	expectFailure(checkTypes(unknown, {bit}, *this), true);
}

TEST_F(ArithmeticRegistry, MixedFixedPointUsesFiniteDecimalGrids) {
	auto check = [&](int func, int radix, double literal, int offset, double expected) {
		SimpleOperationSet ops;
		Value three = Value::realOf(3);
		three.signature = numeric(Signature::REAL, 8, 0, radix, false, 7);
		vector<Operand> roots = {ops.pushExpr(Operation(func, {three, literal})),
			ops.pushExpr(Operation(func, {Operand::varOf(0), literal}))};
		auto types = checkTypes(ops, roots, {three.signature}, *this);
		ASSERT_TRUE(types[0].isConcrete());
		EXPECT_TRUE(types[0] == types[1]);
		EXPECT_EQ(types[0].offset, offset);
		EXPECT_EQ(types[0].radix, radix);
		ASSERT_TRUE(roots[0].isConst());
		EXPECT_DOUBLE_EQ(roots[0].cnst.rval, expected);
		EXPECT_DOUBLE_EQ(evaluate(ops, roots[1], State(0, three)).val.rval, expected);
	};
	check(Operation::ADD, 2, 0.25, -2, 3.25);
	check(Operation::SUBTRACT, 10, 0.1, -1, 2.9);
	check(Operation::MULTIPLY, 2, -0.125, -3, -0.375);
	check(Operation::INTDIV, 2, 1.25, -2, 2.25);
	check(Operation::INTDIV, 10, 0.1, -1, 30);
	Signature fixed = numeric(Signature::REAL, 8, -1);
	Expression x = Expression::varOf(0);
	Expression quotient(Operation::INTDIV, vector<Expression>{Expression::realOf(1.25), x});
	EXPECT_EQ(checkTypes(quotient, {fixed}, *this).offset, -2);
	State state(0, Value::realOf(3));
	EXPECT_DOUBLE_EQ(evaluate(quotient, quotient.top, state).val.rval, 0.25);
	Expression half(Operation::INTDIV, vector<Expression>{x, Expression::intOf(2)});
	EXPECT_EQ(checkTypes(half, {fixed}, *this).offset, -1);
	EXPECT_DOUBLE_EQ(evaluate(half, half.top, state).val.rval, 1.5);
	EXPECT_TRUE(is_clean());
	Signature binary = numeric(Signature::REAL, 8);
	for (double v : {0.1, std::numeric_limits<double>::infinity()}) {
		Expression sum = Expression::varOf(0) + Expression::realOf(v);
		expectFailure(checkTypes(sum, {binary}, *this), true);
	}
	Expression sum = Expression::varOf(0) + Expression::realOf(1.0);
	expectFailure(checkTypes(sum, {numeric(Signature::INTEGER, 8)}, *this), true);
}

TEST_F(ArithmeticRegistry, MixedRealChoicesKeepInteriorPrecisionAtEachUse) {
	Signature binary = numeric(Signature::REAL, 8, 0, 2, false, 7);
	Signature decimal = numeric(Signature::REAL, 8, 0, 10, false, 8);
	Signature flag(Signature::BOOL, boolId);
	SimpleOperationSet ops;
	auto inner = ops.pushExpr(Operation(Operation::TERNARY, {Operand::varOf(0), 0.0, 0.125}));
	auto choice = ops.pushExpr(Operation(Operation::TERNARY, {Operand::varOf(1), inner, 1.0}));
	vector<Operand> roots = {ops.pushExpr(Operation(Operation::ADD, {Operand::varOf(2), choice})),
		ops.pushExpr(Operation(Operation::ADD, {choice, Operand::varOf(3)})), choice};
	for (int pass = 0; pass < 2; ++pass) {
		auto types = checkTypes(ops, roots, {flag, flag, binary, decimal}, *this);
		EXPECT_TRUE(types[2].isUnconstrained());
		State state(0, Value::boolOf(false));
		state.push_back(Value::boolOf(true));
		state.push_back(Value::realOf(3));
		state.push_back(Value::realOf(3));
		for (int i : {0, 1}) {
			EXPECT_EQ(types[i].radix, i ? 10 : 2);
			EXPECT_EQ(types[i].offset, -3);
			EXPECT_EQ(types[i].width, 12);
			EXPECT_DOUBLE_EQ(evaluate(ops, roots[i], state).val.rval, 3.125);
		}
	}
	EXPECT_TRUE(is_clean());

	SimpleOperationSet invalid;
	inner = invalid.pushExpr(Operation(Operation::TERNARY, {Operand::varOf(0), 0.0, 0.1}));
	choice = invalid.pushExpr(Operation(Operation::TERNARY, {Operand::varOf(1), inner, 1.0}));
	roots = {invalid.pushExpr(Operation(Operation::ADD, {Operand::varOf(2), choice}))};
	expectFailure(checkTypes(invalid, roots, {flag, flag, binary}, *this)[0], true);
}

TEST_F(ArithmeticRegistry, MixedDivisionRoundsOnTheGridOfAllBranches) {
	SimpleOperationSet ops;
	auto choice = ops.pushExpr(Operation(Operation::TERNARY, {Operand::varOf(0), 1.0, 0.125}));
	Operand x = Operand::varOf(1);
	vector<Operand> roots = {ops.pushExpr(Operation(Operation::INTDIV, {choice, x})),
		ops.pushExpr(Operation(Operation::INTDIV, {x, choice}))};
	Signature flag(Signature::BOOL, boolId);
	Signature fixed = numeric(Signature::REAL, 8, 0, 2, false, 7);
	auto types = checkTypes(ops, roots, {flag, fixed}, *this);
	for (auto &type : types) ASSERT_EQ(type.offset, -3);
	State state(0, Value::boolOf(true));
	state.push_back(Value::realOf(3));
	EXPECT_DOUBLE_EQ(evaluate(ops, roots[0], state).val.rval, 0.25);
	EXPECT_DOUBLE_EQ(evaluate(ops, roots[1], state).val.rval, 3);
	state.values[0] = Value::boolOf(false);
	EXPECT_DOUBLE_EQ(evaluate(ops, roots[0], state).val.rval, 0);
	EXPECT_DOUBLE_EQ(evaluate(ops, roots[1], state).val.rval, 24);
	EXPECT_TRUE(is_clean());
}

TEST_F(ArithmeticRegistry, MixedDivisionUsesExactLiteralStepCount) {
	SimpleOperationSet ops;
	Value three = Value::intOf(3);
	three.signature = numeric(Signature::REAL, 8, 0, 20, false, 7);
	Operand literal = Operand::realOf(1.0000000000001);
	vector<Operand> roots = {ops.pushExpr(Operation(Operation::INTDIV, {literal, three})),
		ops.pushExpr(Operation(Operation::INTDIV, {literal, Operand::varOf(0)}))};
	auto results = checkTypes(ops, roots, {three.signature}, *this);
	ASSERT_EQ(results[0].offset, -13);
	ASSERT_TRUE(roots[0].isConst());
	// The shortest decimal gives 81920000000008192 steps of 20^-13.
	// Reconstructing that count from the double loses seven steps.
	EXPECT_EQ(roots[0].cnst.rval, 0.3333333333333667);
	EXPECT_EQ(evaluate(ops, roots[1], State(0, three)).val.rval, 0.3333333333333667);
	EXPECT_TRUE(is_clean());
}

TEST(NumericInference, RangesRequireKnownOpenValues) {
	for (int64_t value : vector<int64_t>{INT64_MIN, INT64_MAX, 9007199254740993LL, -9007199254740993LL}) {
		auto range = Range::get(Operand::intOf(value), {});
		EXPECT_EQ(range.lower, value);
		EXPECT_EQ(range.upper, value);
		EXPECT_EQ(range.offset, 0);
	}
	Value typed = Value::intOf(42);
	typed.signature = numeric(Signature::INTEGER, 8);
	for (Operand arg : vector<Operand>{typed, Value::U(Value::INT), Value::X(Value::INT),
			Value::gnd(Value::INT), Operand::realOf(std::numeric_limits<double>::infinity()),
			Operand::realOf(std::numeric_limits<double>::quiet_NaN()), Operand::varOf(0), Operand::exprOf(1)}) {
		EXPECT_FALSE(Range::get(arg, {}).known());
	}
	Operation choice(Operation::TERNARY, {Operand::varOf(0), 1, Operand::exprOf(0)});
	choice.signature = Signature(Signature::INTEGER);
	EXPECT_FALSE(Range::infer(choice, {{}}).known());
	choice.signature = typed.signature;
	EXPECT_FALSE(Range::infer(choice, {{2, 3}}).known());
}

TEST(NumericInference, SyncPreservesThePayloadRange) {
	Operation gated(Operation::SYNC, {Operand::exprOf(0), Operand::varOf(0)});
	gated.signature = Signature(Signature::REAL);
	auto range = Range::infer(gated, {{-1750, 125, -3}});
	EXPECT_EQ(range.lower, -1750);
	EXPECT_EQ(range.upper, 125);
	EXPECT_EQ(range.offset, -3);
}

TEST(NumericInference, RangesIncludeFractionalBranches) {
	Operation choice(Operation::TERNARY, {Operand::varOf(0), 0.125, -1.75});
	choice.signature = Signature(Signature::REAL);
	auto range = Range::infer(choice, {});
	EXPECT_EQ(range.lower, -1750);
	EXPECT_EQ(range.upper, 125);
	EXPECT_EQ(range.offset, -3);

	Operation nested(Operation::TERNARY, {Operand::varOf(0), Operand::exprOf(0), 2.0});
	nested.signature = choice.signature;
	auto outer = Range::infer(nested, {range});
	EXPECT_EQ(outer.lower, -1750);
	EXPECT_EQ(outer.upper, 2000);
	EXPECT_EQ(outer.offset, -3);
	EXPECT_FALSE(Range::infer(nested, {{1, 1, -20}}).known());
}

TEST(NumericInference, DecimalRangesConvertExactlyAtEachUse) {
	auto value = Range::decimal(-0.125);
	auto binary = value.inRadix(2);
	EXPECT_EQ(binary.lower, -1);
	EXPECT_EQ(binary.upper, -1);
	EXPECT_EQ(binary.offset, -3);
	EXPECT_EQ(value.lower, -125);
	EXPECT_EQ(value.offset, -3);
	EXPECT_FALSE(Range::decimal(0.1).inRadix(2).known());
	EXPECT_EQ(Range::decimal(1e-20).offset, -20);
	EXPECT_FALSE(Range::decimal(1e20).known());
}

TEST_F(BooleanTyping, RangesFollowSharedChoicesAfterFolding) {
	SimpleOperationSet ops;
	Operand flag = Operand::varOf(0);
	Operand sum = ops.pushExpr(Operation(Operation::ADD, {400, 600}));
	Operand choice = ops.pushExpr(Operation(Operation::TERNARY, {flag, sum, 2000}));
	Operand alias = ops.pushExpr(Operation(Operation::IDENTITY, {choice}));
	Operand nested = ops.pushExpr(Operation(Operation::TERNARY, {Operand::varOf(1), -10, alias}));
	vector<Operand> roots = {choice, alias, nested};
	Signature boolean(Signature::BOOL, boolId);
	for (int pass = 0; pass < 2; ++pass) {
		auto results = checkTypes(ops, roots, {boolean, boolean}, *this);
		ASSERT_TRUE(results == vector<Signature>(3, Signature(Signature::INTEGER)));
		vector<Range> ranges;
		for (auto root : roots) {
			ASSERT_TRUE(root.isExpr());
			auto op = ops.getExpr(root.index);
			ASSERT_NE(op, nullptr);
			ranges.resize(root.index + 1);
			ranges[root.index] = Range::infer(*op, ranges);
			EXPECT_EQ(ranges[root.index].lower, root == nested ? -10 : 1000);
			EXPECT_EQ(ranges[root.index].upper, 2000);
		}
	}
	EXPECT_TRUE(is_clean());
}

TEST_F(BooleanTyping, SignTestOfRuntimeChoiceRemainsUnconstrained) {
	SimpleOperationSet ops;
	Operand choice = ops.pushExpr(Operation(Operation::TERNARY, {Operand::varOf(0), -1, 1}));
	vector<Operand> roots = {ops.pushExpr(Operation(Operation::NEGATIVE, {choice}))};
	auto results = checkTypes(ops, roots, {{Signature::BOOL, boolId}}, *this);
	EXPECT_TRUE(results.front() == Signature(Signature::BOOL));
	ASSERT_TRUE(roots.front().isExpr());
	for (bool flag : {true, false}) {
		EXPECT_EQ(evaluate(ops, roots.front(), State(0, Value::boolOf(flag))).val.isTrue(), flag);
	}
	EXPECT_TRUE(is_clean());
}

TEST_F(BooleanTyping, SignTestFoldsAndChecksRuntimeInputs) {
	for (Value input : {Value::intOf(-1), Value::intOf(0), Value::realOf(-0.25), Value::realOf(0.5),
			Value::gnd(Value::REAL), Value::U(Value::REAL), Value::X(Value::REAL)}) {
		SimpleOperationSet ops;
		vector<Operand> roots = {ops.pushExpr(Operation(Operation::NEGATIVE, {input})),
			ops.pushExpr(Operation(Operation::NEGATIVE, {Operand::varOf(0)}))};
		Signature source = input.type == Value::REAL ? numeric(Signature::REAL, 8, -2, 2, true)
			: numeric(Signature::INTEGER, 8, 0, 2, input.ival < 0);
		auto results = checkTypes(ops, roots, {source}, *this);
		EXPECT_TRUE(results[0] == Signature(Signature::BOOL));
		EXPECT_TRUE(results[1] == Signature(Signature::BOOL, boolId));
		ASSERT_TRUE(roots[0].isConst());
		Value folded = roots[0].cnst;
		EXPECT_EQ(folded.type, Value::BOOL);
		EXPECT_EQ(folded.state, input.state);
		if (input.isValid()) {
			EXPECT_EQ(folded.isTrue(), input.type == Value::REAL ? input.rval < 0 : input.ival < 0);
		}
		EXPECT_TRUE(sameData(evaluate(ops, roots[1], State(0, input)).val, folded));
		EXPECT_TRUE(checkTypes(ops, roots, {source}, *this) == results);
	}
	EXPECT_TRUE(is_clean());
}

TEST_F(BooleanTyping, BindsNumericConstantsToCompatibleScalarTypes) {
	Signature integer = scalarLiteral(Value::intOf(0));
	Signature real = scalarLiteral(Value::realOf(1.0));
	for (int id : {SignedInteger, UnsignedInteger, Fixed, UFixed, Real}) {
		Signature target = sample(id);
		EXPECT_TRUE(bindConstant(integer, target, *this) == target);
		if (id == SignedInteger or id == UnsignedInteger) {
			expectFailure(bindConstant(real, target, *this), true);
		} else {
			EXPECT_TRUE(bindConstant(real, target, *this) == target);
		}
	}
	EXPECT_TRUE(lookups.empty());
	EXPECT_TRUE(is_clean());
}

TEST_F(BooleanTyping, NumericEncodingIsCachedOutsideIdentity) {
	Signature target = fixedSignature(8, -1, 10).evaluate({}, *this);
	Signature bare(target.kind, target.id);
	EXPECT_EQ(bare.width, 0);
	EXPECT_EQ(bare.offset, 0);
	EXPECT_EQ(bare.radix, 2);
	EXPECT_FALSE(bare.isSigned);
	Value literal = Value::realOf(1.2);
	Signature bound = bindConstant(literal, target, *this);
	Signature inferred = bindConstant(Signature(Signature::REAL), target, *this);
	for (const Signature &sig : {bound, inferred, literal.signature}) {
		EXPECT_EQ(sig.width, 8);
		EXPECT_EQ(sig.offset, -1);
		EXPECT_EQ(sig.radix, 10);
		EXPECT_TRUE(sig.isSigned);
		EXPECT_TRUE(sig == bare);
		EXPECT_FALSE(sig != bare);
		EXPECT_FALSE(sig < bare);
		EXPECT_FALSE(bare < sig);
	}
	EXPECT_EQ(bare.width, 0);
	EXPECT_TRUE(is_clean());
}

TEST(NumericConversion, FloorsBeforeWrapping) {
	Signature half = numeric(Signature::REAL, 8, -1, 2, true);
	EXPECT_EQ(convertNumeric(1.75, half).rval, 1.5);
	EXPECT_EQ(convertNumeric(-1.75, half).rval, -2.0);
	EXPECT_EQ(convertNumeric(-64.25, half).rval, 63.5);
	EXPECT_EQ(convertNumeric(64, half).ival, -64);
	EXPECT_EQ(convertNumeric(-1, numeric(Signature::INTEGER, 8)).ival, 255);
	EXPECT_EQ(convertNumeric(128, numeric(Signature::INTEGER, 8, 0, 2, true)).ival, -128);
	EXPECT_EQ(convertNumeric(-501, numeric(Signature::REAL, 3, 0, 10, true)).ival, 499);
	EXPECT_EQ(convertNumeric(5, numeric(Signature::REAL, 2, 0, 3, true)).ival, -4);
	EXPECT_EQ(convertNumeric(-5, numeric(Signature::REAL, 2, 0, 3, true)).ival, 4);
	EXPECT_EQ(convertNumeric(1.2, numeric(Signature::REAL, 3, -1, 10)).rval, 1.2);
	EXPECT_EQ(convertNumeric(-0.01, numeric(Signature::REAL, 3, -1, 10)).rval, 99.9);
	EXPECT_EQ(convertNumeric(-3, numeric(Signature::REAL, 8, 1, 2, true)).ival, -4);
}

TEST_F(BooleanTyping, WarnsOnlyForKnownFixedPointPrecisionLoss) {
	auto check = [&](Value value, Signature target, bool warn) {
		Value original = value;
		testing::internal::CaptureStdout();
		Signature bound = bindConstant(value, target, *this);
		string output = testing::internal::GetCapturedStdout();
		if (warn) {
			EXPECT_NE(output.find("loses precision"), string::npos);
			EXPECT_EQ(output.find("warning: "), output.rfind("warning: "));
			flag_warnings(-1);
		} else {
			EXPECT_TRUE(output.empty()) << output;
		}
		EXPECT_TRUE(bound == target);
		EXPECT_TRUE(value.signature == target);
		EXPECT_TRUE(sameData(convertNumeric(original, target), value));
	};
	Signature half = fixedSignature(8, -1).evaluate({}, *this);
	Signature even = fixedSignature(64, 1).evaluate({}, *this);
	Signature decimal = sample(UFixed);
	check(Value::realOf(1.5), half, false);
	check(Value::realOf(-1.25), half, true);
	check(Value::realOf(1.2), decimal, false);
	check(Value::realOf(1.25), decimal, true);
	check(Value::intOf(3), even, true);
	check(Value::intOf(0), even, false);
	check(Value::intOf(std::numeric_limits<int64_t>::min()), even, false);
	check(Value::intOf(std::numeric_limits<int64_t>::max()), even, true);
	check(Value::realOf(1.25), Signature(Signature::REAL, Real), false);
	check(Value::gnd(Value::REAL), half, false);
	testing::internal::CaptureStdout();
	EXPECT_TRUE(bindConstant(Signature(Signature::REAL), half, *this) == half);
	EXPECT_TRUE(testing::internal::GetCapturedStdout().empty());
	EXPECT_TRUE(is_clean());
}

TEST_F(BooleanTyping, ChecksNumericRangeBeforeRoundingAndWarnsOnce) {
	auto check = [&](Signature target, Value value, string loss = "") {
		Value original = value;
		testing::internal::CaptureStdout();
		Signature bound = bindConstant(value, target, *this);
		string output = testing::internal::GetCapturedStdout();
		if (loss.empty()) {
			EXPECT_TRUE(output.empty()) << output;
		} else {
			EXPECT_NE(output.find("warning: "), string::npos);
			EXPECT_EQ(output.find("warning: "), output.rfind("warning: "));
			EXPECT_NE(output.find(loss), string::npos) << output;
			flag_warnings(-1);
		}
		EXPECT_TRUE(bound == target);
		EXPECT_TRUE(value.signature == target);
		EXPECT_TRUE(sameData(convertNumeric(original, target), value));
	};
	Signature word = fixedSignature(8).evaluate({}, *this);
	check(word, 127);
	check(word, -128);
	check(word, 128, "overflows");
	check(word, -129, "overflows");
	check(word, 127.25, "loses precision and overflows");
	check(word, -128.25, "loses precision and overflows");
	Signature byte = ufixedSignature(8).evaluate({}, *this);
	check(byte, 255);
	check(byte, 256, "overflows");
	check(byte, -1, "overflows");
	Signature decimal = fixedSignature(3, 0, 10).evaluate({}, *this);
	check(decimal, -500);
	check(decimal, 499);
	check(decimal, -501, "overflows");
	check(decimal, 500, "overflows");
	Signature tenths = ufixedSignature(3, -1, 10).evaluate({}, *this);
	check(tenths, 99.9);
	check(tenths, 100.0, "overflows");
	Signature half = fixedSignature(8, -1).evaluate({}, *this);
	check(half, 63.5);
	check(half, 64, "overflows");
	Signature even = fixedSignature(8, 1).evaluate({}, *this);
	check(even, 254);
	check(even, 255, "loses precision and overflows");
	Signature ternary = fixedSignature(2, 0, 3).evaluate({}, *this);
	check(ternary, -4);
	check(ternary, 4);
	check(ternary, -5, "overflows");
	check(ternary, 5, "overflows");
	Signature wide = fixedSignature(64).evaluate({}, *this);
	check(wide, Value::intOf(std::numeric_limits<int64_t>::max()));
	check(wide, Value::intOf(std::numeric_limits<int64_t>::min()));
	check(wide, Value::realOf(0x1p63), "overflows");
	check(sample(SignedInteger), Value::intOf(2147483648LL), "overflows");
	check(sample(UnsignedInteger), 65535);
	check(sample(UnsignedInteger), 65536, "overflows");
	check(Signature(Signature::REAL, Real), 1e100);
	EXPECT_TRUE(is_clean());
}

TEST_F(BooleanTyping, WarnsOnceWhenBindingSharedConstantAtLossyUse) {
	Signature word = fixedSignature(8).evaluate({}, *this);
	Signature half = fixedSignature(8, -1).evaluate({}, *this);
	SimpleOperationSet ops;
	Operand source = ops.pushExpr(Operation(Operation::ADD, {Operand::realOf(1.0), Operand::realOf(0.5)}));
	Operand array = ops.pushExpr(Operation(Operation::ARRAY, {Value::typeOf("fixed", half), source}));
	Operand comparison = ops.pushExpr(Operation(Operation::EQUAL, {source, Operand::varOf(0)}));
	vector<Operand> roots = {array, comparison, source};
	testing::internal::CaptureStdout();
	auto results = arithmetic::checkTypes(ops, roots, {word}, *this);
	auto again = arithmetic::checkTypes(ops, roots, {word}, *this);
	string output = testing::internal::GetCapturedStdout();
	EXPECT_NE(output.find("fixed<8,0,2> loses precision"), string::npos);
	EXPECT_EQ(output.find("warning: "), output.rfind("warning: "));
	flag_warnings(-1);
	EXPECT_TRUE(results == again);
	ASSERT_EQ(roots[0].cnst.arr.size(), 1u);
	EXPECT_TRUE(sameData(roots[0].cnst.arr.front(), Value::realOf(1.5)));
	ASSERT_NE(ops.getExpr(roots[1].index), nullptr);
	EXPECT_TRUE(sameData(ops.getExpr(roots[1].index)->operands.front().cnst, Value::realOf(1.0)));
	EXPECT_TRUE(roots[2] == Operand::realOf(1.5));
	EXPECT_TRUE(is_clean());
}

TEST_F(BooleanTyping, RejectsInvalidNumericBindings) {
	Signature point = SignatureTemplate("Point").evaluate({}, *this);
	Signature fixed(Signature::REAL, Fixed);
	for (Signature literal : {Signature(Signature::INTEGER), Signature(Signature::REAL)}) {
		for (Signature target : {point, Signature(Signature::BOOL, boolId), Signature(Signature::WIRE, wireId),
				Signature(Signature::REAL, Fixed, {0}), Signature(Signature::TERM, Fixed)}) {
			expectFailure(bindConstant(literal, target, *this), true);
		}
		expectFailure(bindConstant(Signature(literal.kind, -1, {1}), fixed, *this), true);
		EXPECT_TRUE(bindConstant(literal, fixed, TypeSet()) == fixed);
		expectFailure(bindConstant(literal, Signature(Signature::TYPE, 99), *this), true);
	}
}

TEST_F(ArithmeticRegistry, NarrowsOnlyTheAssignedUseOfASharedSum) {
	SimpleOperationSet ops;
	Signature byte = numeric(Signature::INTEGER, 8, 0, 2, false, 1);
	Operand x = Operand::varOf(0);
	Operand sum = ops.pushExpr(Operation(Operation::ADD, {x, x}));
	vector<Operand> roots = {sum, sum};
	auto inferred = checkTypes(ops, roots, {byte}, *this);
	ASSERT_EQ(inferred[0].width, 9);
	testing::internal::CaptureStdout();
	EXPECT_TRUE(checkRoot(ops, roots[0], inferred[0], byte) == byte);
	EXPECT_TRUE(testing::internal::GetCapturedStdout().empty());
	ASSERT_EQ(ops.size(), 2u);
	ASSERT_TRUE(roots[0].isExpr());
	const Operation *conversion = ops.getExpr(roots[0].index);
	EXPECT_EQ(conversion->func, Operation::CAST);
	EXPECT_TRUE(conversion->operands.back() == roots[1]);
	EXPECT_EQ(conversion->operands.back().signature(ops).width, 9);
	EXPECT_EQ(roots[0].signature(ops).width, 8);
	EXPECT_EQ(roots[1].signature(ops).width, 9);
	vector<Signature> expected = {byte, inferred[1]};
	EXPECT_TRUE(checkTypes(ops, roots, {byte}, *this) == expected);
	State state(0, Value::intOf(200));
	EXPECT_TRUE(sameData(evaluate(ops, roots[0], state).val, Value::intOf(144)));
	EXPECT_TRUE(sameData(evaluate(ops, roots[1], state).val, Value::intOf(400)));
	EXPECT_TRUE(is_clean());
}

TEST_F(ArithmeticRegistry, ConvertsKnownNumericRootsAndWarnsOnlyOnLoss) {
	SimpleOperationSet ops;
	Signature byte = numeric(Signature::INTEGER, 8, 0, 2, false, 1);
	Signature fixed = numeric(Signature::REAL, 12, -2, 2, true, 2);
	auto check = [&](Value input, Signature from, Signature to, Value expected, string loss) {
		input.signature = from;
		Operand root(input);
		testing::internal::CaptureStdout();
		EXPECT_TRUE(checkRoot(ops, root, from, to) == to);
		EXPECT_TRUE(checkRoot(ops, root, to, to) == to);
		string output = testing::internal::GetCapturedStdout();
		if (loss.empty()) {
			EXPECT_TRUE(output.empty()) << output;
		} else {
			EXPECT_NE(output.find(loss), string::npos) << output;
			EXPECT_EQ(output.find("warning: "), output.rfind("warning: "));
			flag_warnings(-1);
		}
		ASSERT_TRUE(root.isConst());
		EXPECT_TRUE(root.cnst.signature == to);
		EXPECT_TRUE(sameData(root.cnst, expected));
	};
	check(Value::realOf(1.5), fixed, byte, Value::intOf(1), "loses precision");
	check(Value::intOf(-1), fixed, byte, Value::intOf(255), "overflows");
	check(Value::intOf(255), byte, fixed, Value::intOf(255), "");
	EXPECT_EQ(ops.size(), 0u);
	EXPECT_TRUE(is_clean());
}

TEST_F(ArithmeticRegistry, RejectsImplicitRadixAndNonScalarConversions) {
	SimpleOperationSet ops;
	Operand root = Operand::varOf(0);
	Signature byte = numeric(Signature::INTEGER, 8, 0, 2, false, 1);
	Signature decimal = numeric(Signature::REAL, 4, -1, 10, true, 2);
	expectFailure(checkRoot(ops, root, byte, decimal), true);
	expectFailure(checkRoot(ops, root, byte, {Signature::TYPE, 3}), true);
	expectFailure(checkRoot(ops, root, {Signature::BOOL, boolId}, byte), true);
	Signature wide = numeric(Signature::INTEGER, 16, 0, 2, false, 4);
	byte.bounds = wide.bounds = {2};
	expectFailure(checkRoot(ops, root, byte, wide), true);
	EXPECT_TRUE(root == Operand::varOf(0));
	EXPECT_EQ(ops.size(), 0u);
	EXPECT_TRUE(is_clean());
}

TEST(NumericInference, ComputesEncodingsWithoutARegistry) {
	Signature byte = numeric(Signature::INTEGER, 8);
	Signature fraction = numeric(Signature::REAL, 8, -2, 2, true, 1);
	auto check = [](Signature result, int width, int offset) {
		EXPECT_EQ(result.id, -1);
		EXPECT_EQ(result.kind, Signature::REAL);
		EXPECT_EQ(result.width, width);
		EXPECT_EQ(result.offset, offset);
		EXPECT_EQ(result.radix, 2);
		EXPECT_TRUE(result.isSigned);
	};
	check(arithmetic::add({byte, fraction}), 12, -2);
	check(arithmetic::subtract({byte, fraction}), 12, -2);
	check(arithmetic::multiply({byte, fraction}), 16, -2);
	check(arithmetic::negation(fraction), 9, -2);
	EXPECT_EQ(arithmetic::add({byte}).id, byte.id);
}

TEST_F(ArithmeticRegistry, TidyPreservesWholeCheckedNumericResult) {
	Value eight = Value::intOf(8);
	eight.signature = numeric(Signature::INTEGER, 8);
	Expression sum = Expression(eight) + Expression(eight);
	// Supply the checked result directly because checkTypes also folds the sum.
	Operation op = *sum.getExpr(sum.top.index);
	op.signature = op.getSignature(vector<Signature>{}, {}, *this);
	sum.setExpr(op);
	requests.clear();
	sum.tidy();
	ASSERT_TRUE(sum.top.isConst());
	expectInteger(sum.top.cnst, 16);
	const Signature &result = sum.top.cnst.signature;
	EXPECT_TRUE(result == op.signature);
	EXPECT_EQ(result.width, 9);
	EXPECT_EQ(result.offset, 0);
	EXPECT_EQ(result.radix, 2);
	EXPECT_FALSE(result.isSigned);
	EXPECT_TRUE(requests.empty());
	EXPECT_TRUE(is_clean());
}

TEST_F(ArithmeticRegistry, TidyKeepsConcreteInputsForPartialNumericFolds) {
	SimpleOperationSet ops;
	Signature byte = numeric(Signature::INTEGER, 8);
	Value eight = Value::intOf(8);
	eight.signature = byte;
	Operand x = Operand::varOf(0);
	vector<Operand> roots = {
		ops.pushExpr(Operation(Operation::ADD, {eight, eight, x})),
		ops.pushExpr(Operation(Operation::SUBTRACT, {eight, eight, x})),
		ops.pushExpr(Operation(Operation::MULTIPLY, {x, eight, eight})),
		ops.pushExpr(Operation(Operation::ADD, {eight, eight}))};
	auto expected = checkTypes(ops, roots, {byte}, *this);
	ASSERT_TRUE(roots.back().isConst());
	vector<int> widths = {10, 10, 24, 9};
	vector<Value> inputs = {Value::intOf(3), Value::gnd(Value::INT), Value::U(Value::INT), Value::X(Value::INT)};
	vector<Value> before;
	for (auto input : inputs) {
		for (auto root : roots) {
			before.push_back(evaluate(ops, root, State(0, input)).val);
		}
	}

	for (int pass = 0; pass < 2; ++pass) {
		roots = tidy(ops, roots).map(roots);
		for (size_t i = 0; i < 3; ++i) {
			ASSERT_TRUE(roots[i].isExpr());
			auto op = ops.getExpr(roots[i].index);
			ASSERT_EQ(op->operands.size(), 3u);
			EXPECT_TRUE(op->operands[0].signature() == byte);
			EXPECT_TRUE(op->operands[1].signature() == byte);
		}
		auto results = checkTypes(ops, roots, {byte}, *this);
		ASSERT_TRUE(results == expected);
		for (size_t i = 0; i < results.size(); ++i) {
			EXPECT_EQ(results[i].width, widths[i]);
			EXPECT_EQ(results[i].offset, 0);
			EXPECT_EQ(results[i].radix, 2);
			EXPECT_EQ(results[i].isSigned, i == 1);
		}
		size_t index = 0;
		for (auto input : inputs) {
			for (auto root : roots) {
				EXPECT_TRUE(areSame(evaluate(ops, root, State(0, input)).val, before[index++]));
			}
		}
	}
	EXPECT_TRUE(is_clean());
}

TEST_F(ArithmeticRegistry, RechecksExactPartialFoldsWithoutChangingResultFamilies) {
	SimpleOperationSet ops;
	Signature byte = numeric(Signature::INTEGER, 8, 0, 2, false, 1);
	Signature other = numeric(Signature::INTEGER, 8, 0, 2, false, 2);
	Value eight = Value::intOf(8);
	eight.signature = byte;
	Operand x = Operand::varOf(0);
	vector<Operand> roots = {
		ops.pushExpr(Operation(Operation::ADD, {eight, eight, x})),
		ops.pushExpr(Operation(Operation::SUBTRACT, {eight, eight, x})),
		ops.pushExpr(Operation(Operation::MULTIPLY, {eight, eight, x})),
		ops.pushExpr(Operation(Operation::ADD, {eight, eight}))};
	auto expected = checkTypes(ops, roots, {other}, *this);
	ASSERT_TRUE(roots.back().isConst());
	ASSERT_EQ(expected.back().width, 9);
	vector<Value> inputs = {Value::intOf(0), Value::intOf(255), Value::gnd(Value::INT),
		Value::U(Value::INT), Value::X(Value::INT)};
	vector<vector<ValRef>> before;
	for (auto input : inputs) {
		before.push_back(evaluate(ops, roots, State(0, input)));
	}

	// Model the proposed partial fold independently of tidy. Only the
	// separate whole sum owns a nine-bit encoding for the value 16.
	vector<int> literals = {16, 0, 64};
	for (size_t i = 0; i < literals.size(); ++i) {
		ASSERT_TRUE(roots[i].isExpr());
		Operation op = *ops.getExpr(roots[i].index);
		op.operands = {Operand::intOf(literals[i]), op.operands.back()};
		ops.setExpr(op);
	}

	requests.clear();
	for (int pass = 0; pass < 2; ++pass) {
		roots = tidy(ops, roots).map(roots);
		auto results = checkTypes(ops, roots, {other}, *this);
		ASSERT_EQ(results.size(), expected.size());
		for (size_t i = 0; i < roots.size(); ++i) {
			EXPECT_EQ(results[i].id, expected[i].id);
			EXPECT_EQ(results[i].width, expected[i].width);
			EXPECT_EQ(results[i].offset, expected[i].offset);
			EXPECT_EQ(results[i].radix, expected[i].radix);
			EXPECT_EQ(results[i].isSigned, expected[i].isSigned);
		}
		for (size_t i = 0; i < inputs.size(); ++i) {
			auto after = evaluate(ops, roots, State(0, inputs[i]));
			ASSERT_EQ(after.size(), roots.size());
			for (size_t j = 0; j < roots.size(); ++j) {
				EXPECT_TRUE(areSame(after[j].val, before[i][j].val));
			}
		}
	}
	EXPECT_TRUE(requests.empty());
	EXPECT_TRUE(is_clean());
}

TEST_F(ArithmeticRegistry, SizesAllOperandsBeforeResolvingOnce) {
	Signature byte = numeric(Signature::INTEGER, 8, 0, 2, false, 1);
	Signature word = numeric(Signature::INTEGER, 16, 0, 2, false, 2);
	Signature signedByte = numeric(Signature::INTEGER, 8, 0, 2, true, 3);
	auto check = [&](vector<Signature> args, int width, bool sign) {
		requests.clear();
		Signature result = Operation::getSignature(Operation::ADD, args, *this);
		ASSERT_EQ(requests.size(), 1u);
		EXPECT_EQ(requests.front().first, args.front().id);
		EXPECT_EQ(requests.front().second.id, -1);
		EXPECT_EQ(result.width, width);
		EXPECT_EQ(result.isSigned, sign);
	};
	check({byte, byte}, 9, false);
	check({byte, byte, byte, byte}, 10, false);
	check({byte, word}, 17, false);
	check({signedByte, signedByte}, 9, true);
	check({byte, signedByte}, 10, true);
	check({signedByte, byte}, 10, true);
	Signature bit = numeric(Signature::INTEGER, 1);
	check({bit, bit, bit}, 2, false);
	Signature trit = numeric(Signature::INTEGER, 1, 0, 3, true);
	check({trit, trit, trit, trit}, 2, true);
	Signature wide = numeric(Signature::INTEGER, 1000000);
	check({wide, bit}, 1000001, false);
	EXPECT_TRUE(is_clean());
}

TEST_F(ArithmeticRegistry, AlignsOffsetsAndPreservesFractionsDuringFoldingAndEvaluation) {
	SimpleOperationSet ops;
	Value a = Value::intOf(1), b = Value::realOf(0.5);
	a.signature = numeric(Signature::REAL, 8, -2, 2, true, 1);
	b.signature = numeric(Signature::REAL, 8, -3, 2, true, 2);
	vector<Operand> roots = {ops.pushExpr(Operation(Operation::ADD, {a, b})),
		ops.pushExpr(Operation(Operation::ADD, {Operand::varOf(0), b}))};
	auto results = checkTypes(ops, roots, {a.signature}, *this);
	for (const Signature &result : results) {
		EXPECT_EQ(result.id, 101);
		EXPECT_EQ(result.kind, Signature::REAL);
		EXPECT_EQ(result.offset, -3);
		EXPECT_EQ(result.width, 10);
		EXPECT_TRUE(result.isSigned);
	}
	ASSERT_TRUE(roots[0].isConst());
	EXPECT_TRUE(roots[0].cnst.signature == results[0]);
	EXPECT_TRUE(sameData(roots[0].cnst, Value::realOf(1.5)));
	EXPECT_TRUE(sameData(evaluate(ops, roots[1], State(0, a)).val, Value::realOf(1.5)));
	EXPECT_TRUE(is_clean());
}

TEST_F(ArithmeticRegistry, RejectsUnsupportedSumsBeforeLookup) {
	Signature byte = numeric(Signature::INTEGER, 8);
	for (auto bad : {Signature(Signature::INTEGER), Signature(Signature::BOOL), Signature(Signature::TERM, 2),
			Signature(Signature::INTEGER, 1, {2}), numeric(Signature::REAL, 8, -2, 10),
			numeric(Signature::INTEGER, std::numeric_limits<int>::max())}) {
		expectFailure(Operation::getSignature(Operation::ADD, {byte, bad}, *this), true);
	}
	expectFailure(Operation::getSignature(Operation::ADD, {byte, byte}), false);
	expectFailure(Operation::getSignature(Operation::ADD, {byte, Signature(Signature::INTEGER, 1)}, *this), false);
	EXPECT_TRUE(requests.empty());
}

TEST_F(ArithmeticRegistry, SubtractionReversesAllFollowingRanges) {
	Signature byte = numeric(Signature::INTEGER, 8, 0, 2, false, 1);
	Signature signedByte = numeric(Signature::INTEGER, 8, 0, 2, true, 2);
	EXPECT_TRUE(Operation::getSignature(Operation::SUBTRACT, {byte}) == byte);
	auto check = [&](vector<Signature> args, int width) {
		requests.clear();
		Signature result = Operation::getSignature(Operation::SUBTRACT, args, *this);
		ASSERT_EQ(requests.size(), 1u);
		EXPECT_EQ(requests.front().first, args.front().id);
		EXPECT_EQ(result.width, width);
		EXPECT_TRUE(result.isSigned);
	};
	check({byte, byte}, 9);
	check({signedByte, signedByte}, 9);
	check({byte, signedByte}, 10);
	check({signedByte, byte}, 10);
	check({byte, byte, byte, byte}, 11);
	Signature bit = numeric(Signature::INTEGER, 1, 0, 2, true);
	check({bit, bit}, 2);
	Signature trit = numeric(Signature::INTEGER, 1, 0, 3);
	check({trit, trit, trit}, 2);
	expectFailure(Operation::getSignature(Operation::SUBTRACT, {byte, trit}, *this), true);
	expectFailure(Operation::getSignature(Operation::SUBTRACT, {byte, Signature(Signature::INTEGER)}, *this), true);
	EXPECT_TRUE(is_clean());
}

TEST_F(ArithmeticRegistry, SubtractionPreservesOperandOrderAndFractionalPrecision) {
	SimpleOperationSet ops;
	Value a = Value::intOf(1), b = Value::realOf(0.75);
	a.signature = numeric(Signature::REAL, 8, -2, 2, true, 1);
	b.signature = numeric(Signature::REAL, 8, -3, 2, true, 2);
	vector<Operand> roots = {ops.pushExpr(Operation(Operation::SUBTRACT, {a, b, b})),
		ops.pushExpr(Operation(Operation::SUBTRACT, {Operand::varOf(0), b, b}))};
	auto results = checkTypes(ops, roots, {a.signature}, *this);
	for (const Signature &result : results) {
		EXPECT_EQ(result.id, 101);
		EXPECT_EQ(result.kind, Signature::REAL);
		EXPECT_EQ(result.offset, -3);
		EXPECT_EQ(result.width, 10);
		EXPECT_TRUE(result.isSigned);
	}
	ASSERT_TRUE(roots[0].isConst());
	EXPECT_TRUE(roots[0].cnst.signature == results[0]);
	EXPECT_TRUE(sameData(roots[0].cnst, Value::realOf(-0.5)));
	EXPECT_TRUE(sameData(evaluate(ops, roots[1], State(0, a)).val, Value::realOf(-0.5)));
	EXPECT_TRUE(checkTypes(ops, roots, {a.signature}, *this) == results);
	EXPECT_TRUE(is_clean());
}

TEST_F(ArithmeticRegistry, MultiplicationSumsWidthsAndOffsetsOnce) {
	Signature byte = numeric(Signature::INTEGER, 8, 0, 2, false, 1);
	Signature a = numeric(Signature::REAL, 8, -2, 2, true, 2);
	Signature b = numeric(Signature::REAL, 8, -3, 2, false, 3);
	EXPECT_TRUE(Operation::getSignature(Operation::MULTIPLY, {byte}) == byte);
	EXPECT_TRUE(requests.empty());
	Signature result = Operation::getSignature(Operation::MULTIPLY, {byte, a, b}, *this);
	ASSERT_EQ(requests.size(), 1u);
	EXPECT_EQ(requests.front().first, byte.id);
	EXPECT_EQ(result.id, 101);
	EXPECT_EQ(result.kind, Signature::REAL);
	EXPECT_EQ(result.width, 24);
	EXPECT_EQ(result.offset, -5);
	EXPECT_TRUE(result.isSigned);
	Signature trit = numeric(Signature::INTEGER, 1, 0, 3, false, 4);
	result = Operation::getSignature(Operation::MULTIPLY, {trit, trit}, *this);
	EXPECT_EQ(result.width, 2);
	EXPECT_EQ(result.radix, 3);
	EXPECT_FALSE(result.isSigned);
	EXPECT_TRUE(is_clean());
}

TEST_F(ArithmeticRegistry, MultiplicationPreservesBoundariesAndFractions) {
	auto check = [&](Value a, Value b, Value expected) {
		SimpleOperationSet ops;
		vector<Operand> roots = {ops.pushExpr(Operation(Operation::MULTIPLY, {a, b})),
			ops.pushExpr(Operation(Operation::MULTIPLY, {Operand::varOf(0), b}))};
		auto results = checkTypes(ops, roots, {a.signature}, *this);
		for (const Signature &result : results) {
			EXPECT_EQ(result.width, 16);
			EXPECT_EQ(result.isSigned, a.signature.isSigned or b.signature.isSigned);
		}
		ASSERT_TRUE(roots[0].isConst());
		EXPECT_TRUE(roots[0].cnst.signature == results[0]);
		EXPECT_TRUE(sameData(roots[0].cnst, expected));
		EXPECT_TRUE(sameData(evaluate(ops, roots[1], State(0, a)).val, expected));
		EXPECT_TRUE(checkTypes(ops, roots, {a.signature}, *this) == results);
	};
	Value low = Value::intOf(-128), high = Value::intOf(255), half = Value::realOf(0.5);
	low.signature = numeric(Signature::INTEGER, 8, 0, 2, true, 1);
	high.signature = numeric(Signature::INTEGER, 8, 0, 2, false, 2);
	half.signature = numeric(Signature::REAL, 8, -1, 2, true, 3);
	check(low, low, Value::intOf(16384));
	check(low, high, Value::intOf(-32640));
	check(high, high, Value::intOf(65025));
	check(high, half, Value::realOf(127.5));
	check(half, high, Value::realOf(127.5));
	EXPECT_TRUE(is_clean());
}

TEST_F(ArithmeticRegistry, MultiplicationChecksEncodingLimitsBeforeLookup) {
	const int maximum = std::numeric_limits<int>::max();
	Signature one = numeric(Signature::REAL, 1, 1);
	Signature minus = numeric(Signature::REAL, 1, -1);
	Signature large = numeric(Signature::REAL, 1, maximum);
	Signature small = numeric(Signature::REAL, 1, std::numeric_limits<int>::min());
	for (Signature bad : {large, numeric(Signature::REAL, maximum), numeric(Signature::REAL, 8, 0, 10),
			Signature(Signature::INTEGER), Signature(Signature::BOOL)}) {
		expectFailure(Operation::getSignature(Operation::MULTIPLY, {one, bad}, *this), true);
	}
	expectFailure(Operation::getSignature(Operation::MULTIPLY, {small, minus}, *this), true);
	EXPECT_TRUE(requests.empty());
	Signature result = Operation::getSignature(Operation::MULTIPLY, {large, one, minus}, *this);
	EXPECT_EQ(result.offset, maximum);
	EXPECT_TRUE(is_clean());
}

TEST_F(BooleanTyping, KnownZeroDivisorRejectsDynamicDividend) {
	Expression dividend(Operation::TERNARY, vector<Operand>{Operand::varOf(0), Operand::intOf(1), Operand::intOf(2)});
	Signature flag(Signature::BOOL, boolId);
	for (auto op : {Operation::INTDIV, Operation::INTMOD}) {
		for (Expression zero : {Expression::intOf(0), Expression::intOf(3) - Expression::intOf(3)}) {
			Expression expr(op, vector<Expression>{dividend, zero});
			expectFailure(checkTypes(expr, {flag}, *this), true);
		}
		Expression ok(op, vector<Expression>{dividend, Expression::intOf(2)});
		EXPECT_TRUE(checkTypes(ok, {flag}, *this) == Signature(Signature::INTEGER));
	}
	Expression real(Operation::TERNARY, vector<Operand>{Operand::varOf(0), Operand::realOf(1), Operand::realOf(2)});
	Expression bad = real / Expression::realOf(-0.0);
	expectFailure(checkTypes(bad, {flag}, *this), true);
}

TEST_F(ArithmeticRegistry, ConcreteDivisionAndRemainder) {
	auto check = [&](int op, Signature a, Value x, Signature b, Value y, Signature expected, Value value) {
		x.signature = a;
		y.signature = b;
		SimpleOperationSet ops;
		vector<Operand> roots = {ops.pushExpr(Operation(op, {x, y})),
			ops.pushExpr(Operation(op, {Operand::varOf(0), Operand::varOf(1)}))};
		auto results = checkTypes(ops, roots, {a, b}, *this);
		ASSERT_TRUE(roots[0].isConst());
		ASSERT_TRUE(roots[1].isExpr());
		ASSERT_TRUE(results[0] == results[1]);
		EXPECT_EQ(results[0].kind, expected.kind);
		EXPECT_EQ(results[0].width, expected.width);
		EXPECT_EQ(results[0].offset, expected.offset);
		EXPECT_EQ(results[0].isSigned, expected.isSigned);
		EXPECT_EQ(results[0].radix, expected.radix);
		ASSERT_FALSE(requests.empty());
		EXPECT_EQ(requests.back().first, a.id);
		State state(0, x);
		state.push_back(y);
		Value runtime = evaluate(ops, roots[1], state).val;
		for (const Value &result : {roots[0].cnst, runtime}) {
			EXPECT_TRUE(result.signature == results[0]);
			EXPECT_TRUE(sameData(result, value));
		}
		EXPECT_TRUE(checkTypes(ops, roots, {a, b}, *this) == results);
	};

	Signature s = numeric(Signature::INTEGER, 8, 0, 2, true, 1);
	Signature u = numeric(Signature::INTEGER, 4, 0, 2, false, 2);
	Signature wide = numeric(Signature::INTEGER, 9, 0, 2, true);
	Signature five = numeric(Signature::INTEGER, 5, 0, 2, true);
	check(Operation::INTDIV, s, -128, s, -1, wide, 128);
	check(Operation::INTDIV, s, -7, u, 3, s, -2);
	check(Operation::INTDIV, u, 15, s, -1, five, -15);
	check(Operation::INTMOD, s, -29, u, 15, five, -14);
	check(Operation::INTMOD, u, 15, s, -4, u, 3);
	check(Operation::INTMOD, s, -128, s, -1, s, 0);

	Signature fixed = numeric(Signature::REAL, 8, -2, 2, true, 3);
	Signature finer = numeric(Signature::REAL, 11, -2, 2, true);
	check(Operation::INTDIV, fixed, -32, fixed, -0.25, finer, 128.0);
	check(Operation::INTDIV, fixed, -1, fixed, 3, finer, -0.5);
	check(Operation::INTDIV, fixed, 1, u, 3, fixed, 0.25);
	check(Operation::INTDIV, u, 15, fixed, 0.25, numeric(Signature::REAL, 9, -2, 2, true), 60.0);
	Signature decimal = numeric(Signature::REAL, 3, -1, 10, false, 4);
	check(Operation::INTDIV, decimal, 0.3, decimal, 0.1, numeric(Signature::REAL, 4, -1, 10), 3.0);
	Signature odd = numeric(Signature::REAL, 2, 1, 3, true, 5);
	check(Operation::INTDIV, odd, -12, odd, 3, odd, -6.0);
	EXPECT_TRUE(is_clean());
}

TEST_F(ArithmeticRegistry, DivisionAndRemainderRuntimeStates) {
	Signature integer = numeric(Signature::INTEGER, 8, 0, 2, true, 1);
	Signature fixed = numeric(Signature::REAL, 8, -2, 2, true, 2);
	for (Signature input : {integer, fixed}) {
		for (int op : {Operation::INTDIV, Operation::INTMOD}) {
			if (op == Operation::INTMOD and input.kind == Signature::REAL) continue;
			Expression expr(op, vector<Operand>{Operand::varOf(0), Operand::varOf(1)});
			Signature result = checkTypes(expr, {input, input}, *this);
			ASSERT_TRUE(result.isConcrete());
			State state(0, Value::intOf(1));
			state.push_back(Value::intOf(0));
			EXPECT_TRUE(evaluate(expr, expr.top, state).val.isUnstable());
			EXPECT_FALSE(is_clean());
			flag_errors(-1);
			auto type = input.kind == Signature::REAL ? Value::REAL : Value::INT;
			for (Value divisor : {Value::gnd(type), Value::U(type), Value::X(type)}) {
				state.values[1] = divisor;
				Value value = evaluate(expr, expr.top, state).val;
				EXPECT_TRUE(value.signature == result);
				EXPECT_TRUE(sameData(value, divisor));
			}
			EXPECT_TRUE(is_clean());
		}
	}
}

TEST_F(ArithmeticRegistry, ConcreteDivisionChecksOperands) {
	Signature s = numeric(Signature::INTEGER, 8, 0, 2, true, 1);
	Signature fixed = numeric(Signature::REAL, 8, -2, 2, true, 2);
	for (int op : {Operation::INTDIV, Operation::INTMOD}) {
		expectFailure(Operation::getSignature(op, {s}, *this), false);
		expectFailure(Operation::getSignature(op, {s, Signature(Signature::INTEGER)}, *this), true);
		expectFailure(Operation::getSignature(op, {s, numeric(Signature::INTEGER, 4, 0, 3)}, *this), true);
		expectFailure(Operation::getSignature(op, {s, Signature(Signature::INTEGER, 3)}, *this), false);
		Value zero = Value::intOf(0);
		zero.signature = s;
		Expression bad(op, vector<Operand>{Operand::varOf(0), zero});
		expectFailure(checkTypes(bad, {s}, *this), true);
	}
	expectFailure(Operation::getSignature(Operation::INTMOD, {s, fixed}, *this), true);
	expectFailure(Operation::getSignature(Operation::INTMOD, {fixed, s}, *this), true);
	s.width = std::numeric_limits<int>::max();
	expectFailure(Operation::getSignature(Operation::INTDIV, {s, s}, *this), true);
	EXPECT_TRUE(requests.empty());
}

TEST_F(ArithmeticRegistry, InverseReflectsFixedPointGrid) {
	for (int radix : {2, 3, 10}) {
		for (bool sign : {false, true}) {
			for (int width : {1, 8}) {
				Signature input = numeric(Signature::REAL, width, -2, radix, sign, 17);
				Expression expr = inv(Expression::varOf(0));
				Signature result = checkTypes(expr, {input}, *this);
				ASSERT_TRUE(result.isConcrete());
				EXPECT_EQ(result.kind, Signature::REAL);
				EXPECT_EQ(result.width, width + 1);
				EXPECT_EQ(result.offset, (sign and radix == 2 ? 3 : 2) - width);
				EXPECT_EQ(result.radix, radix);
				EXPECT_EQ(result.isSigned, sign);
				ASSERT_FALSE(requests.empty());
				EXPECT_EQ(requests.back().first, input.id);
				EXPECT_TRUE(checkTypes(expr, {input}, *this) == result);
				ASSERT_TRUE(expr.top.isExpr());
				EXPECT_EQ(expr.getExpr(expr.top.index)->func, Operation::INVERSE);
			}
		}
	}
	EXPECT_TRUE(is_clean());
}

TEST_F(ArithmeticRegistry, InverseFloorsOnTheInputDerivedGrid) {
	auto check = [&](Signature input, Value x, double expected) {
		x.signature = input;
		SimpleOperationSet ops;
		vector<Operand> roots = {ops.pushExpr(Operation(Operation::INVERSE, {x})),
			ops.pushExpr(Operation(Operation::INVERSE, {Operand::varOf(0)}))};
		auto results = checkTypes(ops, roots, {input}, *this);
		ASSERT_TRUE(roots[0].isConst());
		ASSERT_TRUE(roots[1].isExpr());
		Value runtime = evaluate(ops, roots[1], State(0, x)).val;
		for (const Value &result : {roots[0].cnst, runtime}) {
			ASSERT_TRUE(result.signature == results[0]);
			ASSERT_TRUE(result.type == Value::REAL and result.isValid());
			EXPECT_DOUBLE_EQ(result.rval, expected);
		}
	};
	Signature binary = numeric(Signature::REAL, 8, -2, 2, true, 17);
	check(binary, Value::intOf(3), 10.0/32);
	check(binary, Value::realOf(-3), -11.0/32);
	check(binary, Value::realOf(-32), -1.0/32);
	check(binary, Value::realOf(31.75), 1.0/32);
	check(binary, Value::realOf(-0.25), -4);
	check(binary, Value::realOf(0.25), 4);
	check(numeric(Signature::REAL, 1, 0, 2, true, 18), Value::intOf(-1), -1);
	check(numeric(Signature::REAL, 8, -2, 2, false, 19), Value::realOf(63.75), 1.0/64);
	check(numeric(Signature::REAL, 3, 0, 10, true, 20), Value::intOf(499), 0.002);
	check(numeric(Signature::REAL, 3, -1, 10, true, 21), Value::realOf(0.1), 10);
	check(numeric(Signature::REAL, 2, 0, 3, true, 22), Value::intOf(-4), -3.0/9);
	EXPECT_TRUE(is_clean());
}

TEST_F(ArithmeticRegistry, InverseRuntimeZeroReportsDivisionByZeroAndReturnsX) {
	for (Signature input : {numeric(Signature::REAL, 8, -2, 2, true, 17),
			numeric(Signature::REAL, 8, -2, 2, false, 18),
			numeric(Signature::REAL, 1, 0, 2, true, 19),
			numeric(Signature::REAL, 1, 0, 3, true, 20),
			numeric(Signature::REAL, 3, 0, 10, true, 21)}) {
		Expression expr = inv(Expression::varOf(0));
		Signature output = checkTypes(expr, {input}, *this);
		ASSERT_TRUE(output.isConcrete());
		EXPECT_TRUE(is_clean());
		for (Value zero : {Value::intOf(0), Value::realOf(0.0), Value::realOf(-0.0)}) {
			Value result = evaluate(expr, expr.top, State(0, zero)).val;
			EXPECT_TRUE(result.signature == output);
			EXPECT_EQ(result.type, Value::REAL);
			EXPECT_TRUE(result.isUnstable());
			EXPECT_FALSE(is_clean());
			flag_errors(-1);
		}
	}
	EXPECT_TRUE(is_clean());
}

TEST(NumericEvaluation, UncheckedInverseOfZeroAlsoReturnsX) {
	EXPECT_TRUE(Operation::evaluateConstExpr(Operation::INVERSE, {Value::realOf(0)}).isUnstable());
	EXPECT_FALSE(is_clean());
	flag_errors(-1);
}

TEST_F(ArithmeticRegistry, InverseRejectsInvalidEncodingsAndZero) {
	for (Signature bad : {Signature(Signature::REAL), numeric(Signature::INTEGER, 8), Signature(Signature::BOOL, 1),
			Signature(Signature::REAL, 1, {2}), numeric(Signature::REAL, std::numeric_limits<int>::max()),
			numeric(Signature::REAL, 8, std::numeric_limits<int>::max())}) {
		expectFailure(Operation::getSignature(Operation::INVERSE, {bad}, *this), true);
	}
	expectFailure(Operation::getSignature(Operation::INVERSE, {}, *this), false);
	expectFailure(Operation::getSignature(Operation::INVERSE, {Signature(Signature::REAL, 1)}, *this), false);
	Value zero = Value::realOf(0);
	zero.signature = numeric(Signature::REAL, 8, -2);
	Expression expr = inv(Expression(zero));
	expectFailure(checkTypes(expr, {}, *this), true);
	EXPECT_TRUE(requests.empty());
}

struct NumericRegistry : BooleanTyping {
	Signature resolveNumeric(int typeId, Signature encoding) const {
		EXPECT_EQ(encoding.id, -1);
		if (typeId == 30 or typeId == 31) return numeric(Signature::INTEGER, 9, 0, 2, true, 32);
		if (typeId == 40) return numeric(Signature::INTEGER, 3, 0, 3, true, 41);
		// Two unsigned families each have a signed nine-digit counterpart.
		if (encoding.kind != Signature::REAL or encoding.width != 9 or encoding.offset != -2
				or encoding.radix != 10 or not encoding.isSigned) {
			return Signature(Signature::UNKNOWN);
		}
		if (typeId == 10) return numeric(Signature::REAL, 9, -2, 10, true, 11);
		if (typeId == 20) return numeric(Signature::REAL, 9, -2, 10, true, 21);
		return Signature(Signature::UNKNOWN);
	}
};

TEST_F(NumericRegistry, ResolvesSignedCounterpartsWithinEachFamily) {
	const TypeSet types(*this);
	Signature request = numeric(Signature::REAL, 9, -2, 10, true, -1);
	Signature first = types.resolveNumeric(10, request);
	Signature second = types.resolveNumeric(20, request);
	EXPECT_EQ(first.id, 11);
	EXPECT_EQ(second.id, 21);
	for (const Signature &result : {first, second}) {
		EXPECT_EQ(result.kind, request.kind);
		EXPECT_EQ(result.width, request.width);
		EXPECT_EQ(result.offset, request.offset);
		EXPECT_EQ(result.radix, request.radix);
		EXPECT_TRUE(result.isSigned);
		EXPECT_TRUE(result.bounds.empty());
	}
	EXPECT_TRUE(types.resolveNumeric(99, request).empty());
	request.width = 10;
	EXPECT_TRUE(types.resolveNumeric(10, request).empty());
	EXPECT_TRUE(lookups.empty());
}

TEST_F(NumericRegistry, NegationWidensOnlyAsNeeded) {
	for (auto kind : {Signature::INTEGER, Signature::REAL}) {
		Signature open(kind);
		EXPECT_TRUE(Operation::getSignature(Operation::NEGATION, {open}) == open);
	}
	for (bool sign : {false, true}) {
		Signature fixed = numeric(Signature::REAL, 8, -2, 10, sign, sign ? 20 : 10);
		Signature result = Operation::getSignature(Operation::NEGATION, {fixed}, *this);
		EXPECT_EQ(result.id, sign ? 21 : 11);
		EXPECT_EQ(result.width, 9);
		EXPECT_EQ(result.offset, -2);
		EXPECT_EQ(result.radix, 10);
		EXPECT_TRUE(result.isSigned);
	}
	Signature symmetric = numeric(Signature::INTEGER, 3, 0, 3, true, 41);
	EXPECT_TRUE(Operation::getSignature(Operation::NEGATION, {symmetric}) == symmetric);
	Signature ternary = numeric(Signature::INTEGER, 2, 0, 3, false, 40);
	EXPECT_TRUE(Operation::getSignature(Operation::NEGATION, {ternary}, *this) == symmetric);
	EXPECT_TRUE(is_clean());
}

TEST_F(NumericRegistry, NegationPreservesEndpointsWhenFoldingAndEvaluating) {
	for (bool sign : {false, true}) {
		SimpleOperationSet ops;
		Value input = Value::intOf(sign ? -128 : 255);
		input.signature = numeric(Signature::INTEGER, 8, 0, 2, sign, sign ? 30 : 31);
		vector<Operand> roots = {ops.pushExpr(Operation(Operation::NEGATION, {input})),
			ops.pushExpr(Operation(Operation::NEGATION, {Operand::varOf(0)}))};
		auto results = checkTypes(ops, roots, {input.signature}, *this);
		for (const Signature &result : results) {
			EXPECT_EQ(result.id, 32);
			EXPECT_EQ(result.width, 9);
			EXPECT_TRUE(result.isSigned);
		}
		ASSERT_TRUE(roots[0].isConst());
		EXPECT_TRUE(roots[0].cnst.signature == results[0]);
		expectInteger(roots[0].cnst, -input.ival);
		expectInteger(evaluate(ops, roots[1], State(0, input)).val, -input.ival);
		EXPECT_TRUE(checkTypes(ops, roots, {input.signature}, *this) == results);
	}
	EXPECT_TRUE(is_clean());
}

TEST_F(NumericRegistry, NegationDiagnosesInvalidInputsAndLookupFailures) {
	for (Signature bad : {Signature(Signature::BOOL), Signature(Signature::WIRE), Signature(Signature::TYPE, 1),
			Signature(Signature::TERM, 2), Signature(Signature::INTEGER, 3, {2})}) {
		expectFailure(Operation::getSignature(Operation::NEGATION, {bad}, *this), true);
	}
	expectFailure(Operation::getSignature(Operation::NEGATION, {Signature(Signature::INTEGER, 30)}, *this), false);
	expectFailure(Operation::getSignature(Operation::NEGATION, {numeric(Signature::INTEGER, 8)}, TypeSet()), false);
	expectFailure(Operation::getSignature(Operation::NEGATION, {numeric(Signature::INTEGER, 8, 0, 2, true, 99)}, *this), true);
	expectFailure(Operation::getSignature(Operation::NEGATION, {numeric(Signature::INTEGER, 7, 0, 2, true, 30)}, *this), false);
	expectFailure(Operation::getSignature(Operation::NEGATION, {numeric(Signature::INTEGER, std::numeric_limits<int>::max())}, *this), true);
}

TEST_F(ArithmeticType, ClassifiesFixedPointWithoutChangingTypeIdentity) {
	TypeSet types(*this);
	Signature binary = types.specializeType(types.resolveMember(-1, "fixed").type.id, {8, -2, 2});
	EXPECT_EQ(binary.kind, Signature::REAL);
	EXPECT_EQ(binary.width, 8);
	EXPECT_EQ(binary.offset, -2);
	EXPECT_EQ(binary.radix, 2);
	EXPECT_TRUE(binary.isSigned);
	Signature decimal = types.specializeType(types.resolveMember(-1, "ufixed").type.id, {6, -1, 10});
	EXPECT_EQ(decimal.kind, Signature::REAL);
	EXPECT_EQ(decimal.width, 6);
	EXPECT_EQ(decimal.offset, -1);
	EXPECT_EQ(decimal.radix, 10);
	EXPECT_FALSE(decimal.isSigned);
	EXPECT_TRUE(binary != decimal);
}

TEST_F(ArithmeticType, RejectsUnknownIndexTypeAsInternalFailure) {
	Expression expr = Expression::varOf(0)(Expression::varOf(1));
	EXPECT_TRUE(arithmetic::checkTypes(expr, {{Signature::TYPE, 42, {4}}, {Signature::UNKNOWN}}, *this).empty());
	EXPECT_FALSE(is_clean());
	flag_internal(-1);
	EXPECT_TRUE(is_clean());
}

TEST_F(ArithmeticType, ConcreteIntegerIndexNeedsNoRegistry) {
	for (int id : {SignedInteger, UnsignedInteger}) {
		Expression expr = Expression::varOf(0)(Expression::varOf(1));
		EXPECT_TRUE(arithmetic::checkTypes(expr, {{Signature::TYPE, 42, {4}}, sample(id)}) == Signature(Signature::TYPE, 42));
	}
	EXPECT_TRUE(is_clean());
}

TEST_F(BooleanTyping, ClassifiedBuiltinsDoNotEnableConcreteArithmetic) {
	Signature a = fixedSignature(8).evaluate({}, *this);
	Signature b = fixedSignature(16).evaluate({}, *this);
	Expression sum = Expression::varOf(0) + Expression::varOf(1);
	expectFailure(checkTypes(sum, {a, b}, *this), true);
}

}
