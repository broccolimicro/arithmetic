#include "type_fixtures.h"
#include <arithmetic/action.h>

namespace arithmetic_test {

struct TypeChecking : ArithmeticRegistry {
	Expression x = Expression::varOf(0), y = Expression::varOf(1);
	Expression one = Expression::intOf(1), two = Expression::intOf(2), three = Expression::intOf(3);
	Signature byte = numeric(Signature::INTEGER, 8, 0, 2, false, 7);
	Signature flag{Signature::BOOL, boolId};

	Expression choice(Expression condition, Expression yes, Expression no) {
		return Expression(Operation::TERNARY, vector<Expression>{condition, yes, no});
	}

	// Supply the expected root type independently of the checker.
	Expression typed(Expression expr, Signature type) {
		if (expr.top.isExpr()) {
			Operation op = *expr.getExpr(expr.top.index);
			op.signature = type;
			expr.setExpr(op);
		} else {
			expr.top.cnst.signature = type;
		}
		return expr;
	}

	void expectChecked(Expression input, vector<Signature> variables, Expression expected, Signature result) {
		SCOPED_TRACE(input.to_string());
		for (int pass = 0; pass < 2; ++pass) {
			SCOPED_TRACE(pass);
			Signature actual = checkTypes(input, variables, *this);
			ASSERT_FALSE(actual.empty());
			EXPECT_TRUE(actual == result);
			EXPECT_EQ(actual.width, result.width);
			EXPECT_EQ(actual.offset, result.offset);
			EXPECT_EQ(actual.radix, result.radix);
			EXPECT_EQ(actual.isSigned, result.isSigned);
			EXPECT_TRUE(areSame(input, expected)) << input << " expected " << expected;
			EXPECT_TRUE(is_clean());
		}
	}
};

TEST_F(TypeChecking, SharedSliceKeepsStorageOnlyOnTheOriginalPath) {
	Signature row = byte, pair = byte, empty = byte;
	row.bounds = {4};
	pair.bounds = {2};
	empty.bounds = {0};
	SimpleOperationSet ops;
	Operand data = Operand::varOf(0), offset = Operand::varOf(1);
	Operand window = ops.pushExpr(Operation(Operation::INDEX, {data, offset, 2}));
	Operand last = ops.pushExpr(Operation(Operation::INDEX, {window, 1}));
	Operand copy = ops.pushExpr(Operation(Operation::CAST, {Value::typeOf("byte", byte), last}));
	Operand rebuilt = ops.pushExpr(Operation(Operation::ARRAY, {Value::typeOf("byte", byte), last, copy}));
	Operand item = ops.pushExpr(Operation(Operation::INDEX, {rebuilt, 0}));
	Operand end = ops.pushExpr(Operation(Operation::INDEX, {window, 2, 0}));
	vector<Operand> roots = {last, window, copy, item, rebuilt, end, last};
	vector<Signature> expected = {byte, pair, byte, byte, pair, empty, byte};
	for (int pass = 0; pass < 2; ++pass) {
		SCOPED_TRACE(pass);
		ASSERT_TRUE(checkTypes(ops, roots, {row, byte}, *this) == expected);
		for (int start : {0, 1, 2}) {
			SCOPED_TRACE(start);
			State state(0, Value::arrOf({10, 11, 12, 13}));
			state.push_back(Value::intOf(start));
			auto results = evaluate(ops, roots, state);
			ASSERT_EQ(results.size(), roots.size());
			int value = 11 + start;
			vector<Value> values = {value, Value::arrOf({value-1, value}), value, value,
				Value::arrOf({value, value}), Value::arrOf({}), value};
			for (size_t i = 0; i < roots.size(); ++i) {
				SCOPED_TRACE(i);
				EXPECT_TRUE(results[i].val.signature == expected[i]);
				EXPECT_TRUE(sameData(results[i].val, values[i]));
				if (i == 2 or i == 3 or i == 4) {
					EXPECT_TRUE(results[i].ref.isUndef());
				} else {
					EXPECT_EQ(results[i].ref.uid, 0u);
					EXPECT_TRUE(sameData(state.get(results[i].ref), values[i]));
				}
			}
			state.set(results[0].ref, Value::intOf(99));
			EXPECT_TRUE(sameData(state.get(results[6].ref), Value::intOf(99)));
			EXPECT_TRUE(sameData(results[6].val, Value::intOf(value)));
		}
		if (pass == 0) roots = tidy(ops, roots).map(roots);
	}
	EXPECT_TRUE(is_clean());
}

TEST_F(TypeChecking, DynamicIndexCannotEscapeItsSlice) {
	Signature row = byte;
	row.bounds = {4};
	Expression window(Operation::INDEX, vector<Expression>{x, one, two});
	// The element at absolute position 3 exists, but is outside [1, 3).
	Expression outside = window(two);
	expectFailure(checkTypes(outside, {row}, *this), true);
	Expression item = window(y);
	ASSERT_TRUE(checkTypes(item, {row, byte}, *this) == byte);
	ASSERT_TRUE(checkWritable(item, item.top));
	State state(0, Value::arrOf({10, 11, 12, 13}));
	state.push_back(Value::intOf(2));
	auto invalid = evaluate(item, item.top, state);
	EXPECT_TRUE(invalid.ref.isUndef());
	EXPECT_FALSE(invalid.val.isValid());
	state.values[1] = Value::intOf(1);
	auto valid = evaluate(item, item.top, state);
	EXPECT_EQ(valid.ref.uid, 0u);
	EXPECT_TRUE(sameData(state.get(valid.ref), Value::intOf(12)));
	EXPECT_TRUE(sameData(valid.val, Value::intOf(12)));
	EXPECT_TRUE(is_clean());
}

TEST_F(TypeChecking, FoldedAndRuntimeArraysAgreeOnNestedSelections) {
	Signature row = byte, matrix = byte, empty = byte;
	row.bounds = {2};
	matrix.bounds = {2, 2};
	empty.bounds = {0};
	SimpleOperationSet ops;
	vector<Operand> roots;
	for (Operand arg : {Operand::intOf(255), Operand::varOf(0)}) {
		Operand line = ops.pushExpr(Operation(Operation::ARRAY, {Value::typeOf("byte", byte), 0, arg}));
		Operand grid = ops.pushExpr(Operation(Operation::ARRAY, {Value::typeOf("row", row), line, line}));
		Operand selected = ops.pushExpr(Operation(Operation::INDEX, {grid, 1}));
		roots.push_back(grid);
		roots.push_back(selected);
		roots.push_back(ops.pushExpr(Operation(Operation::INDEX, {selected, 1})));
		roots.push_back(ops.pushExpr(Operation(Operation::INDEX, {selected, 2, 0})));
	}
	vector<Signature> expected = {matrix, row, byte, empty, matrix, row, byte, empty};
	Value line = Value::arrOf({0, 255});
	vector<Value> values = {Value::arrOf({line, line}), line, 255, Value::arrOf({})};
	ASSERT_TRUE(checkTypes(ops, roots, {byte}, *this) == expected);
	auto results = evaluate(ops, roots, State(0, Value::intOf(255)));
	ASSERT_EQ(results.size(), roots.size());
	for (size_t i = 0; i < values.size(); ++i) {
		SCOPED_TRACE(i);
		size_t j = i + values.size();
		ASSERT_TRUE(roots[i].isConst());
		ASSERT_TRUE(roots[j].isExpr());
		EXPECT_TRUE(areSame(roots[i].cnst, results[j].val));
		for (size_t k : {i, j}) {
			EXPECT_TRUE(results[k].ref.isUndef());
			EXPECT_TRUE(results[k].val.signature == expected[k]);
			EXPECT_TRUE(sameData(results[k].val, values[i]));
		}
	}
	EXPECT_TRUE(checkTypes(ops, roots, {byte}, *this) == expected);
	EXPECT_TRUE(is_clean());
}

TEST_F(TypeChecking, NestedDestinationsRetainIndexedStorageAcrossCleanup) {
	Signature row = byte, inner(Signature::ANONYMOUS), outer(Signature::ANONYMOUS);
	row.bounds = {3};
	inner.members = {byte, byte};
	outer.members = {inner, row};
	Expression dest = construct({construct({x(y), y}), x});
	State state(0, Value::arrOf({3, 5, 7}));
	state.push_back(Value::intOf(2));
	for (int pass = 0; pass < 2; ++pass) {
		ASSERT_TRUE(checkTypes(dest, {row, byte}) == outer);
		ASSERT_TRUE(checkWritable(dest, dest.top));
		ValRef result = evaluate(dest, dest.top, state);
		EXPECT_TRUE(result.val.signature == outer);
		EXPECT_TRUE(result.ref.isWritable());
		EXPECT_FALSE(result.ref.isDirect());
		ASSERT_EQ(result.ref.members.size(), 2u);
		const Reference &pair = result.ref.members[0];
		ASSERT_EQ(pair.members.size(), 2u);
		EXPECT_EQ(pair.members[0].uid, 0u);
		EXPECT_EQ(pair.members[0].slice.idx, vector<size_t>({2}));
		expectInteger(state.get(pair.members[0]), 7);
		EXPECT_EQ(pair.members[1].uid, 1u);
		EXPECT_EQ(result.ref.members[1].uid, 0u);
		EXPECT_TRUE(result.ref.members[1].slice.idx.empty());
		if (pass == 0) dest.top = tidy(dest, {dest.top}).map(dest.top);
	}
	EXPECT_TRUE(is_clean());
}

TEST_F(TypeChecking, OnlySelectedMembersNeedWritableStorage) {
	Expression mixed = construct({!y, construct({x, !y})});
	vector<Signature> vars = {byte, flag};
	State state(0, Value::intOf(37));
	state.push_back(Value::boolOf(false));
	ASSERT_TRUE(checkTypes(mixed, vars, *this).isConcrete());
	ValRef result = evaluate(mixed, mixed.top, state);
	EXPECT_FALSE(result.ref.isWritable());
	ASSERT_EQ(result.ref.members.size(), 2u);
	EXPECT_TRUE(result.ref.members[0].isUndef());
	ASSERT_EQ(result.ref.members[1].members.size(), 2u);
	EXPECT_EQ(result.ref.members[1].members[0].uid, 0u);
	EXPECT_TRUE(result.ref.members[1].members[1].isUndef());

	Expression selected = member(ident(member(mixed, 1)), 0);
	ASSERT_TRUE(checkTypes(selected, vars, *this) == byte);
	ASSERT_TRUE(checkWritable(selected, selected.top));
	ValRef item = evaluate(selected, selected.top, state);
	expectInteger(item.val, 37);
	EXPECT_EQ(item.ref.uid, 0u);
	EXPECT_TRUE(item.ref.slice.idx.empty());
	for (Expression expr : {mixed, member(mixed, 1), member(member(mixed, 1), 1)}) {
		ASSERT_TRUE(checkTypes(expr, vars, *this).isConcrete());
		EXPECT_FALSE(checkWritable(expr, expr.top));
		EXPECT_FALSE(is_clean());
		flag_errors(-1);
		EXPECT_TRUE(is_clean());
	}
}

TEST_F(TypeChecking, FoldedAnonymousFieldsAndConstructedArraysHaveNoStorage) {
	Value value = Value::intOf(5);
	value.signature = byte;
	Expression folded = construct({Expression(value)});
	Signature layout(Signature::ANONYMOUS);
	layout.members = {byte};
	ASSERT_TRUE(checkTypes(folded, {}) == layout);
	ASSERT_TRUE(folded.top.isConst());
	EXPECT_TRUE(checkTypes(folded, {}) == layout);
	EXPECT_TRUE(evaluate(folded, folded.top, State()).ref.isUndef());

	Expression row = arithmetic::array(Expression(Value::typeOf("byte", byte)), {x});
	Expression expr = construct({row, x});
	ASSERT_TRUE(checkTypes(expr, {byte}).isConcrete());
	ValRef result = evaluate(expr, expr.top, State(0, value));
	ASSERT_EQ(result.ref.members.size(), 2u);
	EXPECT_TRUE(result.ref.members[0].isUndef());
	EXPECT_EQ(result.ref.members[1].uid, 0u);
	EXPECT_TRUE(is_clean());
}

TEST_F(TypeChecking, AnonymousFieldsRequireAConcreteLayout) {
	Expression unbound = construct({x, one});
	EXPECT_TRUE(checkTypes(unbound, {byte}).empty());
	EXPECT_FALSE(is_clean());
	flag_errors(-1);
	EXPECT_TRUE(is_clean());
}

TEST_F(TypeChecking, UnpacksIndexAndElementFromOneSnapshot) {
	Signature row = byte;
	row.bounds = {3};
	Expression dest = construct({y, x(y)});
	Expression source = construct({x(y), y});
	vector<Signature> vars = {row, byte};
	Signature target = checkTypes(dest, vars);
	ASSERT_TRUE(checkWritable(dest, dest.top));
	Signature inferred = checkTypes(source, vars);
	ASSERT_TRUE(checkRoot(source, source.top, inferred, target, *this) == target);
	Action swap(dest, source);
	State current(0, Value::arrOf({5, 2, 9}));
	current.push_back(Value::intOf(1));
	State writes;
	swap.evaluate(writes, current);
	State next = localAssign(current, writes, true);
	EXPECT_TRUE(sameData(next.get(0), Value::arrOf({5, 1, 9})));
	expectInteger(next.get(1), 2);
	EXPECT_TRUE(sameData(current.get(0), Value::arrOf({5, 2, 9})));

	// The last address fails after the first has already been captured.
	current.set(1, Value::intOf(3));
	State pending(1, Value::intOf(8));
	swap.evaluate(pending, current);
	expectInteger(pending.get(1), 8);
	EXPECT_TRUE(pending.get(0).isUndef());
	EXPECT_TRUE(is_clean());
}

TEST_F(TypeChecking, RejectsMismatchedUnpackingLayoutsBeforeExecution) {
	Expression dest = construct({x, construct({x, y})});
	vector<Signature> vars = {byte, flag};
	Signature target = checkTypes(dest, vars);
	ASSERT_TRUE(target.isConcrete());
	ASSERT_TRUE(checkWritable(dest, dest.top));
	for (Expression source : {construct({x}), construct({x, construct({y, x})})}) {
		Signature inferred = checkTypes(source, vars);
		ASSERT_TRUE(inferred.isConcrete());
		EXPECT_TRUE(checkRoot(source, source.top, inferred, target, *this).empty());
		EXPECT_FALSE(is_clean());
		flag_errors(-1);
		ASSERT_TRUE(is_clean());
	}
}

TEST_F(TypeChecking, InvalidNestedWriteLeavesPendingStateIntact) {
	Reference nested, dest;
	nested.members = {Reference(1), Reference(2)};
	dest.members = {Reference(0), nested};
	State pending(0, Value::intOf(42));
	for (Value last : {Value::structOf("", {2}), Value::structOf("Named", {2, 3}, 7),
			Value::structOf("", {2, Value::undef()})}) {
		pending.svIntersect(dest, Value::structOf("", {1, last}));
		EXPECT_FALSE(is_clean());
		flag_errors(-1);
		ASSERT_TRUE(is_clean());
		EXPECT_EQ(pending.size(), 1u);
		expectInteger(pending.get(0), 42);
	}
	dest.members[1].members[1] = Reference();
	pending.svIntersect(dest, Value::structOf("", {1, Value::structOf("", {2, 3})}));
	EXPECT_FALSE(is_clean());
	flag_errors(-1);
	EXPECT_TRUE(is_clean());
	EXPECT_EQ(pending.size(), 1u);
	expectInteger(pending.get(0), 42);
}

TEST_F(TypeChecking, WrongFinalSliceLengthRejectsEntireUnpack) {
	Reference tail(2), nested, dest;
	ASSERT_TRUE(tail.slice.slice(1, 2));
	nested.members = {Reference(1), tail};
	dest.members = {Reference(0), nested};
	Value payload = Value::structOf("", {1, Value::structOf("", {2, Value::arrOf({3})})});

	State pending(0, Value::intOf(42));
	EXPECT_FALSE(dest.canUnpack(payload));
	pending.svIntersect(dest, payload);
	EXPECT_FALSE(is_clean());
	flag_errors(-1);
	ASSERT_TRUE(is_clean());
	ASSERT_EQ(pending.size(), 1u);
	expectInteger(pending.get(0), 42);

	payload.arr[1].arr[1] = Value::arrOf({3, 4});
	EXPECT_TRUE(dest.canUnpack(payload));
}

TEST_F(TypeChecking, UnpackingIntersectsRepeatedAndOverlappingWrites) {
	Signature row = byte;
	row.bounds = {3};
	vector<Signature> vars = {row, row};
	State current(0, Value::arrOf({5, 6, 7}));
	current.push_back(Value::arrOf({1, 2, 3}));
	Expression zero = Expression::intOf(0);
	for (bool reverse : {false, true}) {
		Expression first = x(zero, two), last = x(one, two);
		Expression dest = reverse ? construct({last, first}) : construct({first, last});
		Expression source = construct({y(zero, two), y(zero, two)});
		Signature target = checkTypes(dest, vars);
		ASSERT_TRUE(target.isConcrete());
		ASSERT_TRUE(checkTypes(source, vars) == target);
		ASSERT_TRUE(checkWritable(dest, dest.top));
		State pending;
		Action(dest, source).evaluate(pending, current);
		EXPECT_TRUE(sameData(localAssign(current, pending, true).get(0), Value::arrOf({1, Value::X(), 2})));
	}

	Expression dest = construct({x(one), x(one)});
	ASSERT_TRUE(checkTypes(dest, vars).isConcrete());
	for (Expression second : {y(zero), y(one)}) {
		Expression source = construct({y(zero), second});
		ASSERT_TRUE(checkTypes(source, vars).isConcrete());
		State pending;
		Action(dest, source).evaluate(pending, current);
		Value result = pending.get(0);
		ASSERT_EQ(result.arr.size(), 2u);
		EXPECT_TRUE(result.arr[0].isUndef());
		if (areSame(second, y(zero))) expectInteger(result.arr[1], 1);
		else EXPECT_TRUE(result.arr[1].isUnstable());
	}
	EXPECT_TRUE(is_clean());
}

TEST_F(TypeChecking, SharedProductCanSupplyAValueButCannotReceiveOne) {
	Expression graph = x*one;
	vector<Operand> roots = {graph.top, graph.top, y.top};
	auto types = checkTypes(graph, roots, {byte, byte}, *this);
	ASSERT_FALSE(types[0].empty());
	ASSERT_TRUE(checkWritable(graph, roots[2]));
	EXPECT_FALSE(checkWritable(graph, roots[0]));
	EXPECT_FALSE(is_clean());
	flag_errors(-1);
	ASSERT_TRUE(checkRoot(graph, roots[1], types[1], types[2], *this) == byte);
	State inputs(0, Value::intOf(37));
	expectInteger(evaluate(graph, roots[1], inputs).val, 37);
	EXPECT_TRUE(is_clean());
}

TEST_F(TypeChecking, OnlyStorageSelectionsSurviveDestinationChecking) {
	Signature row = byte;
	row.bounds = {4};
	Expression slice = ident(x)(y, two);
	ASSERT_FALSE(checkTypes(slice, {row, byte}, *this).empty());
	EXPECT_TRUE(checkWritable(slice, slice.top));

	for (Expression dest : {one, ident(one+two), ident(sync(x,y))(one),
			choice(Expression::boolOf(true), x, x)(one), digit(y, one)}) {
		SCOPED_TRACE(dest.to_string());
		ASSERT_FALSE(checkTypes(dest, {row, byte}, *this).empty());
		EXPECT_FALSE(checkWritable(dest, dest.top));
		EXPECT_FALSE(is_clean());
		flag_errors(-1);
		EXPECT_TRUE(is_clean());
	}
}

TEST_F(TypeChecking, WireAssignmentsBindBothPhasesAtTheDestination) {
	Signature wire(Signature::WIRE, wireId);
	for (Expression source : {Expression::gnd(), Expression::vdd()}) {
		vector<Operand> roots = {x.top, source.top};
		auto types = checkTypes(source, roots, {wire}, *this);
		ASSERT_TRUE(checkWritable(source, roots[0]));
		ASSERT_TRUE(checkRoot(source, roots[1], types[1], types[0], *this) == wire);
		ASSERT_TRUE(roots[1].isConst());
		EXPECT_TRUE(roots[1].cnst.signature == wire);
		EXPECT_EQ(roots[1].cnst.state, source.top.cnst.state);
	}
	EXPECT_TRUE(is_clean());
}

TEST_F(TypeChecking, GuardAndFixedAssignmentUseSeparateRootConstraints) {
	Signature fixed = numeric(Signature::REAL, 8, 0, 2, true, 8);
	Signature wire(Signature::WIRE, wireId);
	Expression graph = choice(x, one, two);
	Operand guard = graph.pushExpr(Operation(Operation::TRUTHINESS, {x.top}));
	vector<Operand> roots = {y.top, graph.top, guard, x.top};
	auto types = checkTypes(graph, roots, {flag, fixed}, *this);
	ASSERT_TRUE(checkWritable(graph, roots[0]));
	ASSERT_TRUE(types[1] == Signature(Signature::INTEGER));
	ASSERT_TRUE(checkRoot(graph, roots[1], types[1], types[0], *this) == fixed);
	ASSERT_TRUE(checkRoot(graph, roots[2], types[2], wire, *this) == wire);
	expectFailure(checkRoot(graph, roots[3], types[3], wire, *this), true);
	for (bool condition : {false, true}) {
		State state(0, Value::boolOf(condition));
		Value result = evaluate(graph, roots[1], state).val;
		EXPECT_TRUE(result.signature == fixed);
		expectInteger(result, condition ? 1 : 2);
		EXPECT_EQ(evaluate(graph, roots[2], state).val.isValid(), condition);
	}
	EXPECT_TRUE(is_clean());
}

TEST_F(TypeChecking, PositionalReturnsBindIndependentlyBeforeUnpacking) {
	Signature wide = numeric(Signature::INTEGER, 16, 0, 2, false, 9);
	Expression graph = choice(Expression::varOf(2), one, two);
	vector<Operand> roots = {x.top, y.top, graph.top, graph.top};
	auto types = checkTypes(graph, roots, {wide, byte, flag}, *this);
	// The function returns (byte, wide). Unpack in the order (y, x).
	vector<Signature> outputs = {byte, wide};
	for (size_t i = 0; i < outputs.size(); ++i) {
		Operand &value = roots[i+2];
		Signature bound = checkRoot(graph, value, types[i+2], outputs[i], *this);
		ASSERT_TRUE(bound == outputs[i]);
		ASSERT_TRUE(checkWritable(graph, roots[1-i]));
		EXPECT_TRUE(checkRoot(graph, value, bound, types[1-i], *this) == outputs[i]);
		EXPECT_EQ(graph.getExpr(value.index)->operands.back(), graph.top);
	}
	EXPECT_NE(roots[2].index, roots[3].index);
	EXPECT_TRUE(is_clean());
}

TEST_F(TypeChecking, NestedFoldFeedsCarryAcrossByteBoundary) {
	Expression input = x+((three*three)-(two*two*two));
	Signature result = resolveNumeric(byte.id, numeric(Signature::INTEGER, 9));
	expectChecked(input, {byte}, typed(x+one, result), result);
}

TEST_F(TypeChecking, NegativeLiteralBelowUnsignedRangePromotesToSigned) {
	Expression input = (one-(two*two))+x;
	Signature result = resolveNumeric(byte.id, numeric(Signature::INTEGER, 9, 0, 2, true));
	expectChecked(input, {byte}, typed(Expression::intOf(-3)+x, result), result);
}

TEST_F(TypeChecking, DecimalFractionNeedsOneMoreDigitThanWholeInput) {
	Signature decimal = numeric(Signature::REAL, 2, 0, 10, false, 9);
	Expression tenth = Expression::realOf(0.1);
	Expression input = x+(tenth*Expression::realOf(1.0));
	Signature result = resolveNumeric(decimal.id, numeric(Signature::REAL, 3, -1, 10));
	expectChecked(input, {decimal}, typed(x+tenth, result), result);
}

TEST_F(TypeChecking, BinaryFractionExtendsGridWithoutAddingCarry) {
	Signature fixed = numeric(Signature::REAL, 8, -2, 2, false, 8);
	Expression input = x+(Expression::realOf(0.5)*Expression::realOf(0.25));
	Signature result = resolveNumeric(fixed.id, numeric(Signature::REAL, 9, -3));
	expectChecked(input, {fixed}, typed(x+Expression::realOf(0.125), result), result);
}

TEST_F(TypeChecking, OddRadixNegationPreservesSymmetricRange) {
	Signature trit = numeric(Signature::REAL, 3, -1, 3, true, 10);
	Expression input = -choice(one < (three-one), x, y);
	expectChecked(input, {trit,trit}, typed(-typed(choice(Expression::boolOf(true), x, y), trit), trit), trit);
}

TEST_F(TypeChecking, SignedBinaryNegationNeedsExtraDigitForMinimum) {
	Signature inputType = numeric(Signature::INTEGER, 8, 0, 2, true, 8);
	Signature result = resolveNumeric(inputType.id, numeric(Signature::INTEGER, 9, 0, 2, true));
	Expression input = -(x << (two-one));
	expectChecked(input, {inputType}, typed(-typed(x<<one, inputType), result), result);
}

TEST_F(TypeChecking, NestedSliceAtEndKeepsInnerZeroDimension) {
	Signature matrix = byte;
	matrix.bounds = {5,0,3};
	Signature empty = byte;
	empty.bounds = {0,0,3};
	Expression input(Operation::INDEX, vector<Expression>{x, two+three, three-three});
	Expression expected(Operation::INDEX, vector<Expression>{x, Expression::intOf(5), Expression::intOf(0)});
	expectChecked(input, {matrix}, typed(expected, empty), empty);
}

TEST_F(TypeChecking, DynamicSliceStartDoesNotContributeToResultEncoding) {
	Signature matrix = byte;
	matrix.bounds = {5,3};
	Signature slice = byte;
	slice.bounds = {2,3};
	Expression input(Operation::INDEX, vector<Expression>{x,y,three-one});
	Expression expected(Operation::INDEX, vector<Expression>{x,y,two});
	expectChecked(input, {matrix,sample(SignedInteger)}, typed(expected, slice), slice);
}

TEST_F(TypeChecking, ConcreteFlagDoesNotConstrainFoldedBranches) {
	Expression input = choice(x, (three*three)-two, two-three);
	Signature open(Signature::INTEGER);
	Expression expected = choice(x, Expression::intOf(7), Expression::intOf(-1));
	expectChecked(input, {flag}, typed(expected, open), open);
}

TEST_F(TypeChecking, ComparisonDoesNotWrapFoldedOutOfRangeLiteral) {
	Expression limit = Expression::intOf(16);
	Expression input = x < (limit*limit);
	Expression expected = x < Expression::intOf(256);
	expectChecked(input, {byte}, typed(expected, flag), flag);
}

TEST_F(TypeChecking, EqualityBindsFoldedLiteralToPeer) {
	Expression input = x == ((three*three)-one);
	Expression expected = x == typed(Expression::intOf(8), byte);
	expectChecked(input, {byte}, typed(expected, flag), flag);
}

TEST_F(TypeChecking, ChecksDeadBranchAfterFoldingCondition) {
	Expression input = choice((one+one)==two, x, three+Expression::realOf(1.0));
	expectFailure(checkTypes(input, {byte}, *this), true);
}

TEST_F(TypeChecking, RejectsIntegralRealHiddenBehindFoldedChoice) {
	Expression input = x == choice(one<two, Expression::realOf(2.0), Expression::realOf(3.0));
	expectFailure(checkTypes(input, {byte}, *this), true);
}

TEST_F(TypeChecking, RejectsNegativeCountComputedFromConstants) {
	Expression input = x >> (two-(one+two));
	expectFailure(checkTypes(input, {byte}, *this), true);
}

TEST_F(TypeChecking, RejectsFoldedZeroDivisorWithRuntimeDividend) {
	Expression input = x/(three-(two+one));
	expectFailure(checkTypes(input, {byte}, *this), true);
}

TEST_F(TypeChecking, RejectsFoldedZeroModulusWithRuntimeDividend) {
	Expression input = x%(three-(two+one));
	expectFailure(checkTypes(input, {byte}, *this), true);
}

TEST_F(TypeChecking, RejectsOversizedSliceEvenWithUnknownStart) {
	Signature matrix = byte;
	matrix.bounds = {4,6};
	Expression input(Operation::INDEX, vector<Expression>{x,y,two+three});
	expectFailure(checkTypes(input, {matrix,byte}, *this), true);
}

TEST_F(TypeChecking, RejectsIndexIntoEmptySliceDespiteNonemptySource) {
	Signature matrix = byte;
	matrix.bounds = {5,4};
	Expression empty(Operation::INDEX, vector<Expression>{x,two+three,one-one});
	Expression input(Operation::INDEX, vector<Expression>{empty,one-one});
	expectFailure(checkTypes(input, {matrix}, *this), true);
}

TEST_F(TypeChecking, RejectsWideIndexThatWouldWrapToZeroIn32Bits) {
	Signature matrix = byte;
	matrix.bounds = {3,4};
	Expression big = Expression::intOf(65536);
	Expression input(Operation::INDEX, vector<Expression>{x,big*big});
	expectFailure(checkTypes(input, {matrix}, *this), true);
}

TEST_F(TypeChecking, RejectsWideSliceLengthThatWouldWrapToOneIn32Bits) {
	Signature matrix = byte;
	matrix.bounds = {3,4};
	Expression big = Expression::intOf(65536);
	Expression input(Operation::INDEX, vector<Expression>{x,one,(big*big)+one});
	expectFailure(checkTypes(input, {matrix}, *this), true);
}

TEST_F(TypeChecking, RejectsBooleanVectorAsConditionEvenForEqualBranches) {
	Signature flags = flag;
	flags.bounds = {1};
	Expression input = choice(x,one+two,three);
	expectFailure(checkTypes(input, {flags}, *this), true);
}

TEST_F(TypeChecking, RejectsEqualWidthDifferentFamiliesAfterConstantCondition) {
	Signature other = byte;
	other.id = 8;
	Expression input = choice((two-one)==one, x, y);
	expectFailure(checkTypes(input, {byte,other}, *this), true);
}

struct SpecializedCall : BooleanTyping {
	TermSignature termSignature(int id) const {
		if (id == 81) return {{{Signature::INTEGER}}, {{Signature::BOOL, boolId}}};
		if (id == 82) return {{}, {{Signature::INTEGER}}};
		return {{}, {{Signature::BOOL, boolId}}};
	}
};

TEST_F(SpecializedCall, RejectsOpenDeclaredInputAfterFoldingArgument) {
	Expression term(Value::termOf("accept", 81));
	Expression input(Operation::CALL, vector<Expression>{term, Expression::intOf(2)+Expression::intOf(3)});
	Signature result = checkTypes(input, {}, *this);
	ASSERT_TRUE(result.empty());
	expectFailure(result, false);
}

TEST_F(SpecializedCall, RejectsOpenDeclaredOutputBeforeBindingToPeer) {
	Expression source(Operation::CALL, vector<Operand>{Value::termOf("sample", 82)});
	Expression input = source == Expression::varOf(0);
	Signature result = checkTypes(input, {sample(UnsignedInteger)}, *this);
	ASSERT_TRUE(result.empty());
	expectFailure(result, false);
}

TEST_F(TypeChecking, ExplicitDecimalCastPreservesExactHundredths) {
	Signature target = numeric(Signature::REAL, 4, -2, 10, true, 0);
	Expression input = cast("fixed", Expression::realOf(0.29), {two+two,one-three,Expression::intOf(10)});
	expectChecked(input, {}, typed(Expression::realOf(0.29), target), target);
}

TEST_F(TypeChecking, ExplicitDecimalCastFloorsNegativeBetweenSteps) {
	Signature target = numeric(Signature::REAL, 4, -2, 10, true, 0);
	Expression input = cast("fixed", Expression::realOf(-0.071), {two+two,one-three,Expression::intOf(10)});
	expectChecked(input, {}, typed(Expression::realOf(-0.08), target), target);
}

TEST_F(TypeChecking, ExplicitCastWrapsLargeOddIntegerWithoutLosingLowBit) {
	Signature target = numeric(Signature::REAL, 8, 0, 2, false, 0);
	Expression input = cast("ufixed", Expression::intOf(9007199254740992LL)+one, {two*two*two});
	expectChecked(input, {}, typed(one, target), target);
}

TEST_F(TypeChecking, ExplicitCastToOddRadixWrapsFirstPositiveOverflow) {
	Signature target = numeric(Signature::REAL, 2, 0, 3, true, 0);
	Expression input = cast("fixed", two+three, {two,one-one,three});
	expectChecked(input, {}, typed(Expression::intOf(-4), target), target);
}

TEST_F(TypeChecking, SignedRightShiftPastWidthKeepsSignAfterConstantCast) {
	Signature target = numeric(Signature::REAL, 8, 0, 2, true, 0);
	Expression input = cast("fixed", one-three, {two*two*two}) >> (three*three);
	expectChecked(input, {}, typed(Expression::intOf(-1), target), target);
}

TEST_F(TypeChecking, HugeShiftCountMustNotWrapBackToZero) {
	Signature target = numeric(Signature::REAL, 8, 0, 2, false, 0);
	Expression big = Expression::intOf(65536);
	Expression input = cast("ufixed", three, {two*two*two}) << (big*big);
	expectChecked(input, {}, typed(Expression::intOf(0), target), target);
}

TEST_F(TypeChecking, ImplicitBindingWarnsOnlyOnceAcrossRecheck) {
	Expression input = x == (Expression::intOf(255)+two);
	Expression expected = typed(x == typed(one, byte), flag);
	testing::internal::CaptureStdout();
	expectChecked(input, {byte}, expected, flag);
	string messages = testing::internal::GetCapturedStdout();
	size_t count = 0;
	for (size_t pos = messages.find("warning:"); pos != string::npos; pos = messages.find("warning:", pos+1)) ++count;
	flag_warnings(-int(count));
	EXPECT_EQ(count, 1u) << messages;
}

TEST_F(TypeChecking, EmptyRowsKeepDeclaredInnerAndOuterBounds) {
	Signature row = byte;
	row.bounds = {0};
	Signature matrix = row;
	matrix.bounds = {2,0};
	Expression empty = arithmetic::array(Expression(Value::typeOf("byte", byte)), {});
	Expression input = arithmetic::array(Expression(Value::typeOf("row", row)), {empty,empty});
	Value element = Value::arrOf({});
	element.signature = row;
	Expression expected(Value::arrOf({element,element}));
	expectChecked(input, {}, typed(expected, matrix), matrix);
}

TEST_F(TypeChecking, SliceOfTypedEmptyArrayRetainsElementType) {
	Signature empty = byte;
	empty.bounds = {0};
	Expression source = arithmetic::array(Expression(Value::typeOf("byte", byte)), {});
	Expression input(Operation::INDEX, vector<Expression>{source,one-one,two-two});
	expectChecked(input, {}, typed(Expression(Value::arrOf({})), empty), empty);
}

TEST_F(TypeChecking, NestedArrayProjectionRetainsBoundElementAfterFolding) {
	Expression row = arithmetic::array(Expression(Value::typeOf("byte", byte)), {two+three,three*three});
	Signature pair = byte;
	pair.bounds = {2};
	Expression matrix = arithmetic::array(Expression(Value::typeOf("pair", pair)), {row,row});
	Expression selected(Operation::INDEX, vector<Expression>{matrix,three-two});
	Expression input(Operation::INDEX, vector<Expression>{selected,one-one});
	expectChecked(input, {}, typed(Expression::intOf(5), byte), byte);
}

TEST_F(TypeChecking, RuntimeIntermediateStaysWideUntilAssignment) {
	Expression input = (choice(x, Expression::intOf(200), Expression::intOf(100))*two)/two;
	Signature inferred = checkTypes(input, {flag}, *this);
	ASSERT_TRUE(inferred == Signature(Signature::INTEGER));
	input.minimize();
	ASSERT_TRUE(checkTypes(input, {flag}, *this) == inferred);
	ASSERT_EQ(input.getExpr(input.top.index)->func, Operation::INTDIV);
	Operand product = input.getExpr(input.top.index)->operands.front();
	for (bool condition : {false,true}) {
		State state(0, Value::boolOf(condition));
		Value intermediate = evaluate(input, product, state).val;
		EXPECT_TRUE(intermediate.signature == inferred);
		expectInteger(intermediate, condition ? 400 : 200);
		expectInteger(evaluate(input, input.top, state).val, condition ? 200 : 100);
	}
	ASSERT_TRUE(checkRoot(input, input.top, inferred, byte, *this) == byte);
	ASSERT_TRUE(checkTypes(input, {flag}, *this) == byte);
	for (bool condition : {false,true}) {
		State state(0, Value::boolOf(condition));
		Value result = evaluate(input, input.top, state).val;
		EXPECT_TRUE(result.signature == byte);
		expectInteger(result, condition ? 200 : 100);
	}
}

TEST_F(TypeChecking, MixedSignedRangeIncludesBothExtremesOfNestedChoice) {
	Expression z = Expression::varOf(2);
	Expression branch = choice(z, one-three, Expression::intOf(256));
	Expression input = x+choice(y, branch, Expression::intOf(-512));
	Signature open(Signature::INTEGER);
	Expression inner = typed(choice(z, Expression::intOf(-2), Expression::intOf(256)), open);
	Expression outer = typed(choice(y,inner,Expression::intOf(-512)), open);
	Signature result = resolveNumeric(byte.id, numeric(Signature::INTEGER, 10, 0, 2, true));
	expectChecked(input, {byte,flag,flag}, typed(x+outer,result), result);
}

TEST_F(TypeChecking, RejectsZeroAfterExplicitNarrowingBeforeDivision) {
	Expression divisor = cast("ufixed", two*two, {two});
	Expression input = x/divisor;
	expectFailure(checkTypes(input, {byte}, *this), true);
}

TEST_F(TypeChecking, RejectsZeroWithEntirelyOpenIntegerDivision) {
	Expression input = (three+two)/(three-(one+two));
	expectFailure(checkTypes(input, {}, *this), true);
}

TEST_F(TypeChecking, RejectsZeroWithEntirelyOpenRealDivision) {
	Expression half = Expression::realOf(0.5);
	Expression input = (half+half)/(half-half);
	expectFailure(checkTypes(input, {}, *this), true);
}

TEST_F(TypeChecking, SignedMinimumDividedByNegativeOneWidensBeforeEvaluation) {
	Signature signedByte = numeric(Signature::INTEGER, 8, 0, 2, true, 8);
	Signature result = resolveNumeric(signedByte.id, numeric(Signature::INTEGER, 9, 0, 2, true));
	Expression input = x/(one-two);
	expectChecked(input, {signedByte}, typed(x/Expression::intOf(-1), result), result);
	ASSERT_TRUE(checkTypes(input, {signedByte}, *this) == result);
	State state(0, Value::intOf(-128));
	expectInteger(evaluate(input, input.top, state).val, 128);
}

TEST_F(TypeChecking, CoarseGridDetectsLostLowBitAboveDoublePrecision) {
	Signature coarse = numeric(Signature::REAL, 54, 1, 2, false, 12);
	Expression even = Expression::intOf(9007199254740992LL);
	Expression input = x == (even+one);
	Expression expected = typed(x == typed(even, coarse), flag);
	testing::internal::CaptureStdout();
	expectChecked(input, {coarse}, expected, flag);
	string messages = testing::internal::GetCapturedStdout();
	if (messages.find("warning:") != string::npos) flag_warnings(-1);
	EXPECT_NE(messages.find("loses precision"), string::npos) << messages;
}
}
