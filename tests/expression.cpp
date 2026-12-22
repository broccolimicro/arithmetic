#include <gtest/gtest.h>

#include <arithmetic/algorithm.h>
#include <arithmetic/expression.h>
#include <common/mapping.h>
#include <common/message.h>
#include <common/text.h>

using namespace arithmetic;
using namespace std;

TEST(Expression, UnresolvedCallsAreNotConstant) {
	Expression literal = Expression::intOf(8);
	Expression variable = Expression::varOf(0);
	Expression receiver = Expression::structOf("Point", {1, 2});
	Expression fixed(Value::typeOf("fixed"));

	EXPECT_FALSE(call("foo", {literal}).isConstant());
	EXPECT_FALSE(call("foo", {variable}).isConstant());
	EXPECT_FALSE(call("foo", {call("bar", {literal})}).isConstant());
	EXPECT_FALSE(call("foo", {call("bar", {variable})}).isConstant());
	EXPECT_FALSE(call(member(receiver, "foo"), {literal}).isConstant());
	EXPECT_FALSE(call(member(variable, "foo"), {literal}).isConstant());
	EXPECT_FALSE(call(member(receiver, "foo"), {variable}).isConstant());
	EXPECT_FALSE(invoke(fixed, {call("foo", {literal})}).isConstant());
	EXPECT_FALSE(invoke(fixed, {call("foo", {variable})}).isConstant());
}

TEST(Expression, CallParameterBoundary) {
	Expression one = Expression::intOf(1);
	Expression two = Expression::intOf(2);
	Expression plain = call("f", {one, two});
	Expression specialized = call("f", {two}, {one});
	Expression noArgs = call("f", {}, {one, two});
	EXPECT_EQ(plain.to_string(), "(f(1,2))");
	EXPECT_EQ(specialized.to_string(), "(f<1>(2))");
	EXPECT_EQ(noArgs.to_string(), "(f<1,2>())");
	EXPECT_NE(specialized.to_string(true).find("f<i:1>(i:2)"), string::npos);
	EXPECT_FALSE(areSame(plain, specialized));
	EXPECT_FALSE(areSame(specialized, noArgs));

	Expression combined = call("g", {plain, specialized, noArgs, specialized});
	combined.tidy();
	ASSERT_EQ(combined.size(), 4u);
	const auto &args = combined.getExpr(combined.top.index)->operands;
	ASSERT_EQ(args.size(), 5u);
	EXPECT_EQ(args[2], args[4]);
	for (size_t i = 0; i < 3; i++) {
		ASSERT_TRUE(args[i+1].isExpr());
		EXPECT_EQ(combined.getExpr(args[i+1].index)->numParams, i);
	}

	Expression empty = call("f", {});
	empty.tidy();
	EXPECT_EQ(empty.to_string(), "(f())");
}

TEST(Expression, MemberCallTemplateSubstitution) {
	Expression width = Expression::varOf(0);
	Expression receiver = Expression::intOf(3);
	Expression arg = Expression::intOf(4);
	Expression expr = call(member(receiver, "send"), {arg}, {width});
	ASSERT_EQ(expr.getExpr(expr.top.index)->numParams, 1u);
	EXPECT_FALSE(expr.isConstant());
	Expression copy = expr;
	copy.substitute({0}, {Expression::intOf(8)});
	copy.tidy();
	EXPECT_FALSE(copy.isConstant());
	EXPECT_EQ(copy.to_string(), "((3.send)<8>(4))");
	EXPECT_FALSE(expr.isConstant());
	EXPECT_EQ(call(member(receiver, "send"), {arg}).to_string(), "((3.send)(4))");
}

TEST(Expression, CallParameterRewriteMatching) {
	Expression x = Expression::varOf(0);
	Expression one = Expression::intOf(1);
	Expression plain = call("f", {one, x});
	Expression specialized = call("f", {x}, {one});
	RuleSet rules({specialized > x});
	EXPECT_TRUE(arithmetic::search(plain, {plain.top}, rules).empty());
	EXPECT_FALSE(arithmetic::search(specialized, {specialized.top}, rules).empty());
}

TEST(Expression, ArraySliceReadAndWrite) {
	Value array = Value::arrOf({10, 20, 30, 40});
	Expression slice(Operation::INDEX, vector<Operand>{Operand::varOf(0), Operand::intOf(1), Operand::intOf(3)});
	State values(0, array);
	ValRef selected = evaluate(slice, slice.top, values);
	ASSERT_FALSE(selected.ref.isUndef());
	EXPECT_TRUE(areSame(selected.val, Value::arrOf({20, 30, 40})));
	EXPECT_TRUE(areSame(values.get(selected.ref), selected.val));
	values.set(selected.ref, Value::arrOf({21, 31, 41}));
	EXPECT_TRUE(areSame(values.get(0), Value::arrOf({10, 21, 31, 41})));

	Value constant = Operation::evaluateConstExpr(Operation::INDEX, {array, 1, 3});
	EXPECT_TRUE(areSame(constant, selected.val));
	EXPECT_FALSE(selected.ref.slice.index(3));
}

TEST(Expression, NestedAndEmptySliceReferences) {
	Value array = Value::arrOf({10, 20, 30, 40});
	State values(0, array);
	Expression a = Expression::varOf(0);
	Expression view = a(Operand::intOf(1), Operand::intOf(3));
	Expression sub = view(Operand::intOf(1), Operand::intOf(1));
	ValRef selected = evaluate(sub, sub.top, values);
	EXPECT_EQ(selected.ref.slice.to_string(), "[2:1]");
	EXPECT_TRUE(areSame(selected.val, Value::arrOf({30})));
	values.set(selected.ref, Value::arrOf({35}));
	EXPECT_TRUE(areSame(values.get(0), Value::arrOf({10, 20, 35, 40})));

	Expression element = sub(Operand::intOf(0));
	ValRef item = evaluate(element, element.top, values);
	ASSERT_FALSE(item.ref.isUndef());
	EXPECT_TRUE(areSame(values.get(item.ref), Value::intOf(35)));

	Expression empty = view(Operand::intOf(3), Operand::intOf(0));
	selected = evaluate(empty, empty.top, values);
	ASSERT_FALSE(selected.ref.isUndef());
	EXPECT_TRUE(areSame(values.get(selected.ref), Value::arrOf({})));
	EXPECT_TRUE(areSame(index(array, 4, 0), Value::arrOf({})));
	values.set(selected.ref, Value::arrOf({}));
	EXPECT_TRUE(areSame(values.get(0), Value::arrOf({10, 20, 35, 40})));
	EXPECT_TRUE(index(array, 5, 0).isUnstable());
	EXPECT_TRUE(index(array, 1, Value::intOf(std::numeric_limits<int64_t>::max())).isUnstable());
}

TEST(Expression, IntegerSlicesUseStartAndLength) {
	State values(0, Value::intOf(-1));
	Reference slice(0);
	ASSERT_TRUE(slice.slice.slice(16, 48));
	EXPECT_TRUE(areSame(values.get(slice), Value::intOf(0xffffffffffff)));
	values.set(slice, Value::intOf(0));
	EXPECT_TRUE(areSame(values.get(0), Value::intOf(0xffff)));

	EXPECT_TRUE(areSame(index(Value::intOf(-1), 16, 48), Value::intOf(0xffffffffffff)));
	EXPECT_TRUE(areSame(index(Value::intOf(-1), 64, 0), Value::intOf(0)));
	EXPECT_TRUE(index(Value::intOf(-1), 63, 2).isUnstable());
	Reference bit(0);
	ASSERT_TRUE(bit.slice.index(63));
	values.set(bit, Value::intOf(1));
	EXPECT_TRUE(areSame(values.get(bit), Value::intOf(1)));
	EXPECT_TRUE(areSame(index(Value::intOf(-1), 0, 64), Value::intOf(-1)));
	EXPECT_TRUE(index(Value::intOf(1), 64).isUnstable());
}

TEST(Expression, MemberSelectionPreservesNestedReferences) {
	Value bundle = Value::structOf("Bundle", {Value::arrOf({11, 22}), Value::intOf(33)}, 0);
	State values(0, bundle);
	Value label = Value::labelOf("field", 0);
	Expression field(Operation::MEMBER, vector<Operand>{Operand::varOf(0), label});
	field.push(Operation::INDEX, {field.top, Operand::intOf(1)});
	ValRef selected = evaluate(field, field.top, values);
	ASSERT_FALSE(selected.ref.isUndef());
	EXPECT_TRUE(areSame(selected.val, Value::intOf(22)));
	EXPECT_TRUE(areSame(values.get(selected.ref), selected.val));
	values.set(selected.ref, Value::intOf(44));
	EXPECT_TRUE(areSame(values.get(0), Value::structOf("Bundle", {Value::arrOf({11, 44}), Value::intOf(33)}, 0)));
	Value constant = Operation::evaluateConstExpr(Operation::MEMBER, {bundle, label});
	EXPECT_TRUE(areSame(constant, Value::arrOf({11, 22})));
}

TEST(Expression, PopMemberUpdatesRootOnlyOnSuccess) {
	Expression field = member(Expression::varOf(2), "field");
	field.push(Operation::IDENTITY, {field.top});
	Expression name = field.popMember();
	ASSERT_TRUE(name.top.isConst());
	EXPECT_EQ(name.top.cnst.sval, "field");
	EXPECT_TRUE(field.top == Operand::varOf(2));

	Expression identity(Operation::IDENTITY, vector<Operand>{Operand::varOf(2)});
	Operand root = identity.top;
	EXPECT_TRUE(identity.popMember().isUndef());
	EXPECT_TRUE(identity.top == root);
	EXPECT_NE(identity.getExpr(root.index), nullptr);

	Expression malformed(Operation::MEMBER, vector<Operand>{Operand::varOf(2)});
	root = malformed.top;
	EXPECT_TRUE(malformed.popMember().isUndef());
	EXPECT_TRUE(malformed.top == root);
	EXPECT_NE(malformed.getExpr(root.index), nullptr);
}

TEST(Expression, MissingCallTargetReportsInternalFailure) {
	EXPECT_TRUE(Operation::evaluate(Operation::CALL, {}).val.isUndef());
	EXPECT_FALSE(is_clean());
	flag_internal(-1);
	ASSERT_TRUE(is_clean());
}

TEST(Expression, MissingStructureTargetReportsInternalFailure) {
	EXPECT_TRUE(Operation::evaluateConstExpr(Operation::STRUCT, {}).isUndef());
	EXPECT_FALSE(is_clean());
	flag_internal(-1);
	ASSERT_TRUE(is_clean());
}

TEST(Expression, EmptyOperatorsReturnUnstable) {
	EXPECT_TRUE(Operation::evaluate(Operation::ADD, {}).val.isUnstable());
	EXPECT_TRUE(Operation::evaluateConstExpr(Operation::TERNARY, {}).isUnstable());
	Expression emptyArray = arithmetic::array(Expression(Value::typeOf("fixed", 42)), {});
	EXPECT_EQ(lvalueBase(emptyArray, emptyArray.top), std::numeric_limits<size_t>::max());
}

TEST(Expression, OperatorsValidateOperandCounts) {
	for (auto func : {Operation::NEGATIVE, Operation::EQUAL, Operation::SHIFT_LEFT,
		Operation::INTDIV, Operation::INTMOD}) {
		SCOPED_TRACE(func);
		EXPECT_TRUE(Operation::evaluate(func, {Value(8), Value(2), Value(1)}).val.isUnstable());
		EXPECT_TRUE(Operation::evaluateConstExpr(func, {8, 2, 1}).isUnstable());
	}
	EXPECT_TRUE(Operation::evaluate(Operation::NEGATIVE, {Value(8), Value(2)}).val.isUnstable());
	EXPECT_TRUE(Operation::evaluateConstExpr(Operation::NEGATIVE, {8, 2}).isUnstable());
	for (auto func : {Operation::TERNARY, Operation::INDEX}) {
		SCOPED_TRACE(func);
		EXPECT_TRUE(Operation::evaluate(func, {Value(1), Value(2), Value(3), Value(4)}).val.isUnstable());
		EXPECT_TRUE(Operation::evaluateConstExpr(func, {1, 2, 3, 4}).isUnstable());
	}
	EXPECT_TRUE(areSame(Operation::evaluate(Operation::INTDIV, {Value(8)}).val, Value(8)));
	EXPECT_TRUE(areSame(Operation::evaluateConstExpr(Operation::ADD, {1, 2, 3}), Value(6)));
	EXPECT_TRUE(areSame(Operation::evaluateConstExpr(Operation::TERNARY, {true, 2}), Value(2)));
}

TEST(ValueLattice, SignalFactoriesPreserveKindAndInitializePayload) {
	auto check = [](const Value &value, Value::ValType type, Value::StateType state) {
		ASSERT_EQ(value.type, type);
		EXPECT_EQ(value.state, state);
		if (type == Value::BOOL) {
			EXPECT_FALSE(value.bval);
		} else if (type == Value::INT) {
			EXPECT_EQ(value.ival, 0);
		} else if (type == Value::REAL) {
			EXPECT_EQ(value.rval, 0.0);
		} else if (type == Value::ARRAY or type == Value::STRUCT) {
			EXPECT_TRUE(value.arr.empty());
		}
	};

	check(Value::X(), Value::WIRE, Value::UNSTABLE);
	check(Value::U(), Value::WIRE, Value::UNKNOWN);
	check(Value::gnd(), Value::WIRE, Value::NEUTRAL);
	for (auto type : {Value::BOOL, Value::INT, Value::REAL, Value::ARRAY, Value::STRUCT}) {
		check(Value::X(type), type, Value::UNSTABLE);
		check(Value::U(type), type, Value::UNKNOWN);
		check(Value::gnd(type), type, Value::NEUTRAL);
	}
}

TEST(ValueLattice, WireConstraintsMatchMembershipBits) {
	// Bit 0 admits neutral, bit 1 admits asserted.
	const Value wires[] = {Value::X(), Value::gnd(), Value::vdd(), Value::U()};
	for (int a = 0; a < 4; ++a) {
		for (int b = 0; b < 4; ++b) {
			SCOPED_TRACE(a);
			SCOPED_TRACE(b);
			EXPECT_TRUE(areSame(unionOf(wires[a], wires[b]), wires[a | b]));
			EXPECT_TRUE(areSame(intersect(wires[a], wires[b]), wires[a & b]));
			EXPECT_EQ(wires[a].isSubsetOf(wires[b]), (a & b) == a);
		}
	}
}

TEST(ValueLattice, ScalarStatesDistinguishNeutralAndUnknownFromZero) {
	// Rows and columns are X, neutral, first payload, second payload, U.
	const int expected[5][5] = {
		{0, 1, 2, 3, 4},
		{1, 1, 4, 4, 4},
		{2, 4, 2, 4, 4},
		{3, 4, 4, 3, 4},
		{4, 4, 4, 4, 4},
	};
	for (const vector<Value> &payloads : {vector<Value>{false, true}, vector<Value>{0, 1},
			vector<Value>{0.0, 1.0}, vector<Value>{string(""), string("a")}}) {
		Value::ValType type = payloads[0].type;
		const Value states[] = {Value::X(type), Value::gnd(type), payloads[0], payloads[1], Value::U(type)};
		for (int a = 0; a < 5; ++a) {
			for (int b = 0; b < 5; ++b) {
				SCOPED_TRACE(type);
				SCOPED_TRACE(a);
				SCOPED_TRACE(b);
				EXPECT_EQ(states[a].isSubsetOf(states[b]), a == 0 or a == b or b == 4);
				Value joined = unionOf(states[a], states[b]);
				EXPECT_EQ(joined.type, type);
				EXPECT_TRUE(sameData(joined, states[expected[a][b]]));
			}
		}
	}
}

TEST(Expression, ArrayUnionUsesElementUnions) {
	Value merged = unionOf(Value::arrOf({Value::X(Value::INT), 2}), Value::arrOf({1, 3}));
	ASSERT_EQ(merged.arr.size(), 2u);
	EXPECT_TRUE(areSame(merged.arr[0], Value::intOf(1)));
	EXPECT_TRUE(merged.arr[1].isUnknown());
}

TEST(Expression, ScalarConversionAndNonvalidOperands) {
	EXPECT_TRUE(areSame(cast("int", Value::boolOf(true)), Value::intOf(1)));
	EXPECT_TRUE(areSame(cast("int", Value::boolOf(false)), Value::intOf(0)));
	EXPECT_TRUE((!Value::U(Value::BOOL)).isUnknown());
	EXPECT_TRUE((!Value::X(Value::BOOL)).isUnstable());
	EXPECT_TRUE((!Value::gnd(Value::BOOL)).isNeutral());
	EXPECT_TRUE((-Value::gnd(Value::INT)).isNeutral());
	EXPECT_TRUE(inv(Value::X(Value::REAL)).isUnstable());
	EXPECT_TRUE((Value::intOf(1) << Value::intOf(64)).isUnstable());
	EXPECT_TRUE((Value::intOf(1) >> Value::intOf(-1)).isUnstable());
}

TEST(Expression, ArithmeticErrorsReportDiagnostics) {
	ASSERT_TRUE(is_clean());
	auto expectError = [](Value result, Value::ValType type = Value::INT) {
		bool reported = not is_clean();
		if (reported) {
			flag_errors(-1);
		}
		EXPECT_TRUE(reported);
		EXPECT_EQ(result.type, type);
		EXPECT_TRUE(result.isUnstable());
	};
	Value minimum = Value::intOf(std::numeric_limits<int64_t>::min());
	Value maximum = Value::intOf(std::numeric_limits<int64_t>::max());
	expectError(-minimum);
	expectError(minimum + Value::intOf(-1));
	expectError(Operation::evaluateConstExpr(Operation::ADD, {maximum, 1}));
	expectError(minimum - Value::intOf(1));
	expectError(maximum - Value::intOf(-1));
	expectError(minimum * Value::intOf(-1));
	expectError(Value::intOf(-1) * minimum);
	expectError(maximum * Value::intOf(2));
	expectError(Value::intOf(2) * minimum);
	expectError(minimum / Value::intOf(-1));
	expectError(Value::intOf(1) / Value::intOf(0));
	expectError(Value::realOf(1) / Value::realOf(0), Value::REAL);
	expectError(Value::intOf(1) % Value::intOf(0));
	EXPECT_TRUE(areSame(minimum * Value::intOf(1), minimum));
	EXPECT_TRUE(areSame(minimum * Value::intOf(0), Value::intOf(0)));
	EXPECT_TRUE(areSame(Value::intOf(-2) * Value::intOf(-3), Value::intOf(6)));
	EXPECT_TRUE(areSame(minimum % Value::intOf(-1), Value::intOf(0)));
	EXPECT_TRUE(is_clean());
}

TEST(Expression, OperandWireOr) {
	Expression x = Expression::varOf(0);
	Expression y = Expression::varOf(1);
	
	Expression e = x|y;
	cout << e << endl;

	State s;
	s.push_back(10);
	s.push_back(Value::gnd());

	ValRef result = evaluate(e, e.top, s);

	EXPECT_EQ(result.val.type, Value::WIRE);
	EXPECT_TRUE(result.val.isValid());
	EXPECT_FALSE(result.val.isNeutral());
	EXPECT_TRUE(result.ref.isUndef());
}

TEST(Expression, OperandWireAnd) {
	Expression x = Expression::varOf(0);
	Expression y = Expression::varOf(1);
	
	Expression e = x&y;
	cout << e << endl;

	State s;
	s.push_back(10);
	s.push_back(Value::gnd());

	ValRef result = evaluate(e, e.top, s);

	EXPECT_EQ(result.val.type, Value::WIRE);
	EXPECT_FALSE(result.val.isValid());
	EXPECT_TRUE(result.val.isNeutral());
	EXPECT_TRUE(result.ref.isUndef());
}

TEST(Expression, OperandWireXor) {
	Expression x = Expression::varOf(0);
	Expression y = Expression::varOf(1);
	
	Expression e = x^y;
	cout << e << endl;

	State s;
	s.push_back(10);
	s.push_back(Value::gnd());

	ValRef result = evaluate(e, e.top, s);

	EXPECT_EQ(result.val.type, Value::WIRE);
	EXPECT_TRUE(result.val.isValid());
	EXPECT_FALSE(result.val.isNeutral());
	EXPECT_TRUE(result.ref.isUndef());
}

TEST(Expression, OperandEqualTo) {
	Expression x = Expression::varOf(0);
	Expression y = Expression::varOf(1);
	
	Expression e = x==y;
	cout << e << endl;

	State s;
	s.push_back(5);
	s.push_back(4);
	ValRef result = evaluate(e, e.top, s);
	EXPECT_EQ(result.val.type, Value::BOOL);
	EXPECT_TRUE(result.val.isValid());
	EXPECT_FALSE(result.val.bval);
	EXPECT_TRUE(result.ref.isUndef());

	s.clear();
	s.push_back(5);
	s.push_back(5);
	result = evaluate(e, e.top, s);
	EXPECT_EQ(result.val.type, Value::BOOL);
	EXPECT_TRUE(result.val.isValid());
	EXPECT_TRUE(result.val.bval);
	EXPECT_TRUE(result.ref.isUndef());

	s.clear();
	s.push_back(Value::X());
	s.push_back(4);
	result = evaluate(e, e.top, s);
	EXPECT_EQ(result.val.type, Value::BOOL);
	EXPECT_TRUE(result.val.isUnstable());
	EXPECT_TRUE(result.ref.isUndef());

	s.clear();
	s.push_back(false);
	s.push_back(4);
	result = evaluate(e, e.top, s);
	EXPECT_EQ(result.val.type, Value::BOOL);
	EXPECT_TRUE(result.val.isUnstable());
	EXPECT_TRUE(result.ref.isUndef());
}

TEST(Expression, OperandNotEqualTo) {
	Expression x = Expression::varOf(0);
	Expression y = Expression::varOf(1);
	
	Expression e = x!=y;
	cout << e << endl;

	State s;
	s.push_back(5);
	s.push_back(4);
	ValRef result = evaluate(e, e.top, s);
	EXPECT_EQ(result.val.type, Value::BOOL);
	EXPECT_TRUE(result.val.bval);
	EXPECT_TRUE(result.ref.isUndef());

	s.clear();	
	s.push_back(5);
	s.push_back(5);
	result = evaluate(e, e.top, s);
	EXPECT_EQ(result.val.type, Value::BOOL);
	EXPECT_FALSE(result.val.bval);
	EXPECT_TRUE(result.ref.isUndef());

	s.clear();
	s.push_back(Value::X());
	s.push_back(4);
	result = evaluate(e, e.top, s);
	EXPECT_EQ(result.val.type, Value::BOOL);
	EXPECT_TRUE(result.val.isUnstable());
	EXPECT_TRUE(result.ref.isUndef());

	s.clear();
	s.push_back(false);
	s.push_back(4);
	result = evaluate(e, e.top, s);
	EXPECT_EQ(result.val.type, Value::BOOL);
	EXPECT_TRUE(result.val.isUnstable());
	EXPECT_TRUE(result.ref.isUndef());
}

TEST(Expression, OperandLessThan) {
	Expression x = Expression::varOf(0);
	Expression y = Expression::varOf(1);
	
	Expression e = x<y;
	cout << e << endl;

	State s;
	s.push_back(5);
	s.push_back(4);
	ValRef result = evaluate(e, e.top, s);
	EXPECT_EQ(result.val.type, Value::BOOL);
	EXPECT_FALSE(result.val.bval);
	EXPECT_TRUE(result.ref.isUndef());

	s.clear();	
	s.push_back(4);
	s.push_back(5);
	result = evaluate(e, e.top, s);
	EXPECT_EQ(result.val.type, Value::BOOL);
	EXPECT_TRUE(result.val.bval);
	EXPECT_TRUE(result.ref.isUndef());

	s.clear();
	s.push_back(Value::X());
	s.push_back(4);
	result = evaluate(e, e.top, s);
	EXPECT_EQ(result.val.type, Value::BOOL);
	EXPECT_TRUE(result.val.isUnstable());
	EXPECT_TRUE(result.ref.isUndef());

	s.clear();
	s.push_back(false);
	s.push_back(4);
	result = evaluate(e, e.top, s);
	EXPECT_EQ(result.val.type, Value::BOOL);
	EXPECT_TRUE(result.val.isUnstable());
	EXPECT_TRUE(result.ref.isUndef());
}

TEST(Expression, OperandGreaterThan) {
	Expression x = Expression::varOf(0);
	Expression y = Expression::varOf(1);
	
	Expression e = x>y;
	cout << e << endl;

	State s;
	s.push_back(5);
	s.push_back(4);
	ValRef result = evaluate(e, e.top, s);
	EXPECT_EQ(result.val.type, Value::BOOL);
	EXPECT_TRUE(result.val.bval);
	EXPECT_TRUE(result.ref.isUndef());

	s.clear();	
	s.push_back(4);
	s.push_back(5);
	result = evaluate(e, e.top, s);
	EXPECT_EQ(result.val.type, Value::BOOL);
	EXPECT_FALSE(result.val.bval);
	EXPECT_TRUE(result.ref.isUndef());

	s.clear();
	s.push_back(Value::X());
	s.push_back(4);
	result = evaluate(e, e.top, s);
	EXPECT_EQ(result.val.type, Value::BOOL);
	EXPECT_TRUE(result.val.isUnstable());
	EXPECT_TRUE(result.ref.isUndef());

	s.clear();
	s.push_back(false);
	s.push_back(4);
	result = evaluate(e, e.top, s);
	EXPECT_EQ(result.val.type, Value::BOOL);
	EXPECT_TRUE(result.val.isUnstable());
	EXPECT_TRUE(result.ref.isUndef());
}

TEST(Expression, Compound) {
	Expression a = Expression::varOf(0);
	Expression b = Expression::varOf(1);
	Expression c = Expression::varOf(2);
	Expression d = Expression::varOf(3);
	Expression f = Expression::varOf(4);
	
	Expression e = (a+b)*c-d%f;
	cout << e << endl;

	State s;
	s.push_back(5);
	s.push_back(4);
	s.push_back(3);
	s.push_back(6);
	s.push_back(3);
	ValRef result = evaluate(e, e.top, s);
	EXPECT_EQ(result.val.type, Value::INT);
	EXPECT_EQ(result.val.ival, 27);
	EXPECT_TRUE(result.ref.isUndef());
}

TEST(Expression, TidyConstants) {
	Expression a = Expression::intOf(4);
	Expression b = Expression::intOf(8);
	Expression c = Expression::intOf(2);
	Expression d = Expression::intOf(12);
	
	Expression e = (a+b)*c-d;
	e.top = tidy(e, {e.top}).map(e.top);
	ASSERT_EQ(e.size(), 0u);
	ASSERT_TRUE(e.top.isConst());
	EXPECT_EQ(e.top.cnst.type, Value::INT);
	EXPECT_EQ(e.top.cnst.ival, 12);
}

TEST(Expression, TidyCommutative) {
	Expression a = Expression::varOf(0), b = Expression::varOf(1);
	Expression c = Expression::varOf(2), d = Expression::varOf(3);
	Expression e = (d+b)+(c+a);
	ASSERT_EQ(e.size(), 3u);
	e.top = tidy(e, {e.top}).map(e.top);
	ASSERT_EQ(e.size(), 1u);
	ASSERT_TRUE(e.top.isExpr());
	const Operation &sum = *e.getExpr(e.top.index);
	EXPECT_EQ(sum.func, Operation::ADD);
	EXPECT_EQ(sum.operands, (vector<Operand>{a.top, b.top, c.top, d.top}));
}

static void expectTidy(Expression input, const Expression &expected) {
	SCOPED_TRACE(input.to_string());
	for (int pass = 0; pass < 2; ++pass) {
		input.tidy();
		ASSERT_TRUE(areSame(input, expected)) << "pass " << pass << ": " << input << " != " << expected;
	}
}

TEST(Expression, TidyFlattensAndFoldsOnlyCompatibleOperations) {
	Expression a = Expression::varOf(0), b = Expression::varOf(1), c = Expression::varOf(2);
	Expression two = Expression::intOf(2), three = Expression::intOf(3);
	expectTidy((b+two)+(three+a), add({Expression::intOf(5), a, b}));
	expectTidy((b*two)*(three*a), mult({Expression::intOf(6), a, b}));
	expectTidy((b+a)*(three+two), Expression::intOf(5)*(a+b));
	expectTidy(c-(b-a), c-(b-a));
	expectTidy((c-b)-a, (c-b)-a);
	expectTidy((c-a)-(three-two), (c-a)-Expression::intOf(1));
	expectTidy((c==b)==a, a==(b==c));
}

TEST(Expression, TidyPreservesArgumentRoles) {
	Expression a = Expression::varOf(0), b = Expression::varOf(1), c = Expression::varOf(2);
	expectTidy(call("f", {c, ident(b), b+a}), call("f", {c, b, a+b}));
	expectTidy(call(member(ident(c), "f"), {b+a, a}), call(member(c, "f"), {a+b, a}));
	expectTidy(member(ident(a), "data"), member(a, "data"));
	expectTidy(construct("Pair", {ident(b), ident(a)}), construct("Pair", {b, a}));
	expectTidy(cast("Buffer", ident(a), {Expression::intOf(2)+Expression::intOf(6)}),
		cast("Buffer", a, {Expression::intOf(8)}));
}

TEST(Expression, TidyFlattensGatesWithoutMixingOperators) {
	Expression a = Expression::varOf(0), b = Expression::varOf(1), c = Expression::varOf(2);
	expectTidy((c|a)|b, wireOr({a,b,c}));
	expectTidy(c & (b & a), wireAnd({a,b,c}));
	expectTidy((c|a)&b, b & (a|c));
	expectTidy((c || a) || b, booleanOr({a,b,c}));
	expectTidy(c && (b && a), booleanAnd({a,b,c}));
	expectTidy((c || a) && b, b && (a || c));
}

TEST(Expression, TidyPreservesValueAndReferenceBoundaries) {
	Expression a = Expression::varOf(0), b = Expression::varOf(1);
	expectTidy(ident(ident(a)), a);
	expectTidy(add(ident(a)), add(a));
	expectTidy(add(member(a, "x")), add(member(a, "x")));
	expectTidy(add(a*b), a*b);
	expectTidy(mult(b+a), a+b);
	expectTidy(booleanOr(ident(a)), booleanOr(a));
	expectTidy(booleanAnd(!a), !a);
	expectTidy(wireAnd(ident(a)), isValid(a));
	expectTidy(wireOr(b+a), isValid(a+b));
	expectTidy(wireXor(a), isValid(a));
}

TEST(Expression, TidySharesRepeatedResultsAcrossLiveRoots) {
	Expression a = Expression::varOf(0), b = Expression::varOf(1);
	Expression input = (a+b)*(b+a);
	Expression expected = a+b;
	expected.push(Operation::MULTIPLY, {expected.top, expected.top});
	Operand first = input.getExpr(input.top.index)->operands.front();
	vector<Operand> roots = {input.top, first, input.top};
	for (int pass = 0; pass < 2; ++pass) {
		roots = tidy(input, roots).map(roots);
		input.top = roots[0];
		ASSERT_TRUE(areSame(input, expected)) << input;
		EXPECT_TRUE(areSame(subExpr(input, roots[1]), a+b));
		EXPECT_TRUE(roots[2] == input.top);
		ASSERT_EQ(input.size(), 2u);
		EXPECT_EQ(input.getExpr(input.top.index)->operands, (vector<Operand>{roots[1], roots[1]}));
	}
}

TEST(Expression, Simplify) {
	Expression a = Expression::varOf(0);
	Expression b = Expression::varOf(1);
	Expression c = Expression::varOf(2);

	Expression input = (a*c+b*c-c*a)/c;
	Expression dut = input.minimized();
	Expression expected = (b*c+sync(Expression::intOf(0), a*c))/c;
	EXPECT_TRUE(areSame(dut, expected)) << dut;
	EXPECT_EQ(dut.size(), expected.size());
	for (Value x : {Value::gnd(Value::INT), Value::U(Value::INT), Value::intOf(2), Value::X(Value::INT)}) {
		State state(0, x);
		state.push_back(Value::intOf(5));
		state.push_back(Value::intOf(3));
		EXPECT_TRUE(sameData(evaluate(input, input.top, state).val,
			evaluate(dut, dut.top, state).val)) << state;
	}
}

TEST(Expression, ChainOfAdds) {
	Expression a = Expression::varOf(0);
	Expression b = Expression::varOf(1);
	Expression c = Expression::varOf(2);
	Expression d = Expression::varOf(3);
	Expression e = Expression::varOf(4);
	Expression f = Expression::varOf(5);
	Expression g = Expression::varOf(6);
	
	Expression dut = a+b+c+d+e+f+g;
	dut.minimize();
	ASSERT_EQ(dut.size(), 1u);
	EXPECT_TRUE(areSame(dut, add({a,b,c,d,e,f,g})));
	State state;
	for (int i = 0; i < 7; ++i) state.push_back(Value::intOf(1 << i));
	EXPECT_TRUE(sameData(evaluate(dut, dut.top, state).val, Value::intOf(127)));
}

TEST(Expression, ElasticRewrite) {
	Expression a = Expression::varOf(0);
	Expression b = Expression::varOf(1);
	Expression c = Expression::varOf(2);
	Expression d = Expression::varOf(3);
	Expression e = Expression::varOf(4);
	
	RuleSet rules({
		a*add(b) > add(a*b),
	});

	Expression dut = e*add({a,b,c,d});
	auto m = arithmetic::search(dut, {dut.top}, rules);
	ASSERT_EQ(m.size(), 1u);
	const Match &match = m.front();
	EXPECT_EQ(match.expr, dut.top.index);
	EXPECT_EQ(match.top, (vector<size_t>{0, 1}));
	ASSERT_EQ(match.vars.size(), 2u);
	EXPECT_EQ(match.vars.at(0).operands, (vector<Operand>{e.top}));
	EXPECT_EQ(match.vars.at(1).operands, (vector<Operand>{a.top,b.top,c.top,d.top}));

	dut.minimize(rules);
	Expression expected = add({a*e, b*e, c*e, d*e});
	EXPECT_TRUE(areSame(dut, expected)) << dut << " != " << expected;
}

TEST(Expression, Boolean) {
	Expression c = Expression::varOf(2), d = Expression::varOf(3);
	Expression dut = (false or c) or d;
	dut.minimize();
	EXPECT_TRUE(areSame(dut, c or d));
	for (bool x : {false, true}) {
		for (bool y : {false, true}) {
			State state(2, Value::boolOf(x));
			state.push_back(Value::boolOf(y));
			EXPECT_TRUE(sameData(evaluate(dut, dut.top, state).val, Value::boolOf(x or y)));
		}
	}
}

TEST(Expression, Identity) {
	Expression a = Expression::varOf(0);
	Expression dut = ident(ident(!a));
	dut.minimize();
	EXPECT_TRUE(areSame(dut, !a));
	EXPECT_EQ(dut.size(), 1u);
}

TEST(Expression, Truthiness) {
	Expression a = Expression::varOf(0);
	Expression dut = isTrue(a);
	dut.minimize();
	EXPECT_TRUE(areSame(dut, isTrue(a)));
	for (Value v : {Value::gnd(Value::BOOL), Value::U(Value::BOOL), Value::boolOf(false),
			Value::boolOf(true), Value::U(Value::BOOL), Value::gnd(Value::BOOL), Value::X(Value::BOOL)}) {
		ValRef result = evaluate(dut, dut.top, State(0, v));
		EXPECT_TRUE(sameData(result.val, isTrue(v)));
		EXPECT_TRUE(result.ref.isUndef());
	}
}

TEST(Expression, Function) {
	Expression a = Expression::varOf(0);
	Expression b = Expression::varOf(1);
	Expression c = Expression::varOf(2);
	Expression d = Expression::varOf(3);
	Expression e = Expression::varOf(4);
	Expression f = Expression::varOf(5);

	Expression dut = call("ident", {a+b, c, d+e+f});
	dut.minimize();
	EXPECT_EQ(dut.size(), 3u);
	EXPECT_TRUE(areSame(dut, call("ident", {a+b, c, add({d,e,f})})));
}

TEST(Expression, Minimize) {
	Expression a = Expression::varOf(0);
	Expression b = Expression::varOf(1);
	Expression c = Expression::varOf(2);
	Expression d = Expression::varOf(3);

	Expression dut = isTrue(ident(ident(a))&&ident(ident(b))&&c==d);
	dut.tidy();
	EXPECT_TRUE(areSame(dut, isTrue(booleanAnd({a,b,c==d}))));
	dut.minimize();
	Expression expect = isTrue(booleanAnd({a,b,c==d}));
	EXPECT_TRUE(areSame(dut, expect)) << dut;
}

TEST(Expression, Apply) {
	Expression a = Expression::varOf(0);
	Expression b = Expression::varOf(1);
	Expression c = Expression::varOf(2);
	Expression d = Expression::varOf(3);
	Expression e = Expression::varOf(4);
	Expression f = Expression::varOf(5);

	Mapping<size_t> m2(std::numeric_limits<size_t>::max(), false);
	m2.set({{0, 5}, {1, 4}, {2, 3}});

	Expression expected = f+e+d;
	Expression reality = a+b+c;
	reality.renumberVars(m2);
	EXPECT_TRUE(areSame(reality, expected));
	cout << reality << "... vs ..." << endl << expected << endl;

	// Edge case: a lone .top var w/ an empty .sub body should still map
	expected = f;
	reality = a;
	reality.renumberVars(m2);
	EXPECT_TRUE(areSame(reality, expected));
	cout << reality << "... vs ..." << endl << expected << endl;
}

TEST(Expression, DanglingExpression) {
	// top: e8
	// e8 = e0&e7  (25)
	// e7 = e6&v2  (25)
	// e6 = e5&e5  (25)
	// e5 = true&e4  (25)
	// e4 = e3|v7  (24)
	// e3 = ~v6  (5)
	// e2 = e1|v13  (24)
	// e1 = ~v12  (5)
	// e0 = +true  (1)

	Expression after;
	after.push(Operation::IDENTITY, {Operand::boolOf(true)});
	after.push(Operation::BOOLEAN_NOT, {Operand::varOf(12)});
	after.push(Operation::BOOLEAN_OR, {Operand::exprOf(1), Operand::varOf(13)});
	after.push(Operation::BOOLEAN_NOT, {Operand::varOf(6)});
	after.push(Operation::BOOLEAN_OR, {Operand::exprOf(3), Operand::varOf(7)});
	after.push(Operation::BOOLEAN_AND, {Operand::boolOf(true), Operand::exprOf(4)});
	after.push(Operation::BOOLEAN_AND, {Operand::exprOf(5), Operand::exprOf(5)});
	after.push(Operation::BOOLEAN_AND, {Operand::exprOf(6), Operand::varOf(2)});
	after.push(Operation::BOOLEAN_AND, {Operand::exprOf(0), Operand::exprOf(7)});
	after.top = Operand::exprOf(8);

	after.minimize();
	Expression expected = Expression::varOf(2) && (Expression::varOf(7) || !Expression::varOf(6));
	EXPECT_TRUE(areSame(after, expected)) << after;
	EXPECT_EQ(after.size(), 3u);
}

TEST(Expression, Iteration) {
	Operand oA = Operand::intOf(0);
	Operand oB = Operand::intOf(1);
	Operand oC = Operand::intOf(2);
	Operand oD = Operand::intOf(3);

	Expression eA = Expression(oA);
	Expression eB = Expression(oB);
	Expression eC = Expression(oC);
	Expression eD = Expression(oD);
	Expression eE = eA + eB;
	Expression eF = eC + eD;
	Expression eG = eF - eE;
	cout << eG << endl;

	// Operation indexing is based on order of operands referenced in target expr, eG
	vector<Operation> expected_operations = {
		Operation(Operation::ADD, {oC, oD}, 1),  // eF
		Operation(Operation::ADD, {oA, oB}, 0),  // eE
		Operation(Operation::SUBTRACT, {Operand::exprOf(0), Operand::exprOf(1)}, 2),
	};

	EXPECT_EQ(eG.size(), expected_operations.size());
	for (size_t operation_idx = 0; operation_idx < eG.size(); operation_idx++) {
		const Operation &real_operation = *eG.getExpr(operation_idx);
		EXPECT_EQ(real_operation, expected_operations[operation_idx]);
	}

	size_t operation_idx = 0;
	for (const Operand &operand : eG.exprIndex()) {
		const Operation &real_operation = *eG.getExpr(operand.index);
		EXPECT_EQ(real_operation, expected_operations[operation_idx]);
		operation_idx++;
	}

	Expression expected;
	for (const Operation &operation : expected_operations) {
		expected.pushExpr(operation);
	}
	expected.top = Operand::exprOf(2);
	EXPECT_TRUE(areSame(eG, expected)) << expected << endl;
}

TEST(Expression, BooleanSimplification) {
	Expression True = Expression::boolOf(true);
	Expression False = Expression::boolOf(false);
	
	Expression x = Expression::varOf(0);
	Expression boolX = cast("bool", x);


	Expression a = True && x && True;
	a.minimize();
	cout << a.to_string(true) << endl << boolX.to_string(true) << endl;
	EXPECT_TRUE(areSame(a, boolX)) << a << " != " << boolX << endl;

	Expression b = False || x || False;
	b.minimize();
	cout << b.to_string(true) << endl << boolX.to_string(true) << endl;
	EXPECT_TRUE(areSame(b, boolX)) << b << " != " << boolX << endl;

	Expression e = x && x && x && x;
	e.minimize();
	cout << e.to_string(true) << endl << boolX.to_string(true) << endl;
	EXPECT_TRUE(areSame(e, boolX)) << e << " != " << boolX << endl;

	Expression f = x || x || x || x;
	f.minimize();
	cout << f.to_string(true) << endl << boolX.to_string(true) << endl;
	EXPECT_TRUE(areSame(f, boolX)) << f << " != " << boolX << endl;

	Expression g = (x && x) || (x && x) || (x && x);
	g.minimize();
	cout << g.to_string(true) << endl << boolX.to_string(true) << endl;
	EXPECT_TRUE(areSame(g, boolX)) << g << " != " << boolX << endl;
}

TEST(Expression, ConstantFolding) {
	Expression Zero = Expression::intOf(0);
	Expression One = Expression::intOf(1);

	Expression False = Expression::boolOf(false);
	Expression True = Expression::boolOf(true);

	Expression x = Expression::varOf(0);

	EXPECT_TRUE(areSame((One || x).minimized(), One || x));
	EXPECT_TRUE(areSame((Zero && x).minimized(), Zero && x));

	Expression a = True || x;
	a.minimize();
	EXPECT_TRUE(areSame(a, sync(cast("bool", True), x))) << a;

	Expression b = False && x;
	b.minimize();
	EXPECT_TRUE(areSame(b, sync(cast("bool", False), x))) << b;
}

TEST(Expression, Substitute) {
	Expression a = Expression::varOf(0);
	Expression b = Expression::varOf(1);
	Expression c = Expression::varOf(2);
	Expression d = Expression::varOf(3);
	Expression e = Expression::varOf(4);
	Expression f = Expression::varOf(5);

	Expression reality = a+b+c;
	reality.substitute({b.top.index, c.top.index}, {d-e, f});
	Expression expected = a + (d-e) + f;
	EXPECT_TRUE(areSame(reality, expected));
	cout << reality << "... vs ..." << endl << expected << endl;

	reality = a;
	reality.substitute({a.top.index}, {d});
	expected = d;
	EXPECT_TRUE(areSame(reality, expected));
	cout << reality << "... vs ..." << endl << expected << endl;

	reality = (a + 32)/b;
	reality.substituteConst(d/Expression::U());
	expected = (a + d/32)/b;
	EXPECT_TRUE(areSame(reality, expected));
	cout << reality << "... vs ..." << endl << expected << endl;
}

