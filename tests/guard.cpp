#include <gtest/gtest.h>

#include <arithmetic/expression.h>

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

TEST_F(Guard, SelectedConditionalBranch) {
	Expression guard(Operation::TERNARY, vector<Expression>{a,b,c});
	Value yes = Value::boolOf(true), no = Value::boolOf(false);
	check(guard, {Value::U(Value::BOOL),U,U}, {yes,V,V}, {yes,V,U});
	check(guard, {Value::U(Value::BOOL),U,U}, {no,V,V}, {no,U,V});
}
