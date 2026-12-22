#include "type_fixtures.h"

namespace arithmetic_test {

TEST_F(ArithmeticRegistry, EvaluationInputsReadCheckedEdgesWithoutRuntimeTypes) {
	SimpleOperationSet ops;
	Operand x = Operand::varOf(0), y = Operand::varOf(1);
	Operand sum = ops.pushExpr(Operation(Operation::ADD, {y, y}));
	Signature byte = numeric(Signature::INTEGER, 8, 0, 2, false, 1);
	Value stale = Value::intOf(200);
	stale.signature = numeric(Signature::INTEGER, 16, 0, 2, false, 2);
	State state(0, stale);
	state.set(1, Value::intOf(100), true);
	Operand direct = ops.pushExpr(Operation(Operation::IDENTITY, {x}));
	Operand computed = ops.pushExpr(Operation(Operation::IDENTITY, {sum}));
	vector<Operand> roots = {direct, computed, x};
	checkTypes(ops, roots, {byte, byte}, *this);
	ValRef bare = roots[2].get(state);
	EXPECT_EQ(bare.val.signature.width, 8);
	EXPECT_EQ(bare.ref.uid, 0u);
	EXPECT_EQ(evaluate(ops, roots[2], state).val.signature.width, 8);
	ValRef variable = evaluate(ops, direct, state);
	ValRef result = evaluate(ops, computed, state);
	expectInteger(variable.val, 200);
	expectInteger(result.val, 200);
	EXPECT_EQ(variable.val.signature.width, 8);
	EXPECT_EQ(result.val.signature.width, 9);
	EXPECT_EQ(variable.ref.uid, 0u);
	EXPECT_EQ(state.values[0].signature.width, 16);
	EXPECT_TRUE(is_clean());
}

TEST_F(ArithmeticRegistry, ConstantInputsNeedNoProducerGraph) {
	Value value = Value::intOf(200);
	value.signature = numeric(Signature::INTEGER, 8, 0, 2, false, 1);
	Operation bound(Operation::IDENTITY, {value});
	Operation literal(Operation::IDENTITY, vector<Operand>{1});
	EXPECT_EQ(bound.operands[0].getConst().signature.width, 8);
	EXPECT_EQ(bound.evaluateConstExpr({}).signature.width, 8);
	EXPECT_TRUE(literal.operands[0].get().val.signature.isUnconstrained());
	EXPECT_TRUE(literal.operands[0].getConst().signature.isUnconstrained());
	EXPECT_TRUE(literal.evaluateConstExpr({}).signature.isUnconstrained());
	EXPECT_TRUE(literal.operands[0].cnst.signature.empty());

	SimpleOperationSet ops;
	Operand root = ops.pushExpr(literal);
	EXPECT_TRUE(tidy(ops, {root}).map(root) == Operand::intOf(1));
	EXPECT_TRUE(is_clean());
}

TEST_F(ArithmeticRegistry, RecheckingSortedOperandsPreservesNumericFamilies) {
	Operand x = Operand::varOf(0), y = Operand::varOf(1);
	vector<Signature> variables = {numeric(Signature::REAL, 8, -2, 2, true, 1),
		numeric(Signature::REAL, 8, -2, 2, true, 2)};
	for (int func : {Operation::ADD, Operation::MULTIPLY}) {
		SimpleOperationSet ops;
		vector<Operand> roots = {ops.pushExpr(Operation(func, {y, x})),
			ops.pushExpr(Operation(func, {x, y}))};
		requests.clear();
		auto initial = checkTypes(ops, roots, variables, *this);
		ASSERT_EQ(requests.size(), 2u);
		EXPECT_EQ(initial[0].id, resolveNumeric(2, initial[0]).id);
		EXPECT_EQ(initial[1].id, resolveNumeric(1, initial[1]).id);
		ASSERT_NE(initial[0].id, initial[1].id);
		for (int pass = 0; pass < 2; ++pass) {
			roots = tidy(ops, roots).map(roots);
			ASSERT_EQ(ops.size(), 2u);
			ASSERT_FALSE(roots[0] == roots[1]);
			requests.clear();
			auto results = checkTypes(ops, roots, variables, *this);
			EXPECT_TRUE(requests.empty());
			for (size_t i = 0; i < roots.size(); ++i) {
				EXPECT_EQ(ops.getExpr(roots[i].index)->operands, (vector<Operand>{x, y}));
				EXPECT_EQ(results[i].id, initial[i].id);
				EXPECT_EQ(results[i].width, func == Operation::ADD ? 9 : 16);
				EXPECT_EQ(results[i].offset, func == Operation::ADD ? -2 : -4);
				EXPECT_EQ(results[i].radix, 2);
				EXPECT_TRUE(results[i].isSigned);
			}
		}
	}
	EXPECT_TRUE(is_clean());
}

TEST_F(ArithmeticRegistry, RecheckingFlattenedSumPreservesSufficientWidthWithoutLookup) {
	SimpleOperationSet ops;
	Operand x = Operand::varOf(0);
	Operand sum = x;
	for (int i = 0; i < 3; ++i) {
		sum = ops.pushExpr(Operation(Operation::ADD, {sum, x}));
	}
	vector<Operand> roots = {sum};
	Signature byte = numeric(Signature::INTEGER, 8, 0, 2, false, 1);
	Signature initial = checkTypes(ops, roots, {byte}, *this).front();
	ASSERT_EQ(initial.width, 11);
	roots = tidy(ops, roots).map(roots);
	ASSERT_EQ(ops.size(), 1u);
	ASSERT_EQ(roots.front().signature(ops).width, 11);
	const auto args = ops.getExpr(roots.front().index)->operands;
	ASSERT_EQ(args.size(), 4u);
	auto retained = checkTypes(ops, roots, {byte}).front();
	EXPECT_EQ(retained.id, initial.id);
	EXPECT_EQ(retained.width, 11);
	EXPECT_EQ(roots.front().signature(ops).width, 11);

	Operation fresh(Operation::ADD, args);
	EXPECT_EQ(fresh.getSignature({byte}, {}, *this).width, 10);
	EXPECT_TRUE(is_clean());
}

TEST_F(ArithmeticRegistry, RecheckingInsufficientEncodingResolvesInRetainedFamily) {
	SimpleOperationSet ops;
	Operand x = Operand::varOf(0), y = Operand::varOf(1);
	vector<Signature> vars = {numeric(Signature::INTEGER, 8, 0, 2, false, 1),
		numeric(Signature::INTEGER, 8, 0, 2, false, 2)};
	vector<Operand> roots = {ops.pushExpr(Operation(Operation::ADD, {y, x}))};
	auto initial = checkTypes(ops, roots, vars, *this).front();
	roots = tidy(ops, roots).map(roots);
	Operation sum = *ops.getExpr(roots.front().index);
	sum.operands.push_back(sum.operands.front());
	ops.setExpr(sum);
	requests.clear();
	auto widened = checkTypes(ops, roots, vars, *this).front();
	ASSERT_EQ(requests.size(), 1u);
	EXPECT_EQ(requests.front().first, initial.id);
	EXPECT_NE(widened.id, initial.id);
	EXPECT_EQ(widened.width, 10);
	EXPECT_TRUE(is_clean());
}

TEST_F(ArithmeticRegistry, RecheckingChangedFamilyRefreshesSharedConsumers) {
	SimpleOperationSet ops;
	Operand x = Operand::varOf(0);
	Operand sum = ops.pushExpr(Operation(Operation::ADD, {x, x}));
	vector<Operand> roots = {ops.pushExpr(Operation(Operation::NEGATION, {sum})),
		ops.pushExpr(Operation(Operation::MULTIPLY, {sum, sum})), sum};
	Signature byte = numeric(Signature::INTEGER, 8, 0, 2, false, 1);
	auto initial = checkTypes(ops, roots, {byte}, *this);
	byte.id = 2;
	requests.clear();
	auto updated = checkTypes(ops, roots, {byte}, *this);
	ASSERT_EQ(requests.size(), 3u);
	EXPECT_EQ(requests.front().first, byte.id);
	for (size_t i = 0; i < roots.size(); ++i) {
		EXPECT_NE(updated[i].id, initial[i].id);
		EXPECT_EQ(updated[i].width, initial[i].width);
		EXPECT_EQ(roots[i].signature(ops).id, updated[i].id);
	}
	EXPECT_TRUE(checkTypes(ops, roots, {byte}) == updated);
	EXPECT_TRUE(is_clean());
}

TEST_F(ArithmeticRegistry, TidyPreservesSharedRootAndNestedSignatures) {
	for (bool retainSums : {false, true}) {
		SimpleOperationSet ops;
		Operand x = Operand::varOf(0);
		Operand a = ops.pushExpr(Operation(Operation::ADD, {x, x}));
		Operand b = ops.pushExpr(Operation(Operation::ADD, {x, x}));
		Operand difference = ops.pushExpr(Operation(Operation::SUBTRACT, {a, b}));
		vector<Operand> roots = {difference};
		if (retainSums) {
			roots.insert(roots.end(), {a, b});
		}
		Signature byte = numeric(Signature::INTEGER, 8, 0, 2, false, 1);
		checkTypes(ops, roots, {byte}, *this);
		Signature sum = ops.getExpr(difference.index)->operands.front().signature(ops);
		ASSERT_EQ(sum.width, 9);
		roots = tidy(ops, roots).map(roots);
		ASSERT_EQ(ops.size(), 2u);
		ASSERT_EQ(roots.size(), retainSums ? 3u : 1u);
		const Operation *consumer = ops.getExpr(roots[0].index);
		ASSERT_NE(consumer, nullptr);
		ASSERT_EQ(consumer->operands.size(), 2u);
		for (const Operand &edge : consumer->operands) {
			EXPECT_TRUE(edge == consumer->operands.front());
			EXPECT_EQ(edge.signature(ops).width, 9);
			EXPECT_EQ(edge.signature(ops).id, sum.id);
		}
		for (size_t i = 1; i < roots.size(); ++i) {
			EXPECT_TRUE(roots[i] == consumer->operands.front());
			EXPECT_EQ(roots[i].signature(ops).width, 9);
			EXPECT_EQ(roots[i].signature(ops).id, sum.id);
		}
	}
	EXPECT_TRUE(is_clean());
}

TEST_F(ArithmeticRegistry, TidyPreservesSignaturesOnRootOnlyDuplicates) {
	SimpleOperationSet ops;
	Operand x = Operand::varOf(0);
	Operation add(Operation::ADD, {x, x});
	vector<Operand> roots = {ops.pushExpr(add), ops.pushExpr(add)};
	Signature fixed = numeric(Signature::REAL, 8, -3, 10, true, 1);
	auto inferred = checkTypes(ops, roots, {fixed}, *this);
	auto mapping = tidy(ops, roots);
	ASSERT_EQ(ops.size(), 1u);
	for (const Operand &root : roots) {
		Signature result = mapping.map(root).signature(ops);
		ASSERT_FALSE(result.empty());
		EXPECT_TRUE(result == inferred.front());
		EXPECT_EQ(result.width, 9);
		EXPECT_EQ(result.offset, -3);
		EXPECT_EQ(result.radix, 10);
		EXPECT_TRUE(result.isSigned);
	}
	EXPECT_TRUE(is_clean());
}

TEST_F(ArithmeticRegistry, FailedRecheckClearsProducerSignatures) {
	SimpleOperationSet ops;
	Operand x = Operand::varOf(0);
	Operand sum = ops.pushExpr(Operation(Operation::ADD, {x, x}));
	Operand copy = ops.pushExpr(Operation(sum));
	vector<Operand> roots = {copy};
	Signature byte = numeric(Signature::INTEGER, 8, 0, 2, false, 1);
	ASSERT_EQ(checkTypes(ops, roots, {byte}, *this).front().width, 9);
	EXPECT_EQ(copy.signature(ops).width, 9);
	expectFailure(checkTypes(ops, roots, {Signature(Signature::BOOL, boolId)}, *this).front(), true);
	EXPECT_TRUE(sum.signature(ops).empty());
	EXPECT_TRUE(copy.signature(ops).empty());
	EXPECT_TRUE(is_clean());
}

TEST_F(ArithmeticRegistry, ExpressionSignatureRequiresItsProducer) {
	SimpleOperationSet ops;
	Operand edge = Operand::exprOf(0);
	expectFailure(edge.signature(), false);
	expectFailure(edge.signature(ops), false);
}

TEST(OperandCache, TidySharesUncheckedResults) {
	SimpleOperationSet ops;
	Operand x = Operand::varOf(0);
	Operation add(Operation::ADD, {x, x});
	vector<Operand> roots = {ops.pushExpr(add), ops.pushExpr(add)};
	roots = tidy(ops, roots).map(roots);
	ASSERT_EQ(roots.size(), 2u);
	EXPECT_EQ(ops.size(), 1u);
	EXPECT_TRUE(roots[0] == roots[1]);
	EXPECT_TRUE(roots[0].signature(ops).empty());
	EXPECT_TRUE(roots[1].signature(ops).empty());
	EXPECT_TRUE(is_clean());
}

TEST(OperandCache, ReplacementUsesTheSamePositionsForLiteralsAndExpressions) {
	RuleSet rules;
	Operand one = Operand::intOf(1), two = Operand::intOf(2);
	Operand addition = rules.sub.pushExpr(Operation(Operation::ADD, {one, two}));
	Operand x = Operand::varOf(0), y = Operand::varOf(1), z = Operand::varOf(2);
	for (Operand replacement : {one, addition}) {
		for (auto positions : vector<vector<size_t>>{{}, {0, 1, 2}, {0, 2}}) {
			SimpleOperationSet ops;
			Operand sum = ops.pushExpr(Operation(Operation::ADD, {x, y, z}));
			replace(ops, rules, Match{replacement, sum.index, positions, {}});
			bool partial = positions.size() == 2;
			vector<Operand> expected = {one};
			if (replacement.isExpr()) expected.push_back(two);
			if (partial) expected.push_back(y);
			auto result = ops.getExpr(sum.index);
			EXPECT_EQ(result->func, partial or replacement.isExpr() ? Operation::ADD : Operation::IDENTITY);
			EXPECT_EQ(result->operands, expected);
			EXPECT_TRUE(is_clean());
		}
	}
}

TEST_F(ArithmeticRegistry, InvalidReplacementPositionsLeaveGraphUnchanged) {
	RuleSet rules;
	Operand one = Operand::intOf(1);
	Operand negation = rules.sub.pushExpr(Operation(Operation::NEGATION, {one}));
	Operand x = Operand::varOf(0);
	Signature byte = numeric(Signature::INTEGER, 8, 0, 2, false, 1);
	SimpleOperationSet ops;
	Operand sum = ops.pushExpr(Operation(Operation::ADD, {x, x, x}));
	Operand consumer = ops.pushExpr(Operation(Operation::NEGATION, {sum}));
	vector<Operand> roots = {sum, consumer};
	auto initial = checkTypes(ops, roots, {byte}, *this);
	ASSERT_TRUE(is_clean());
	for (Operand replacement : {one, negation}) {
		for (auto positions : vector<vector<size_t>>{{0, 1, 2, 3}, {0, 0, 2}, {2, 1}, {3}}) {
			for (bool checked : {false, true}) {
				Match match{replacement, sum.index, positions, {}};
				if (checked) {
					replace(ops, rules, match, roots, {byte}, *this);
				} else {
					replace(ops, rules, match);
				}
				ASSERT_FALSE(is_clean());
				flag_internal(-1);
				ASSERT_TRUE(is_clean());
				ASSERT_EQ(ops.size(), 2u);
				EXPECT_EQ(roots, (vector<Operand>{sum, consumer}));
				EXPECT_EQ(ops.getExpr(sum.index)->func, Operation::ADD);
				EXPECT_EQ(ops.getExpr(sum.index)->operands, (vector<Operand>{x, x, x}));
				EXPECT_EQ(ops.getExpr(consumer.index)->operands, (vector<Operand>{sum}));
				EXPECT_TRUE(sum.signature(ops) == initial[0]);
				EXPECT_TRUE(consumer.signature(ops) == initial[1]);
			}
		}
	}
}

TEST_F(ArithmeticRegistry, VariableReplacementInvalidatesSharedConsumers) {
	SimpleOperationSet ops;
	Signature byte = numeric(Signature::INTEGER, 8, 0, 2, false, 1);
	Operand x = Operand::varOf(0), zero = Operand::intOf(0);
	zero.cnst.signature = byte;
	Operand sum = ops.pushExpr(Operation(Operation::ADD, {x, zero}));
	Operand negated = ops.pushExpr(Operation(Operation::NEGATION, {sum}));
	Operand product = ops.pushExpr(Operation(Operation::MULTIPLY, {sum, sum}));
	Operand other = ops.pushExpr(Operation(Operation::ADD, {x, x}));
	vector<Operand> roots = {sum, negated, product, other};
	auto initial = checkTypes(ops, roots, {byte}, *this);
	ASSERT_EQ(initial[0].width, 9);
	ASSERT_EQ(initial[1].width, 10);

	Match match{Operand::varOf(0), sum.index, {0, 1}, {{0, Operation(Operation::IDENTITY, {x})}}};
	replace(ops, RuleSet(), match);
	EXPECT_EQ(ops.getExpr(sum.index)->func, Operation::IDENTITY);
	for (Operand edge : {sum, negated, product}) {
		EXPECT_TRUE(edge.signature(ops).empty());
	}
	EXPECT_TRUE(other.signature(ops) == initial[3]);

	auto updated = checkTypes(ops, roots, {byte}, *this);
	EXPECT_TRUE(updated[0] == byte);
	EXPECT_EQ(updated[1].width, 9);
	EXPECT_EQ(updated[2].width, 16);
	EXPECT_TRUE(updated[3] == initial[3]);
	EXPECT_TRUE(is_clean());
}

TEST_F(ArithmeticRegistry, PartialConstantReplacementPreservesUnmatchedInput) {
	SimpleOperationSet ops;
	Signature byte = numeric(Signature::INTEGER, 8, 0, 2, false, 1);
	Operand x = Operand::varOf(0), zero = Operand::intOf(0);
	zero.cnst.signature = byte;
	Operand sum = ops.pushExpr(Operation(Operation::ADD, {x, zero, zero}));
	Operand negated = ops.pushExpr(Operation(Operation::NEGATION, {sum}));
	vector<Operand> roots = {negated};
	auto initial = checkTypes(ops, roots, {byte}, *this);
	ASSERT_EQ(initial.front().width, 11);

	replace(ops, RuleSet(), Match{zero, sum.index, {1, 2}, {}});
	EXPECT_EQ(ops.getExpr(sum.index)->func, Operation::ADD);
	EXPECT_EQ(ops.getExpr(sum.index)->operands, (vector<Operand>{x, zero}));
	EXPECT_TRUE(sum.signature(ops).empty());
	EXPECT_TRUE(negated.signature(ops).empty());
	auto updated = checkTypes(ops, roots, {byte}, *this);
	EXPECT_EQ(sum.signature(ops).width, 9);
	EXPECT_EQ(updated.front().width, 10);
	EXPECT_TRUE(is_clean());
}

TEST_F(ArithmeticRegistry, CheckedReplacementAcceptsNarrowingAndRemapsFoldedRoots) {
	SimpleOperationSet ops;
	Signature byte = numeric(Signature::INTEGER, 8, 0, 2, false, 1);
	Operand x = Operand::varOf(0), zero = Operand::intOf(0);
	zero.cnst.signature = byte;
	Operand sum = ops.pushExpr(Operation(Operation::ADD, {x, zero}));
	Operand negated = ops.pushExpr(Operation(Operation::NEGATION, {sum}));
	vector<Operand> roots = {negated, sum};
	checkTypes(ops, roots, {byte}, *this);
	replace(ops, RuleSet(), Match{x, sum.index, {}, {{0, Operation(Operation::IDENTITY, {x})}}},
		roots, {byte}, *this);
	ASSERT_EQ(roots.size(), 2u);
	EXPECT_EQ(roots[0].signature(ops).width, 9);
	EXPECT_TRUE(roots[1].signature(ops) == byte);
	EXPECT_TRUE(is_clean());

	replace(ops, RuleSet(), Match{zero, sum.index, {}, {}}, roots, {byte}, *this);
	ASSERT_EQ(roots.size(), 2u);
	EXPECT_TRUE(roots[0].isConst());
	EXPECT_TRUE(roots[1].isConst());
	EXPECT_TRUE(roots[1].signature() == byte);
	EXPECT_TRUE(is_clean());
}

TEST_F(ArithmeticRegistry, CheckedReplacementReportsWideningAtEveryAffectedOperation) {
	SimpleOperationSet ops;
	vector<Signature> vars = {numeric(Signature::INTEGER, 8, 0, 2, false, 1),
		resolveNumeric(1, numeric(Signature::INTEGER, 12))};
	Operand x = Operand::varOf(0), y = Operand::varOf(1);
	Operand sum = ops.pushExpr(Operation(Operation::ADD, {x, x}));
	Operand negated = ops.pushExpr(Operation(Operation::NEGATION, {sum}));
	Operand product = ops.pushExpr(Operation(Operation::MULTIPLY, {sum, sum}));
	vector<Operand> roots = {negated, product};
	checkTypes(ops, roots, vars, *this);
	replace(ops, RuleSet(), Match{x, sum.index, {}, {{0, Operation(Operation::IDENTITY, {y})}}},
		roots, vars, *this);
	EXPECT_FALSE(is_clean());
	flag_internal(-3);
	EXPECT_TRUE(is_clean());
	EXPECT_TRUE(sum.signature(ops) == vars[1]);
	EXPECT_EQ(negated.signature(ops).width, 13);
	EXPECT_EQ(product.signature(ops).width, 24);
}

TEST_F(ArithmeticRegistry, CheckedReplacementRejectsFinerGridWithinFamily) {
	SimpleOperationSet ops;
	Signature a = resolveNumeric(1, numeric(Signature::REAL, 8, -2, 2, true));
	Signature b = resolveNumeric(1, numeric(Signature::REAL, 8, -3, 2, true));
	Operand x = Operand::varOf(0), y = Operand::varOf(1);
	Operand input = ops.pushExpr(Operation(Operation::IDENTITY, {x}));
	vector<Operand> roots = {input};
	checkTypes(ops, roots, {a, b}, *this);
	replace(ops, RuleSet(), Match{x, input.index, {}, {{0, Operation(Operation::IDENTITY, {y})}}},
		roots, {a, b}, *this);
	EXPECT_FALSE(is_clean());
	flag_internal(-1);
	EXPECT_TRUE(is_clean());
	EXPECT_TRUE(input.signature(ops) == b);
}

TEST_F(ArithmeticRegistry, CheckedReplacementRejectsDifferentFamilyAndNominalType) {
	for (bool numericType : {true, false}) {
		SimpleOperationSet ops;
		Signature a = numericType ? resolveNumeric(1, numeric(Signature::INTEGER, 8)) : Signature(Signature::BOOL, 1);
		Signature b = numericType ? resolveNumeric(2, numeric(Signature::INTEGER, 8)) : Signature(Signature::BOOL, 2);
		Operand x = Operand::varOf(0), y = Operand::varOf(1);
		Operand input = ops.pushExpr(Operation(Operation::IDENTITY, {x}));
		vector<Operand> roots = {input};
		checkTypes(ops, roots, {a, b}, *this);
		replace(ops, RuleSet(), Match{x, input.index, {}, {{0, Operation(Operation::IDENTITY, {y})}}},
			roots, {a, b}, *this);
		EXPECT_FALSE(is_clean());
		flag_internal(-1);
		EXPECT_TRUE(is_clean());
		EXPECT_TRUE(input.signature(ops) == b);
	}
}

TEST_F(ArithmeticRegistry, ExpressionReplacementInvalidatesSharedConsumers) {
	Expression a = Expression::varOf(0), b = Expression::varOf(1);
	RuleSet rules({(a - b) > (a + (-b))});
	SimpleOperationSet ops;
	Operand x = Operand::varOf(0), y = Operand::varOf(1);
	Operand input = ops.pushExpr(Operation(Operation::ADD, {x, x}));
	Operand diff = ops.pushExpr(Operation(Operation::SUBTRACT, {input, y}));
	Operand negated = ops.pushExpr(Operation(Operation::NEGATION, {diff}));
	Operand product = ops.pushExpr(Operation(Operation::MULTIPLY, {diff, diff}));
	Operand other = ops.pushExpr(Operation(Operation::ADD, {y, y}));
	vector<Operand> roots = {diff, negated, product, other};
	Signature byte = numeric(Signature::INTEGER, 8, 0, 2, false, 1);
	auto initial = checkTypes(ops, roots, {byte, byte}, *this);
	Signature captured = input.signature(ops);
	auto matches = arithmetic::search(ops, roots, rules, 1);
	ASSERT_EQ(matches.size(), 1u);
	ASSERT_TRUE(matches.front().vars.at(0).operands.front() == input);
	replace(ops, rules, matches.front());
	ASSERT_EQ(ops.getExpr(diff.index)->func, Operation::ADD);
	for (Operand edge : {diff, negated, product}) {
		EXPECT_TRUE(edge.signature(ops).empty());
	}
	for (Operand edge : ops.getExpr(diff.index)->operands) {
		if (edge != input) {
			ASSERT_TRUE(edge.isExpr());
			EXPECT_TRUE(edge.signature(ops).empty());
		}
	}
	State state;
	for (int step = 0; step < 5; ++step) {
		state.set(0, step >= 1 and step <= 2 ? Value::intOf(5) : Value::gnd(Value::INT), true);
		state.set(1, step >= 2 and step <= 3 ? Value::intOf(3) : Value::gnd(Value::INT), true);
		Value result = evaluate(ops, diff, state).val;
		if (step == 2) {
			expectInteger(result, 7);
		} else {
			EXPECT_TRUE(result.isNeutral());
		}
	}
	EXPECT_TRUE(input.signature(ops) == captured);
	EXPECT_TRUE(other.signature(ops) == initial[3]);
	auto updated = checkTypes(ops, roots, {byte, byte}, *this);
	EXPECT_EQ(updated[0].width, 11);
	EXPECT_EQ(updated[1].width, 12);
	EXPECT_EQ(updated[2].width, 22);
	EXPECT_TRUE(is_clean());
}

TEST_F(ArithmeticRegistry, PartialExpressionReplacementExtractsOnlyMatchedInputs) {
	Expression a = Expression::varOf(0), b = Expression::varOf(1);
	RuleSet rules({(a + (-b)) > (a - b)});
	SimpleOperationSet ops;
	Operand x = Operand::varOf(0), y = Operand::varOf(1);
	Operand negative = ops.pushExpr(Operation(Operation::NEGATION, {y}));
	Operand sum = ops.pushExpr(Operation(Operation::ADD, {x, negative, y}));
	Operand consumer = ops.pushExpr(Operation(Operation::NEGATION, {sum}));
	vector<Operand> roots = {consumer};
	Signature byte = numeric(Signature::INTEGER, 8, 0, 2, false, 1);
	checkTypes(ops, roots, {byte, byte}, *this);
	auto matches = arithmetic::search(ops, roots, rules);
	auto partial = find_if(matches.begin(), matches.end(), [](const Match &m) {
		return m.top == vector<size_t>{0, 1};
	});
	ASSERT_TRUE(partial != matches.end());
	replace(ops, rules, *partial);
	const auto &args = ops.getExpr(sum.index)->operands;
	ASSERT_EQ(args.size(), 2u);
	ASSERT_TRUE(args[0].isExpr());
	EXPECT_EQ(ops.getExpr(args[0].index)->func, Operation::SUBTRACT);
	EXPECT_TRUE(args[1] == y);
	for (Operand edge : {args[0], sum, consumer}) {
		EXPECT_TRUE(edge.signature(ops).empty());
	}
	EXPECT_EQ(checkTypes(ops, roots, {byte, byte}, *this).front().width, 11);
	EXPECT_TRUE(is_clean());
}

TEST_F(ArithmeticRegistry, CheckedExpressionReplacementReportsWiderSum) {
	Expression a = Expression::varOf(0), b = Expression::varOf(1);
	RuleSet rules({(a - b) > (a + (-b))});
	Expression expr = a - b;
	vector<Operand> roots = {expr.top};
	Signature byte = numeric(Signature::INTEGER, 8, 0, 2, false, 1);
	ASSERT_EQ(checkTypes(expr, roots, {byte, byte}, *this).front().width, 9);
	auto matches = arithmetic::search(expr, roots, rules, 1);
	ASSERT_EQ(matches.size(), 1u);
	ASSERT_TRUE(matches.front().vars.at(0).operands.front() == a.top);
	// An empty position list denotes a full replacement at the same index.
	matches.front().top.clear();
	replace(expr, rules, matches.front(), roots, {byte, byte}, *this);
	EXPECT_FALSE(is_clean());
	flag_internal(-1);
	EXPECT_TRUE(is_clean());
	EXPECT_EQ(roots.front().signature(expr).width, 10);
}

TEST_F(ArithmeticRegistry, LocalExtractionLeavesBothOperationsUnchecked) {
	Operand x = Operand::varOf(0);
	Operation sum(Operation::ADD, {x, x, x});
	Signature byte = numeric(Signature::INTEGER, 8, 0, 2, false, 1);
	sum.signature = sum.getSignature({byte}, {}, *this);
	ASSERT_FALSE(sum.signature.empty());
	Operation group = sum.extract({0, 1}, 7);
	EXPECT_TRUE(sum.signature.empty());
	EXPECT_TRUE(group.signature.empty());
	EXPECT_TRUE(sum.operands.front() == group.op());
	EXPECT_TRUE(is_clean());
}

TEST_F(ArithmeticRegistry, ExtractionInvalidatesOnlyTheEditedSumAndItsConsumers) {
	SimpleOperationSet ops;
	Operand x = Operand::varOf(0);
	Operand sum = ops.pushExpr(Operation(Operation::ADD, {x, x, x, x}));
	Operand negated = ops.pushExpr(Operation(Operation::NEGATION, {sum}));
	Operand product = ops.pushExpr(Operation(Operation::MULTIPLY, {sum, sum}));
	Operand unrelated = ops.pushExpr(Operation(Operation::ADD, {x, x}));
	vector<Operand> roots = {sum, negated, product, unrelated};
	Signature byte = numeric(Signature::INTEGER, 8, 0, 2, false, 1);
	auto initial = checkTypes(ops, roots, {byte}, *this);
	ASSERT_EQ(initial[0].width, 10);

	Operand group = extract(ops, sum.index, {0, 1, 2});
	EXPECT_EQ(ops.getExpr(sum.index)->operands, (vector<Operand>{group, x}));
	EXPECT_EQ(ops.getExpr(group.index)->operands, (vector<Operand>{x, x, x}));
	for (Operand edge : {group, sum, negated, product}) {
		EXPECT_TRUE(edge.signature(ops).empty());
	}
	EXPECT_TRUE(unrelated.signature(ops) == initial[3]);

	auto updated = checkTypes(ops, roots, {byte}, *this);
	EXPECT_EQ(group.signature(ops).width, 10);
	EXPECT_EQ(updated[0].width, 11);
	EXPECT_EQ(updated[1].width, 12);
	EXPECT_EQ(updated[2].width, 22);
	EXPECT_TRUE(updated[3] == initial[3]);
	EXPECT_TRUE(is_clean());
}

TEST_F(ArithmeticRegistry, TypedBareRootsRejectUncheckedAndDifferentSignatures) {
	Signature byte = numeric(Signature::INTEGER, 8, 0, 2, false, 1);
	Expression bare = Expression::varOf(0);
	ASSERT_TRUE(checkTypes(bare, {byte}, *this) == byte);
	for (Signature type : {Signature(Signature::UNKNOWN), Signature(Signature::TERM, 8),
			numeric(Signature::INTEGER, 8, 0, 2, false, 2), Signature(Signature::INTEGER, 1, {2})}) {
		Expression replacement = Expression::varOf(1);
		replacement.top.cacheSignature(type);
		bare.substitute({0}, {replacement});
		EXPECT_TRUE(bare.top == Operand::varOf(0));
		Mapping<Operand> mapping;
		mapping.set(bare.top, replacement.top);
		bare.substitute(mapping);
		EXPECT_TRUE(bare.top == Operand::varOf(0));
		flag_internal(-2);
		EXPECT_TRUE(is_clean());
	}
}

TEST_F(ArithmeticRegistry, MappingChecksOriginalProducerBeforeInvalidation) {
	Expression expr;
	Operand x = Operand::varOf(0), y = Operand::varOf(1);
	Operand producer = expr.pushExpr(Operation(Operation::IDENTITY, {x}));
	expr.top = expr.pushExpr(Operation(Operation::IDENTITY, {producer}));
	Signature flag(Signature::BOOL, 1);
	ASSERT_TRUE(checkTypes(expr, {flag, flag}, *this) == flag);
	y.cacheSignature(flag);
	Operand wire = Operand::varOf(2);
	wire.cacheSignature(Signature(Signature::WIRE, 2));
	Mapping<Operand> mapping;
	mapping.set(x, y);
	mapping.set(producer, wire);
	expr.substitute(mapping);
	EXPECT_TRUE(expr.getExpr(producer.index)->operands.front() == y);
	EXPECT_TRUE(expr.getExpr(expr.top.index)->operands.front() == producer);
	EXPECT_TRUE(expr.top.signature(expr).empty());
	flag_internal(-1);
	EXPECT_TRUE(is_clean());
}

TEST_F(ArithmeticRegistry, SubstitutionInvalidatesSharedConsumers) {
	SimpleOperationSet ops;
	Operand x = Operand::varOf(0), y = Operand::varOf(1);
	Operand sum = ops.pushExpr(Operation(Operation::ADD, {x, y}));
	Operand negated = ops.pushExpr(Operation(Operation::NEGATION, {sum}));
	Operand product = ops.pushExpr(Operation(Operation::MULTIPLY, {sum, sum}));
	Operand independent = ops.pushExpr(Operation(Operation::ADD, {y, y}));
	vector<Operand> roots = {sum, negated, product, independent};
	vector<Signature> vars = {numeric(Signature::INTEGER, 8, 0, 2, false, 1),
		numeric(Signature::INTEGER, 8, 0, 2, false, 2)};
	auto initial = checkTypes(ops, roots, vars, *this);
	ASSERT_NE(initial[0].id, initial[3].id);

	vars.push_back(vars[0]);
	Expression replacement(Operation::IDENTITY, vector<Operand>{Operand::varOf(2)});
	ASSERT_TRUE(checkTypes(replacement, vars, *this) == vars[0]);
	substitute(ops, {0}, {replacement});
	Operand imported = ops.getExpr(sum.index)->operands.front();
	ASSERT_TRUE(imported.isExpr());
	EXPECT_TRUE(imported.signature(ops) == vars[0]);
	for (Operand root : {sum, negated, product}) {
		EXPECT_TRUE(root.signature(ops).empty());
	}
	EXPECT_TRUE(independent.signature(ops) == initial[3]);

	requests.clear();
	auto updated = checkTypes(ops, roots, vars, *this);
	ASSERT_EQ(requests.size(), 3u);
	EXPECT_EQ(requests.front().first, vars[0].id);
	EXPECT_NE(updated[0].id, initial[3].id);
	for (size_t i = 0; i < 3; ++i) {
		EXPECT_EQ(updated[i].id, initial[i].id);
		EXPECT_EQ(updated[i].width, initial[i].width);
	}
	EXPECT_TRUE(updated[3] == initial[3]);

	// The imported producer now follows its consumers in storage order.
	Expression original = Expression::varOf(0);
	checkTypes(original, vars, *this);
	substitute(ops, {2}, {original});
	EXPECT_TRUE(imported.signature(ops).empty());
	for (Operand root : {sum, negated, product}) {
		EXPECT_TRUE(root.signature(ops).empty());
	}
	EXPECT_TRUE(independent.signature(ops) == initial[3]);
	EXPECT_TRUE(is_clean());
}

TEST_F(ArithmeticRegistry, SubstitutionInvalidatesEvenWhenRenumberingWouldPreserveTypes) {
	Expression expr(Operation::NEGATION, vector<Operand>{Operand::varOf(0)});
	Signature byte = numeric(Signature::INTEGER, 8, 0, 2, false, 1);
	auto initial = checkTypes(expr, {byte, byte}, *this);
	Mapping<int> renumber(-1);
	renumber.set(0, 1);
	expr.renumberVars(renumber);
	EXPECT_TRUE(expr.top.signature(expr) == initial);
	Expression replacement = Expression::varOf(0);
	checkTypes(replacement, {byte}, *this);
	expr.substitute({1}, {replacement});
	EXPECT_TRUE(expr.top.signature(expr).empty());
	EXPECT_TRUE(checkTypes(expr, {byte, byte}, *this) == initial);
	EXPECT_TRUE(is_clean());
}

TEST_F(ArithmeticRegistry, MappingSubstitutionInvalidatesSharedConsumers) {
	Expression expr;
	Operand x = Operand::varOf(0), y = Operand::varOf(1);
	Operand sum = expr.pushExpr(Operation(Operation::ADD, {x, x}));
	Operand negated = expr.pushExpr(Operation(Operation::NEGATION, {sum}));
	Operand product = expr.pushExpr(Operation(Operation::MULTIPLY, {sum, sum}));
	Operand other = expr.pushExpr(Operation(Operation::ADD, {y, y}));
	expr.top = product;
	vector<Operand> roots = {sum, negated, product, other};
	vector<Signature> vars = {numeric(Signature::INTEGER, 8, 0, 2, false, 1),
		numeric(Signature::INTEGER, 8, 0, 2, false, 1)};
	auto initial = checkTypes(expr, roots, vars, *this);

	Mapping<Operand> mapping;
	mapping.set(x, x);
	Expression bare(x);
	checkTypes(bare, vars, *this);
	bare.substitute(mapping);
	EXPECT_TRUE(bare.top.signature() == vars[0]);
	expr.substitute(mapping);
	EXPECT_TRUE(expr.getExpr(sum.index)->operands.front().signature() == vars[0]);
	for (size_t i = 0; i < roots.size(); ++i) {
		EXPECT_TRUE(roots[i].signature(expr) == initial[i]);
	}

	y.cacheSignature(vars[1]);
	mapping.set(x, y);
	bare.substitute(mapping);
	EXPECT_TRUE(bare.top == y);
	EXPECT_TRUE(checkTypes(bare, vars, *this) == vars[1]);
	expr.substitute(mapping);
	for (Operand root : {sum, negated, product}) {
		EXPECT_TRUE(root.signature(expr).empty());
	}
	EXPECT_TRUE(other.signature(expr) == initial[3]);
	auto updated = checkTypes(expr, roots, vars, *this);
	EXPECT_TRUE(updated[0] == initial[3]);
	EXPECT_EQ(updated[1].width, 10);
	EXPECT_EQ(updated[2].width, 18);
	EXPECT_TRUE(is_clean());
}

TEST_F(ArithmeticRegistry, MappingSubstitutionRedirectsEdgesAndRootWithoutRetypingProducers) {
	Expression expr;
	Operand x = Operand::varOf(0), y = Operand::varOf(1);
	Operand before = expr.pushExpr(Operation(Operation::ADD, {x, x}));
	Operand consumer = expr.pushExpr(Operation(Operation::NEGATION, {before}));
	Operand after = expr.pushExpr(Operation(Operation::ADD, {y, y}));
	expr.top = before;
	vector<Operand> roots = {before, consumer, after};
	vector<Signature> vars = {numeric(Signature::INTEGER, 8, 0, 2, false, 1),
		numeric(Signature::INTEGER, 8, 0, 2, false, 1)};
	auto initial = checkTypes(expr, roots, vars, *this);
	Mapping<Operand> mapping;
	mapping.set(before, after);
	expr.substitute(mapping);
	EXPECT_TRUE(expr.top == after);
	EXPECT_TRUE(expr.getExpr(consumer.index)->operands.front() == after);
	EXPECT_TRUE(before.signature(expr) == initial[0]);
	EXPECT_TRUE(after.signature(expr) == initial[2]);
	EXPECT_TRUE(consumer.signature(expr).empty());
	auto updated = checkTypes(expr, roots, vars, *this);
	EXPECT_EQ(updated[1].id, initial[1].id);
	EXPECT_EQ(updated[1].width, initial[1].width);
	EXPECT_TRUE(is_clean());
}

TEST(OperandCache, RenumberingPreservesSignaturesUntilReferencesBecomeUndefined) {
	Signature type = numeric(Signature::REAL, 12, -3, 10, true, 7);
	type.bounds = {2, 4};
	SimpleOperationSet ops;
	Operand identity = ops.pushExpr(Operation(Operation::IDENTITY, {Operand::varOf(0)}));
	vector<Operand> roots = {Operand::varOf(0), identity};
	checkTypes(ops, roots, {type});

	// Move the producer along with its references.
	SimpleOperationSet moved;
	for (size_t i = 0; i < 5; ++i) {
		moved.pushExpr(Operation(Operand::intOf(0)));
	}
	ASSERT_EQ(moved.pushExpr(*ops.getExpr(identity.index)).index, 5u);
	auto check = [&](auto mapping) {
		mapping.set(0, 5);
		mapping.set(5, mapping.undef);
		for (Operand edge : roots) {
			edge.renumberVars(mapping).renumberExprs(mapping);
			EXPECT_EQ(edge.index, 5u);
			Signature cached = edge.signature(moved);
			ASSERT_FALSE(cached.empty());
			EXPECT_TRUE(cached == type);
			EXPECT_EQ(cached.width, 12);
			EXPECT_EQ(cached.offset, -3);
			EXPECT_EQ(cached.radix, 10);
			EXPECT_TRUE(cached.isSigned);
			edge.renumberVars(mapping).renumberExprs(mapping);
			EXPECT_TRUE(edge.isUndef());
			EXPECT_TRUE(edge.signature(moved).empty());
		}
	};
	check(Mapping<int>(-1));
	check(Mapping<size_t>(std::numeric_limits<size_t>::max()));
	EXPECT_TRUE(is_clean());
}

TEST(OperandCache, OffsetAndAppendPreserveCheckedReferences) {
	Signature type(Signature::TYPE, 7, {2, 4});
	Expression source;
	Operand inner = source.pushExpr(Operation(Operation::IDENTITY, {Operand::varOf(0)}));
	source.top = source.pushExpr(Operation(Operation::IDENTITY, {inner}));
	ASSERT_TRUE(checkTypes(source, {type}) == type);
	Operand shifted = source.top;
	shifted.offsetExpr(3);
	EXPECT_EQ(shifted.index, source.top.index + 3);
	EXPECT_TRUE(shifted.cnst.signature.empty());

	Expression destination;
	for (int i = 0; i < 3; ++i) {
		destination.pushExpr(Operation(Operand::intOf(i)));
	}
	Operand imported = destination.append(source);
	ASSERT_TRUE(shifted == imported);
	EXPECT_TRUE(shifted.signature(destination) == type);
	ASSERT_NE(imported.index, source.top.index);
	EXPECT_TRUE(imported.signature(destination) == type);
	const Operation *outer = destination.getExpr(imported.index);
	ASSERT_NE(outer, nullptr);
	const Operand &edge = outer->operands.front();
	ASSERT_TRUE(edge.isExpr());
	EXPECT_NE(edge.index, inner.index);
	EXPECT_TRUE(edge.signature(destination) == type);
	const Operation *copied = destination.getExpr(edge.index);
	ASSERT_NE(copied, nullptr);
	EXPECT_TRUE(copied->operands.front() == Operand::varOf(0));
	EXPECT_TRUE(copied->operands.front().signature(destination) == type);
	EXPECT_TRUE(is_clean());
}

TEST_F(ArithmeticRegistry, RefreshesOperandSignaturesWithoutChangingReferenceIdentity) {
	SimpleOperationSet ops;
	Operand x = Operand::varOf(0);
	Operand sum = ops.pushExpr(Operation(Operation::ADD, {x, x}));
	Operand negated = ops.pushExpr(Operation(Operation::NEGATION, {sum}));
	vector<Operand> roots = {x, sum, negated, Operand::varOf(1), Operand::intOf(7)};
	for (Signature input : {numeric(Signature::INTEGER, 8, 0, 2, false, 1),
			numeric(Signature::REAL, 12, -3, 10, true, 2)}) {
		Signature matrix = input;
		matrix.bounds = {input.width, 3};
		requests.clear();
		auto results = checkTypes(ops, roots, {input, matrix}, *this);
		ASSERT_FALSE(requests.empty());
		EXPECT_EQ(requests.front().first, input.id);
		ASSERT_EQ(results.size(), roots.size());
		auto check = [&](const Operand &edge, const Operand &original, Signature expected) {
			if (edge.isExpr()) {
				EXPECT_TRUE(edge.cnst.signature.empty());
				EXPECT_TRUE(original.signature(ops) == expected);
			}
			Signature actual = edge.signature(ops);
			ASSERT_FALSE(actual.empty());
			EXPECT_TRUE(actual == expected);
			EXPECT_EQ(actual.bounds, expected.bounds);
			EXPECT_EQ(actual.width, expected.width);
			EXPECT_EQ(actual.offset, expected.offset);
			EXPECT_EQ(actual.radix, expected.radix);
			EXPECT_EQ(actual.isSigned, expected.isSigned);
			EXPECT_TRUE(edge == original);
			EXPECT_FALSE(edge < original);
			EXPECT_FALSE(original < edge);
		};
		check(roots[0], x, input);
		check(roots[1], sum, results[1]);
		check(roots[2], negated, results[2]);
		check(roots[3], Operand::varOf(1), matrix);
		check(roots[4], Operand::intOf(7), Signature::INTEGER);
		for (const Operand &edge : ops.getExpr(sum.index)->operands) {
			check(edge, x, input);
		}
		check(ops.getExpr(negated.index)->operands.front(), sum, results[1]);
	}
	EXPECT_TRUE(is_clean());
}

}
