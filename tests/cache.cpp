#include "type_fixtures.h"

namespace arithmetic_test {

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
		Signature sum = ops.getExpr(difference.index)->operands.front().signature();
		ASSERT_EQ(sum.width, 9);
		roots = tidy(ops, roots).map(roots);
		ASSERT_EQ(ops.size(), 2u);
		ASSERT_EQ(roots.size(), retainSums ? 3u : 1u);
		const Operation *consumer = ops.getExpr(roots[0].index);
		ASSERT_NE(consumer, nullptr);
		ASSERT_EQ(consumer->operands.size(), 2u);
		for (const Operand &edge : consumer->operands) {
			EXPECT_TRUE(edge == consumer->operands.front());
			EXPECT_EQ(edge.signature().width, 9);
			EXPECT_EQ(edge.signature().id, sum.id);
		}
		for (size_t i = 1; i < roots.size(); ++i) {
			EXPECT_TRUE(roots[i] == consumer->operands.front());
			EXPECT_EQ(roots[i].signature().width, 9);
			EXPECT_EQ(roots[i].signature().id, sum.id);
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
		Signature result = mapping.map(root).signature();
		ASSERT_FALSE(result.empty());
		EXPECT_TRUE(result == inferred.front());
		EXPECT_EQ(result.width, 9);
		EXPECT_EQ(result.offset, -3);
		EXPECT_EQ(result.radix, 10);
		EXPECT_TRUE(result.isSigned);
	}
	EXPECT_TRUE(is_clean());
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
	EXPECT_TRUE(roots[0].signature().empty());
	EXPECT_TRUE(roots[1].signature().empty());
	EXPECT_TRUE(is_clean());
}

TEST(OperandCache, RenumberingPreservesSignaturesUntilReferencesBecomeUndefined) {
	Signature type = numeric(Signature::REAL, 12, -3, 10, true, 7);
	type.bounds = {2, 4};
	SimpleOperationSet ops;
	Operand identity = ops.pushExpr(Operation(Operation::IDENTITY, {Operand::varOf(0)}));
	vector<Operand> roots = {Operand::varOf(0), identity};
	checkTypes(ops, roots, {type});

	auto check = [&](auto mapping) {
		mapping.set(0, 5);
		mapping.set(5, mapping.undef);
		for (Operand edge : roots) {
			edge.applyVars(mapping).applyExprs(mapping);
			EXPECT_EQ(edge.index, 5u);
			Signature cached = edge.signature();
			ASSERT_FALSE(cached.empty());
			EXPECT_TRUE(cached == type);
			EXPECT_EQ(cached.width, 12);
			EXPECT_EQ(cached.offset, -3);
			EXPECT_EQ(cached.radix, 10);
			EXPECT_TRUE(cached.isSigned);
			edge.applyVars(mapping).applyExprs(mapping);
			EXPECT_TRUE(edge.isUndef());
			EXPECT_TRUE(edge.signature().empty());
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
	EXPECT_TRUE(shifted.signature() == type);

	Expression destination;
	destination.pushExpr(Operation(Operation::IDENTITY, {Operand::intOf(1)}));
	Operand imported = destination.append(source);
	ASSERT_NE(imported.index, source.top.index);
	EXPECT_TRUE(imported.signature() == type);
	const Operation *outer = destination.getExpr(imported.index);
	ASSERT_NE(outer, nullptr);
	const Operand &edge = outer->operands.front();
	ASSERT_TRUE(edge.isExpr());
	EXPECT_NE(edge.index, inner.index);
	EXPECT_TRUE(edge.signature() == type);
	const Operation *copied = destination.getExpr(edge.index);
	ASSERT_NE(copied, nullptr);
	EXPECT_TRUE(copied->operands.front() == Operand::varOf(0));
	EXPECT_TRUE(copied->operands.front().signature() == type);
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
		auto results = checkTypes(ops, roots, {input, matrix}, *this);
		ASSERT_EQ(results.size(), roots.size());
		auto check = [](const Operand &edge, const Operand &original, Signature expected) {
			Signature actual = edge.signature();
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
