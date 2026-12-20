#include <gtest/gtest.h>

#include <arithmetic/expression.h>
#include <arithmetic/evaluate.h>

using namespace arithmetic;

class Guard : public testing::Test {
protected:
	Expression a = Expression::varOf(0), b = Expression::varOf(1), c = Expression::varOf(2);
	Value U = Value::U(), V = Value::vdd(), N = Value::gnd(), X = Value::X();

	void check(Expression guard, vector<Value> local, vector<Value> assigned,
			vector<Value> observed, int status=1) {
		SCOPED_TRACE(testing::PrintToString(guard));
		State encoding, global, action, expected;
		encoding.values = local;
		global.values = assigned;
		action.extendU(local.size());
		expected.values = observed;
		EXPECT_EQ(passesGuard(encoding, global, guard, nullptr), status);
		EXPECT_EQ(passesGuard(encoding, global, guard, &action), status);
		EXPECT_EQ(action, expected);
		EXPECT_EQ(encoding & action, encoding & expected);
		EXPECT_EQ(global & action, global);
	}
};

TEST_F(Guard, BareRoot) {
	check(a, {U,U}, {V,V}, {V,U});
	check(a, {V}, {V}, {V});
	check(a, {N}, {N}, {U}, -1);
	check(a, {U}, {X}, {U}, 0);
	check(a, {X}, {V}, {U}, 0);
	check(Expression::vdd(), {U}, {V}, {U});
}

TEST_F(Guard, AllPassingAlternatives) {
	check(a | b, {U,U}, {V,V}, {V,V});
	check(a | ~a, {U}, {V}, {V});
	check(a | ~a, {U}, {N}, {N});
	check(~(a ^ a), {U}, {V}, {V});
	check(a | b, {V,X}, {V,V}, {V,U});
	check(a | (a & b), {V,U}, {V,N}, {V,U});
}

TEST_F(Guard, NegativePhase) {
	check(~(a & b), {U,U}, {V,N}, {U,N});
	check(~(a & b), {U,U}, {N,N}, {N,N});
	check(~(a | b), {U,U}, {N,N}, {N,N});
	check(~(a & ~b), {U,U}, {N,N}, {N,U});
}

TEST_F(Guard, DistributedAndSharedBranches) {
	check(a & (b | c), {V,U,V}, {V,N,V}, {V,U,V});
	check((a & b) | (a & c), {V,U,V}, {V,N,V}, {V,U,V});

	Expression guard = ~a;
	Operand shared = guard.top;
	Operand branch = guard.pushExpr(Operation(Operation::WIRE_AND, {shared, b.top}));
	guard.top = guard.pushExpr(Operation(Operation::WIRE_OR, {branch, shared}));
	check(guard, {U,U}, {N,N}, {N,U});
	check(guard, {U,U}, {N,V}, {N,V});
}

TEST_F(Guard, SharedUnknownMasksOnlyThroughPassingInputs) {
	for (Expression guard : {a | (a & b), isValid(a)}) {
		check(guard, {U,X}, {V,X}, {V,U});
		check(guard, {U,X}, {N,X}, {U,U}, 0);
		check(~guard, {U,X}, {N,X}, {N,U});
	}
	for (Expression guard : {a & (b | c), (a & b) | (a & c)}) {
		check(guard, {U,V,X}, {V,V,X}, {V,V,U});
		check(guard, {U,V,X}, {N,V,X}, {U,U,U}, 0);
		check(~guard, {U,V,X}, {N,V,X}, {N,U,U});
	}
	// Distinct ends can resolve independently. A real X cannot supply
	// the controlling input even when its global slot is asserted.
	check(a | (b & c), {U,U,X}, {V,N,X}, {V,U,U});
	check(a | (b & c), {U,U,X}, {N,V,X}, {U,U,U}, 0);
	check(a | b, {X,U}, {V,N}, {U,U}, 0);
	check(~(a & b), {X,U}, {N,V}, {U,U}, 0);
}

TEST_F(Guard, SelectedConditionalBranch) {
	Expression guard(Operation::TERNARY, vector<Expression>{a,b,c});
	Value yes = Value::boolOf(true), no = Value::boolOf(false);
	check(guard, {Value::U(Value::BOOL),U,U}, {yes,V,V}, {yes,V,U});
	check(guard, {Value::U(Value::BOOL),U,U}, {no,V,V}, {no,U,V});
}

TEST_F(Guard, EvaluateSynchronizedSource) {
	Expression source = sync(a, b | c);
	State local, global, observations, expected;
	local.values = {Value::U(Value::INT), U, U};
	global.values = {Value::intOf(42), V, N};
	observations.extendU(3);
	expected.values = {Value::intOf(42), V, U};

	EXPECT_TRUE(evaluate(source, source.top, local).val.isUnknown());
	ValRef result = evaluate(source, source.top, local, global, &observations);
	EXPECT_TRUE(sameData(result.val, Value::intOf(42)));
	EXPECT_TRUE(result.ref.isUndef());
	EXPECT_EQ(observations, expected);
	EXPECT_TRUE(local.values[0].isUnknown());
	EXPECT_TRUE(sameData(evaluate(source, source.top, local & observations).val, result.val));
	EXPECT_EQ(global & observations, global);
}

TEST_F(Guard, InvalidSourceAddsNoObservations) {
	Expression source = sync(a, b);
	State local, global, observations;
	global.values = {Value::intOf(42), V};
	observations.values = {U, U, V};
	State before = observations;
	for (Value gate : {N, U, X}) {
		local.values = {Value::U(Value::INT), gate};
		global.values[1] = gate;
		ValRef result = evaluate(source, source.top, local, global, &observations);
		EXPECT_EQ(result.val.state, gate.state);
		EXPECT_EQ(observations, before);
	}
}

TEST_F(Guard, EvaluateBareData) {
	State local(0, Value::U(Value::INT)), global(0, Value::intOf(7)), observations(0, U);
	ValRef result = evaluate(a, a.top, local, global, &observations);
	EXPECT_EQ(result.ref.uid, 0u);
	EXPECT_TRUE(sameData(result.val, Value::intOf(7)));
	EXPECT_EQ(observations, global);

	local.values[0] = Value::intOf(3);
	EXPECT_TRUE(evaluate(a, a.top, local, global, nullptr).val.isUnstable());
}

// G04
TEST_F(Guard, SyncValidityObservesOnlyTheControllingInput) {
	for (Expression guard : {~(a & b), ~isValid(sync(a, b))}) {
		check(guard, {X,U}, {X,N}, {U,N});
		check(guard, {V,U}, {V,N}, {U,N});
		check(guard, {U,U}, {V,N}, {U,N});
	}
}

// G05. Rows are local, columns global, both in N, V, U, X order.
TEST_F(Guard, WireReadinessUsesBothSnapshots) {
	const Value levels[] = {N, V, U, X};
	const int high[4][4] = {
		{-1, 0, 0, 0},
		{ 0, 1, 1, 0},
		{ 0, 1, 1, 0},
		{ 0, 0, 0, 0},
	};
	const int low[4][4] = {
		{1,  0, 1, 0},
		{0, -1, 0, 0},
		{1,  0, 1, 0},
		{0,  0, 0, 0},
	};
	for (Expression wire : {a, isValid(a)}) {
		for (int i = 0; i < 4; ++i) {
			State local(0, levels[i]);
			for (int j = 0; j < 4; ++j) {
				State global(0, levels[j]);
				for (bool asserted : {true, false}) {
					Expression guard = asserted ? wire : ~wire;
					SCOPED_TRACE(testing::Message() << guard << " local " << local << " global " << global);
					int status = asserted ? high[i][j] : low[i][j];
					Value required = asserted ? V : N;
					State observations(0, U);
					EXPECT_EQ(passesGuard(local, global, guard, nullptr), status);
					EXPECT_EQ(passesGuard(local, global, guard, &observations), status);
					EXPECT_EQ(observations, State(0, status == 1 ? required : U));
				}
			}
		}
	}
}

TEST_F(Guard, ConflictingPassingAlternativesLeaveUnknownEvidence) {
	check(a | ~a, {U}, {U}, {U});
}
