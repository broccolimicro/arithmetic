#include "type_fixtures.h"

#include <arithmetic/algorithm.h>
#include <arithmetic/expression.h>
#include <arithmetic/rewrite.h>

using namespace arithmetic;

namespace {

struct Simplification : arithmetic_test::BooleanTyping {
	Expression a = Expression::varOf(0), b = Expression::varOf(1);
	Expression c = Expression::varOf(2), d = Expression::varOf(3);
	Expression zero = Expression::intOf(0), one = Expression::intOf(1);
	Expression two = Expression::intOf(2), three = Expression::intOf(3);

	void expectResult(const Expression &actual, const Expression &expected) {
		EXPECT_TRUE(areSame(actual, expected)) << actual << " expected " << expected;
		EXPECT_EQ(actual.size(), expected.size());
	}
};

TEST_F(Simplification, TidyCombinesConstantsAcrossNestedSumsAndProducts) {
	Expression input = ((d+two)+(ident(b)+three))*((c*three)*(two*ident(a)));
	Expression expected = mult({Expression::intOf(6), a, c, add({Expression::intOf(5), b, d})});
	input.tidy();
	expectResult(input, expected);
}

TEST_F(Simplification, TidySharesEquivalentSubtreesAcrossOrderedInputs) {
	Expression input = ((b+two)+(a+three))-((three+a)+(two+b));
	Expression expected = add({Expression::intOf(5), a, b});
	expected.push(Operation::SUBTRACT, {expected.top, expected.top});
	input.tidy();
	expectResult(input, expected);
}

TEST_F(Simplification, TidyPreservesNestedComparisonBoundaries) {
	Expression input = ((ident(d)==c)==(ident(b)==a)) && (Expression::boolOf(true)&&Expression::boolOf(false));
	Expression expected = Expression::boolOf(false) && ((c==d)==(a==b));
	input.tidy();
	expectResult(input, expected);
}

TEST_F(Simplification, TidySimplifiesArgumentsWithoutMovingParameters) {
	Expression input = call(member(ident(d), "read"), {c-(three-two), (b+two)+(three+a)}, {two*(one+three)});
	Expression expected = call(member(d, "read"), {c-one, add({Expression::intOf(5), a, b})}, {Expression::intOf(8)});
	input.tidy();
	expectResult(input, expected);
}

TEST_F(Simplification, TidyPreservesWireDependenciesThroughBothPhases) {
	Expression input = (wireOr(ident(a)) & (c & ident(b))) & ident(d);
	Expression expected = wireAnd({b, c, d, isValid(a)});
	Expression result = input;
	result.tidy();
	expectResult(result, expected);

	State state;
	for (int i = 0; i < 4; ++i) state.push_back(Value::gnd());
	int step = 0;
	for (int i : {2, 0, 3, 1, 0, 1, 2, 3}) {
		state.values[i] = state.values[i].isValid() ? Value::gnd() : Value::vdd();
		Value output = evaluate(result, result.top, state).val;
		EXPECT_TRUE(areSame(output, ++step == 4 ? Value::vdd() : Value::gnd())) << state;
		EXPECT_TRUE(areSame(output, evaluate(input, input.top, state).val)) << state;
	}
}

TEST_F(Simplification, MinimizeRemovesIdentitiesExposedByTidy) {
	Expression input = ((ident(b)+(three-three))*(three-two)) + (a*(two-one));
	Expression cleaned = one*(zero+b) + one*a;
	Expression expected = a+b;
	Expression result = input;
	result.tidy();
	expectResult(result, cleaned);
	expectResult(input.minimized(), expected);
	result.minimize();
	expectResult(result, expected);
}

TEST_F(Simplification, MinimizeCanonicalizesSubtractionInsideProduct) {
	Expression input = (c*(three-two))*((b+(two-two))-(a*one));
	Expression expected = c*(b+(-a));
	input.minimize();
	expectResult(input, expected);
}

TEST_F(Simplification, MinimizeRemapsRootThroughSuccessiveIdentities) {
	Expression input = (((a*(three-two))+(two-two))*one)+(three-(one+two));
	Expression expected = a;
	Expression result = input.minimized();
	expectResult(result, expected);
	for (Value value : {Value::gnd(Value::INT), Value::U(Value::INT), Value::intOf(-7),
			Value::U(Value::INT), Value::gnd(Value::INT), Value::X(Value::INT)}) {
		State state(0, value);
		EXPECT_TRUE(sameData(evaluate(input, input.top, state).val, evaluate(result, result.top, state).val)) << state;
	}
}

TEST_F(Simplification, MinimizeResolvesNestedFieldsWithCustomRulesOnly) {
	RuleSet fields{
		member(construct("Pair", {a,b}), "first") > a,
		member(construct("Pair", {a,b}), "second") > b
	};
	Expression input = member(member(construct("Pair", {d, construct("Pair", {c*(three-two), b})}),
		"second"), "first");
	// The projection rules replace the defaults, so multiplication remains.
	Expression expected = one*c;
	input.minimize(fields);
	expectResult(input, expected);
}

TEST_F(Simplification, TidyKeepsRightNestedSubtractionOrdered) {
	Expression input = ((three*three)-(b-(two-one)))-(a-(three-(two+one)));
	Expression expected = (Expression::intOf(9)-(b-one))-(a-zero);
	input.tidy();
	expectResult(input, expected);
}

TEST_F(Simplification, TidyPreservesMixedLiteralDiagnosticInsideCall) {
	Expression half = Expression::realOf(0.5);
	Expression input = call("f", {ident(c), (three-two)+(half+half)}, {three*two});
	Expression expected = call("f", {c, one+Expression::realOf(1.0)}, {Expression::intOf(6)});
	input.tidy();
	expectResult(input, expected);
}

TEST_F(Simplification, TidyPreservesTwoDifferentCallBoundariesWithIdenticalOperands) {
	Expression input = construct("Pair", {call("f", {ident(b), ident(c)}, {ident(a)}),
		call("f", {ident(c)}, {ident(a), ident(b)})});
	Expression expected = construct("Pair", {call("f", {b,c}, {a}), call("f", {c}, {a,b})});
	input.tidy();
	expectResult(input, expected);
}

TEST_F(Simplification, TidyFlattensOneUseWithoutChangingTheSharedProducer) {
	Expression input = ident(b)+ident(a);
	Operand shared = input.top;
	input.push(Operation::ADD, {shared, c.top});
	input.push(Operation::SUBTRACT, {input.top, shared});
	Expression expected = add({a,b,c})-(a+b);
	input.tidy();
	expectResult(input, expected);
	input.tidy();
	expectResult(input, expected);
}

TEST_F(Simplification, TidyPreservesMultiplicityWhenFlatteningSharedInputs) {
	Expression input = (b+one)+(ident(a)+two);
	input.push(Operation::ADD, {input.top, input.top, input.top});
	Expression expected = add({Expression::intOf(9), a,a,a,b,b,b});
	input.tidy();
	expectResult(input, expected);
}

TEST_F(Simplification, TidyKeepsRealCancellationBeforeSmallAddend) {
	Expression input = ident(a)+(ident(b)+ident(c));
	Expression expected = a+(b+c);
	State state;
	for (double x : {1.0, 1e16, -1e16}) state.push_back(Value::realOf(x));
	input.tidy();
	expectResult(input, expected);
	EXPECT_TRUE(sameData(evaluate(input, input.top, state).val, Value::realOf(1.0)));
}

TEST_F(Simplification, MinimizePreservesZeroProductDependencyInsideSum) {
	Expression input = ((a*(three-(one+two)))+(b*(three-two)))+zero;
	Expression expected = b+sync(zero, a);
	Expression result = input.minimized();
	expectResult(result, expected);
	for (Value x : {Value::gnd(Value::INT), Value::intOf(7), Value::gnd(Value::INT), Value::X(Value::INT)}) {
		State state(0, x);
		state.push_back(Value::intOf(5));
		EXPECT_TRUE(sameData(evaluate(input, input.top, state).val, evaluate(result, result.top, state).val)) << state;
	}
}

TEST_F(Simplification, MinimizeCancelsDivisionAfterMergingOperands) {
	Expression input = ((b+ident(a))/(a+ident(b)))*(three-two);
	input.minimize(rewriteSimple());
	expectResult(input, sync(one, a+b));
}

TEST_F(Simplification, MinimizeKeepsCanceledArithmeticInputsThroughBothPhases) {
	for (auto [input, expected] : vector<pair<Expression, Expression>>{
			{a*zero, sync(zero, a)}, {a-a, sync(zero, a)}, {a/a, sync(one, a)}}) {
		SCOPED_TRACE(input.to_string());
		Expression result = input.minimized();
		expectResult(result, expected);
		for (Value x : {Value::gnd(Value::INT), Value::U(Value::INT), Value::intOf(-3),
				Value::U(Value::INT), Value::gnd(Value::INT), Value::X(Value::INT)}) {
			State state(0, x);
			EXPECT_TRUE(sameData(evaluate(input, input.top, state).val,
				evaluate(result, result.top, state).val)) << state;
		}
	}
}

TEST_F(Simplification, MinimizePreservesBothProductInputsAcrossDivision) {
	Expression input = (ident(a)*b)/ident(a);
	Expression result = input.minimized();
	expectResult(result, (a*b)/a);
	const vector<Value> phases{Value::gnd(Value::INT), Value::U(Value::INT),
		Value::intOf(3), Value::X(Value::INT)};
	for (Value x : phases) for (Value y : phases) {
		State state(0, x);
		state.push_back(y);
		EXPECT_TRUE(sameData(evaluate(input, input.top, state).val,
			evaluate(result, result.top, state).val)) << state;
	}
}

TEST_F(Simplification, MinimizePreservesUnknownAndSimplifiesKnownWireGates) {
	Expression unknown = Expression::U() & wireAnd(ident(a));
	Expression result = unknown.minimized(rewriteSimple());
	expectResult(result, Expression::U() & a);
	for (Value v : {Value::vdd(), Value::gnd(), Value::U(), Value::X()}) {
		EXPECT_TRUE(sameData(evaluate(result, result.top, State(0, v)).val, Value::U() & v));
	}
	expectResult((Expression::vdd() & a).minimized(rewriteSimple()), isValid(a));
	expectResult((Expression::gnd() | a).minimized(rewriteSimple()), isValid(a));
}

TEST_F(Simplification, MinimizeDoesNotTreatAnUnknownWireAsAsserted) {
	Expression input = ident(Expression::U()) | wireOr(ident(a));
	Expression expected = Expression::U() | a;
	Expression result = input.minimized(rewriteSimple());
	expectResult(result, expected);
	State state(0, Value::gnd());
	EXPECT_TRUE(areSame(evaluate(result, result.top, state).val, Value::U()));
}

TEST_F(Simplification, MinimizePartialMatchPreservesOtherTermsAndMultiplicity) {
	RuleSet collect{(a+a) > (two*a)};
	Expression input = (d+ident(b))+((a+b)+(c+b));
	Expression expected = add({a,b,c,d,two*b});
	input.minimize(collect);
	expectResult(input, expected);
}

TEST_F(Simplification, MinimizeRepeatedBindingRequiresTheSameOrderedSubexpression) {
	RuleSet collect{(a+a) > (two*a)};
	Expression input = ((a-b)+(b-a))+((c-d)+(ident(c)-d));
	Expression expected = add({a-b,b-a,two*(c-d)});
	input.minimize(collect);
	expectResult(input, expected);
}

TEST_F(Simplification, MinimizeConstructorProjectionRequiresExactArityAndLabel) {
	RuleSet fields{member(construct("Pair", {a,b}), "second") > b};
	Expression input = construct("Bundle", {member(construct("Pair", {c,d}), "second"),
		member(construct("Pair", {a,b,c}), "second"), member(construct("Other", {c,d}), "second")});
	Expression expected = construct("Bundle", {d, member(construct("Pair", {a,b,c}), "second"),
		member(construct("Other", {c,d}), "second")});
	input.minimize(fields);
	expectResult(input, expected);
}

TEST_F(Simplification, MinimizeRejectsRepeatedBindingAcrossDifferentParameterBoundaries) {
	RuleSet collect{(a+a) > (two*a)};
	Expression input = (call("f", {b,c}, {a})+call("f", {c}, {a,b}))-(d+ident(d));
	Expression expected = (call("f", {b,c}, {a})+call("f", {c}, {a,b}))-(two*d);
	input.minimize(collect);
	expectResult(input, expected);
}

TEST_F(Simplification, MinimizeSelectsOnlyCallsWithTheRequestedParameterBoundary) {
	RuleSet project{call("pick", {b,c}, {a}) > c};
	Expression input = construct("Pair", {call("pick", {ident(b),c}, {a}), call("pick", {c}, {a,b})});
	Expression expected = construct("Pair", {c, call("pick", {c}, {a,b})});
	input.minimize(project);
	expectResult(input, expected);
}

TEST_F(Simplification, MinimizeMatchesRepeatedBindingsAcrossCommutedSubexpressions) {
	RuleSet collect{(a+a) > (two*a)};
	Expression input = ((b*c)+(c*b))+(a+d);
	Expression expected = add({a,d,mult({two,b,c})});
	input.minimize(collect);
	expectResult(input, expected);
}

TEST_F(Simplification, MinimizeFactorsNonAdjacentTermsWithoutDroppingNeighbors) {
	RuleSet factor{((a*b)+(a*c)) > (a*(b+c))};
	Expression input = ((a*b)+d)+((b*c)+one);
	Expression expected = add({one,d,b*(a+c)});
	input.minimize(factor);
	expectResult(input, expected);
}

TEST_F(Simplification, MinimizeRequiresRepeatedCaptureToAgreeAcrossNestedProducts) {
	RuleSet factor{((a*b)+(a*c)) > (a*(b+c))};
	Expression input = ((b*a)+(d*c))+(three-two);
	Expression expected = add({one,a*b,c*d});
	input.minimize(factor);
	expectResult(input, expected);
}

TEST_F(Simplification, MinimizePreservesSharedProducerOutsideFactoredBranch) {
	RuleSet factor{((a*b)+(a*c)) > (a*(b+c))};
	Expression input = ((b*a)+(a*c))-(ident(a)*b);
	Expression expected = (a*(b+c))-(a*b);
	input.minimize(factor);
	expectResult(input, expected);
}

TEST_F(Simplification, TidySharesCommutedComparisonsOfOrderedChildren) {
	Expression input = ((ident(a)-b)==(b-ident(a))) && ((b-a)==(a-b));
	Expression expected = (b-a)==(a-b);
	expected.push(Operation::BOOLEAN_AND, {expected.top, expected.top});
	for (int pass = 0; pass < 2; ++pass) {
		input.tidy();
		expectResult(input, expected);
		ASSERT_TRUE(input.top.isExpr());
		const Operation *root = input.getExpr(input.top.index);
		ASSERT_NE(root, nullptr);
		ASSERT_EQ(root->operands.size(), 2u);
		EXPECT_TRUE(root->operands[0] == root->operands[1]);
	}
}

TEST_F(Simplification, TidyCountsRepeatedOperandsWhenSharingPermutations) {
	SimpleOperationSet ops;
	Operand x = Operand::varOf(0), y = Operand::varOf(1);
	Operand p = ops.pushExpr(Operation(Operation::SUBTRACT, {x, y}));
	Operand q = ops.pushExpr(Operation(Operation::SUBTRACT, {y, x}));
	vector<Operand> roots = {
		ops.pushExpr(Operation(Operation::ADD, {p, p, q})),
		ops.pushExpr(Operation(Operation::ADD, {q, p, p})),
		ops.pushExpr(Operation(Operation::ADD, {q, p, q}))};
	roots = tidy(ops, roots).map(roots);
	EXPECT_TRUE(roots[0] == roots[1]);
	EXPECT_TRUE(roots[0] != roots[2]);
	EXPECT_EQ(ops.size(), 4u);
}

TEST_F(Simplification, MinimizePreservesValidityOfBooleanTautology) {
	Expression input = (ident(a) || !ident(a)) && (Expression::boolOf(true) && Expression::boolOf(true));
	Expression expected = cast("bool", isValid(a));
	Expression result = input.minimized(rewriteSimple());
	expectResult(result, expected);

	// Resolve the symbolic cast before evaluating it.
	Signature flag(Signature::BOOL, boolId);
	ASSERT_TRUE(checkTypes(expected, {flag}, *this) == flag);
	ASSERT_FALSE(checkTypes(result, {flag}, *this).empty());
	for (Value x : {Value::gnd(Value::BOOL), Value::U(Value::BOOL), Value::boolOf(false), Value::boolOf(true), Value::X(Value::BOOL)}) {
		State state(0, x);
		Value wanted = evaluate(expected, expected.top, state).val;
		EXPECT_TRUE(sameData(evaluate(input, input.top, state).val, wanted)) << state;
		EXPECT_TRUE(sameData(evaluate(result, result.top, state).val, wanted)) << state;
	}
}

TEST_F(Simplification, BooleanRewritesPreserveBothPhases) {
	Expression high = Expression::boolOf(true), low = Expression::boolOf(false);
	Signature flag(Signature::BOOL, boolId);
	for (auto [input, expected] : vector<pair<Expression, Expression>>{
			{a && !a, sync(cast("bool", low), a)},
			{low && a, sync(cast("bool", low), a)},
			{high || a, sync(cast("bool", high), a)},
			{a || !a, cast("bool", isValid(a))}}) {
		SCOPED_TRACE(input.to_string());
		Expression result = input.minimized(rewriteSimple());
		expectResult(result, expected);
		ASSERT_TRUE(checkTypes(input, {flag}, *this) == flag);
		ASSERT_TRUE(checkTypes(result, {flag}, *this) == flag);
		for (Value x : {Value::gnd(Value::BOOL), Value::U(Value::BOOL), Value::boolOf(false),
				Value::U(Value::BOOL), Value::gnd(Value::BOOL), Value::boolOf(true), Value::X(Value::BOOL)}) {
			State state(0, x);
			EXPECT_TRUE(sameData(evaluate(input, input.top, state).val,
				evaluate(result, result.top, state).val)) << state;
		}
	}
}

TEST_F(Simplification, BooleanRewritesWaitForBothInputs) {
	Signature flag(Signature::BOOL, boolId);
	for (Expression input : {isTrue(a && b), isTrue(a || b), (a && b) || a,
			(a || !a) && b, (a || !a) || b, !(a || !a)}) {
		SCOPED_TRACE(input.to_string());
		Expression result = input.minimized(rewriteSimple());
		Signature original = checkTypes(input, {flag, flag}, *this);
		ASSERT_FALSE(original.empty());
		ASSERT_TRUE(checkTypes(result, {flag, flag}, *this) == original);
		vector<Value> values{Value::gnd(Value::BOOL), Value::U(Value::BOOL),
			Value::boolOf(false), Value::boolOf(true), Value::X(Value::BOOL)};
		for (Value x : values) for (Value y : values) {
			State state(0, x);
			state.push_back(y);
			EXPECT_TRUE(sameData(evaluate(input, input.top, state).val,
				evaluate(result, result.top, state).val)) << state;
		}
	}
}

TEST_F(Simplification, MinimizeBooleanAndSyncRulesAcrossAllStates) {
	Expression validB = cast("bool", isValid(b));
	Expression low = Expression::boolOf(false), high = Expression::boolOf(true);
	Signature flag(Signature::BOOL, boolId);
	vector<Value> values{Value::gnd(Value::BOOL), Value::U(Value::BOOL),
		Value::boolOf(false), Value::boolOf(true), Value::X(Value::BOOL)};
	for (auto [input, expected] : vector<pair<Expression, Expression>>{
			{(a && b) || a, a && validB},
			{(a || b) && a, a && validB},
			{(a && b) || (a && !b), a && validB},
			{(a || b) && (a || !b), a && validB},
			{(a && b) || (a && c), a && (b || c)},
			{(a || b) && (a || c), a || (b && c)},
			{booleanXor(a, low), cast("bool", a)},
			{booleanXor(a, high), !a},
			{booleanXor(a, a), sync(cast("bool", low), a)},
			{booleanXor(a, !a), cast("bool", isValid(a))},
			{booleanXor(!a, !b), booleanXor(a, b)},
			{isValid(sync(a, b)), a & b},
			{sync(sync(a, b), c), sync(a, b & c)},
			{sync(a, isValid(b)), sync(a, b)},
			{sync(a, Expression::vdd()), a},
			{sync(a, a), a},
			{sync(sync(a, b), b), sync(a, b)}}) {
		SCOPED_TRACE(input.to_string());
		Expression result = input.minimized();
		expectResult(result, expected);
		Signature original = checkTypes(input, {flag, flag, flag}, *this);
		ASSERT_FALSE(original.empty());
		ASSERT_TRUE(checkTypes(result, {flag, flag, flag}, *this) == original);
		for (Value x : values) for (Value y : values) for (Value z : values) {
			State state(0, x);
			state.push_back(y);
			state.push_back(z);
			EXPECT_TRUE(sameData(evaluate(input, input.top, state).val,
				evaluate(result, result.top, state).val)) << state;
		}
	}
}

TEST_F(Simplification, MinimizeKeepsUnconstrainedRuntimeResults) {
	Signature flag(Signature::BOOL, boolId);
	Expression low = Expression::boolOf(false);
	Expression x = sync(low, a), y = sync(low, b);
	for (Expression input : {x && x, booleanXor(x, low), booleanXor(x, x),
			(x && y) || x, isValid(x)}) {
		SCOPED_TRACE(input.to_string());
		Signature original = checkTypes(input, {flag, flag}, *this);
		ASSERT_TRUE(original.isUnconstrained());
		Expression result = input.minimized();
		Signature after = checkTypes(result, {flag, flag}, *this);
		ASSERT_FALSE(after.empty());
		EXPECT_TRUE(after == original) << result << " changed ID from "
			<< original.id << " to " << after.id;
	}
}

TEST_F(Simplification, MinimizeProtectsOpenDependenciesButSimplifiesIndependentRoots) {
	Signature flag(Signature::BOOL, boolId);
	Expression x = sync(Expression::boolOf(false), a && a);
	Expression graph = booleanXor(x, x);
	vector<Operand> roots = {graph.top, graph.append(sync(b, b))};
	auto before = checkTypes(graph, roots, {flag, flag}, *this);
	ASSERT_TRUE(before[0].isUnconstrained());
	ASSERT_TRUE(before[1] == flag);

	roots = minimize(graph, roots).map(roots);
	EXPECT_TRUE(roots[1] == b.top);
	auto after = checkTypes(graph, roots, {flag, flag}, *this);
	EXPECT_TRUE(after == before);
	for (Value value : {Value::boolOf(true), Value::boolOf(false), Value::gnd(Value::BOOL),
			Value::U(Value::BOOL), Value::X(Value::BOOL)}) {
		State state(0, value);
		EXPECT_TRUE(sameData(evaluate(graph, roots[0], state).val,
			evaluate(x, x.top, state).val)) << state;
	}
}

TEST_F(Simplification, MinimizeProtectsSharedInputRegardlessOfRootOrder) {
	Signature flag(Signature::BOOL, boolId);
	for (bool first : {false, true}) {
		Expression graph = sync(Expression::boolOf(false), sync(a, a));
		Operand shared = graph.getExpr(graph.top.index)->operands[1];
		vector<Operand> roots = {graph.top, shared};
		if (first) swap(roots[0], roots[1]);
		auto before = checkTypes(graph, roots, {flag}, *this);
		ASSERT_TRUE(before[first].isUnconstrained());
		ASSERT_TRUE(before[!first] == flag);
		roots = minimize(graph, roots).map(roots);
		ASSERT_TRUE(roots[!first].isExpr());
		EXPECT_EQ(graph.getExpr(roots[!first].index)->func, Operation::SYNC);
		EXPECT_TRUE(checkTypes(graph, roots, {flag}, *this) == before);
	}
}

TEST_F(Simplification, MinimizeSearchesOperationsAddedByCallback) {
	Signature flag(Signature::BOOL, boolId);
	Expression graph = sync(Expression::boolOf(false), a);
	ASSERT_TRUE(checkTypes(graph, {flag}, *this).isUnconstrained());
	Expression added = sync(b, b);
	ASSERT_TRUE(checkTypes(added, {flag, flag}, *this) == flag);
	vector<Operand> roots = {graph.top, b.top};
	int calls = 0;
	auto appendOnce = [&](OperationSet ops, vector<Operand> current) {
		Mapping<Operand> changes;
		if (++calls == 1) {
			auto indices = ops.appendExpr(added);
			changes.set(current[1], Operand::exprOf(indices.map(added.top.index)));
		}
		return changes;
	};
	roots = minimize(graph, roots, {}, appendOnce).map(roots);
	EXPECT_EQ(calls, 2);
	EXPECT_TRUE(roots[1] == b.top);
	EXPECT_TRUE(roots[0].signature(graph).isUnconstrained());
}

TEST_F(Simplification, SyncIdentitiesOnlyForwardValidatedReads) {
	Signature flag(Signature::BOOL, boolId);
	for (Expression input : {sync(a, a), sync(a, Expression::vdd())}) {
		ASSERT_TRUE(checkTypes(input, {flag}, *this) == flag);
		EXPECT_FALSE(checkWritable(input, input.top));
		flag_errors(-1);
		EXPECT_TRUE(is_clean());

		Expression result = input.minimized();
		expectResult(result, a);
		ASSERT_TRUE(checkTypes(result, {flag}, *this) == flag);
	}
}

TEST_F(Simplification, MinimizeWireComplementsKeepsUnknownAndUnstableStates) {
	Signature wire(Signature::WIRE, wireId);
	for (auto [input, expected] : vector<pair<Expression, Expression>>{
			{a & ~a, a ^ a}, {a | ~a, ~(a ^ a)}}) {
		Expression result = input.minimized();
		expectResult(result, expected);
		ASSERT_TRUE(checkTypes(input, {wire}, *this) == wire);
		ASSERT_TRUE(checkTypes(result, {wire}, *this) == wire);
		for (Value x : {Value::vdd(), Value::gnd(), Value::U(), Value::X()}) {
			State state(0, x);
			EXPECT_TRUE(sameData(evaluate(input, input.top, state).val,
				evaluate(result, result.top, state).val)) << state;
		}
	}
}

TEST_F(Simplification, MinimizeArithmeticIdentitiesOnValueUses) {
	for (Expression input : {one*a, a*one, zero+a, a+zero}) {
		SCOPED_TRACE(input.to_string());
		expectResult(input.minimized(), a);
	}
}

}
