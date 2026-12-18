#include <gtest/gtest.h>

#include <arithmetic/algorithm.h>
#include <arithmetic/expression.h>
#include <arithmetic/rewrite.h>
#include <common/mapping.h>
#include <common/text.h>

using namespace arithmetic;
using namespace std;

void verifyRule(const RuleSet &rules, int idx) {
	Rule rule = rules.rules[idx];
	cout << "evaluating rule " << to_string(rules.sub, rule.left, false) << "->" << to_string(rules.sub, rule.right, false) << endl;
	State s;
	for (ConstDownIterator i(rules.sub, {rule.left, rule.right}); not i.done(); ++i) {
		auto j = i.get();
		for (auto k = j.operands.begin(); k != j.operands.end(); k++) {
			if (k->isVar() and (k->index >= s.values.size() or s.values[k->index].isUndef())) {
				s.set(k->index, Value::intOf(rand()%100+1), true);
			}
		}
	}

	cout << "on state " << s << endl;
	try {
		Value left = evaluate(rules.sub, rule.left, s).val;
		Value right = evaluate(rules.sub, rule.right, s).val;

		EXPECT_TRUE(areSame(left, right)) << "rule " << idx << ": " << left.typeName() << ":" << left << " != " << right.typeName() << ":" << right << endl << subExpr(rules.sub, rule.left) << "vs" << endl << subExpr(rules.sub, rule.right);
	} catch (const std::exception& e) {
		FAIL() << e.what() << " rule " << idx << ": " << subExpr(rules.sub, rule.left) << "vs" << endl << subExpr(rules.sub, rule.right);
	}
	cout << endl;
}

void verifyRewrite(const RuleSet &rules) {
	for (int i = 0; i < (int)rules.rules.size(); i++) {
		verifyRule(rules, i);
	}
}	

TEST(Rewrite, OrderingAndGroupingFlagsAreIndependent) {
	Operator ordered("", "", "", "", Operator::ASSOCIATIVE);
	EXPECT_TRUE(ordered.associative);
	EXPECT_FALSE(ordered.commutative);
	Operator symmetric("", "", "", "", Operator::COMMUTATIVE);
	EXPECT_TRUE(symmetric.commutative);
	EXPECT_FALSE(symmetric.associative);

	Operation::loadOperators();
	for (auto func : {Operation::SUBTRACT, Operation::EQUAL, Operation::NOT_EQUAL}) {
		Operation op(func, vector<Operand>{});
		EXPECT_FALSE(op.isCommutative());
		EXPECT_FALSE(op.isAssociative());
	}
}

TEST(Rewrite, FlattenAndSortAssociativeCommutativeOperators) {
	Expression x = Expression::varOf(0);
	Expression y = Expression::varOf(1);
	Expression z = Expression::varOf(2);
	for (auto func : {Operation::ADD, Operation::MULTIPLY,
			Operation::WIRE_AND, Operation::WIRE_OR, Operation::WIRE_XOR,
			Operation::BOOLEAN_AND, Operation::BOOLEAN_OR, Operation::BOOLEAN_XOR}) {
		SCOPED_TRACE(func);
		Expression inner(func, vector<Expression>{z, x});
		Expression expr(func, vector<Expression>{y, inner});
		expr.tidy();
		ASSERT_TRUE(expr.top.isExpr());
		const Operation &op = *expr.getExpr(expr.top.index);
		EXPECT_TRUE(op.isAssociative());
		EXPECT_TRUE(op.isCommutative());
		ASSERT_EQ(op.operands.size(), 3u);
		for (size_t i = 0; i < 3; ++i) {
			EXPECT_TRUE(op.operands[i] == Operand::varOf(i));
		}
	}
}

TEST(Rewrite, RuleCleanupKeepsSingleInputPatterns) {
	Expression expr(Operation::ADD, vector<Operand>{Operand::varOf(0)});
	auto mapping = arithmetic::tidy(expr.sub, {expr.top}, TypeSet(), true);
	expr.top = mapping.map(expr.top);
	ASSERT_TRUE(expr.top.isExpr());
	EXPECT_EQ(expr.getExpr(expr.top.index)->func, Operation::ADD);
	expr.tidy();
	EXPECT_TRUE(expr.top == Operand::varOf(0));
}

TEST(Rewrite, Basic) {
	verifyRewrite(rewriteSimple());
}

TEST(Rewrite, Human) {
	verifyRewrite(rewriteHuman());
}

TEST(Rewrite, Undirected) {
	verifyRewrite(rewriteUndirected());
}

TEST(Rewrite, Commutative) {
	Expression a = Expression::varOf(0);
	Expression b = Expression::varOf(1);
	Expression c = Expression::varOf(2);
	Expression d = Expression::varOf(3);

	auto rules = RuleSet({
		(a & wireOr(b)) > (wireOr(a&b)),
	});

	Expression dut = (a | b) & (c | d);
	//Expression exp = ((a & c) | (a & d) | (b & c) | (b & d));
	//exp.minimize();
	cout << dut << endl;
	dut.minimize(rules);
	cout << dut << endl;
	//dut.minimize();
	//EXPECT_TRUE(areSame(dut, exp)) << dut << " != " << exp << endl;
}

TEST(Rewrite, Unbundle) {
	Expression a = Expression::varOf(0);
	Expression b = Expression::varOf(1);
	Expression c = Expression::varOf(2);
	Expression d = Expression::varOf(3);

	auto rules = RuleSet({
		member(construct("Bundle", {a, b}), "valid") > a,
		member(construct("Bundle", {a, b}), "data") > b,
	});

	Expression dut = member(construct("Bundle", {a, b}), "valid");
	cout << dut << endl;
	dut.minimize(rules);
	cout << dut << endl;
	EXPECT_TRUE(areSame(dut, a)) << dut << " != " << a << endl;

	dut = member(construct("Bundle", {a, b}), "data");
	cout << dut << endl;
	dut.minimize(rules);
	cout << dut << endl;
	EXPECT_TRUE(areSame(dut, b)) << dut << " != " << b << endl;
}



