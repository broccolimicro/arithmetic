#include "type_fixtures.h"

namespace arithmetic_test {

TEST(Identity, OperationResultSignatures) {
	Operation a(Operand::varOf(0));
	Operation b = a;
	auto nested = [](Operation op) {
		Expression expr;
		Operand child = expr.pushExpr(op);
		expr.push(Operation::IDENTITY, {child});
		return expr;
	};
	auto compare = [&](bool expected) {
		EXPECT_EQ(a == b, expected);
		EXPECT_EQ(b == a, expected);
		EXPECT_EQ(areSame(nested(a), nested(b)), expected);
	};

	ASSERT_TRUE(a.signature.empty());
	compare(true);
	a.signature = Signature(Signature::TYPE, 1, {4});
	compare(false);
	b.signature = a.signature;
	compare(true);
	b.signature.id = 2;
	compare(false);
	b.signature = Signature(Signature::TYPE, 1, {5});
	compare(false);
	b.set(Operation::IDENTITY, {Operand::varOf(1)});
	EXPECT_TRUE(b.signature.empty());
	EXPECT_TRUE(is_clean());
}

TEST(Identity, ComparesResolvedKindAndIndex) {
	for (auto make : {static_cast<decltype(&Value::termOf)>(Value::typeOf), Value::termOf}) {
		Value a = make("a", 0, {});
		Value alias = make("alias", 0, {});
		Value other = make("a", 1, {});
		EXPECT_TRUE(areSame(a, a));
		EXPECT_TRUE(areSame(a, alias));
		EXPECT_EQ(order(a, alias), 0);
		EXPECT_FALSE(areSame(a, other));
		EXPECT_LT(order(a, other), 0);
		EXPECT_GT(order(other, a), 0);
		EXPECT_FALSE(areSame(Value::U(), a));
		EXPECT_FALSE(areSame(a, Value::U()));
	}
	Value type = Value::typeOf("a", 0);
	Value term = Value::termOf("a", 0);
	EXPECT_FALSE(areSame(type, term));
	EXPECT_NE(order(type, term), 0);
	EXPECT_EQ(order(type, term), -order(term, type));
	EXPECT_TRUE(is_clean());
}

TEST(Identity, OverloadSetsRemainDistinctFromSelectedTerms) {
	Value candidates = Value::overload(0);
	Value copy = candidates;
	EXPECT_EQ(candidates.type, Value::TERM);
	EXPECT_TRUE(candidates.signature == Signature(Signature::OVERLOAD, 0));
	EXPECT_EQ(candidates.to_string(), "overload:0");
	EXPECT_EQ(candidates.to_string(true), "overload:0");
	EXPECT_TRUE(areSame(candidates, copy));
	EXPECT_EQ(order(candidates, copy), 0);
	EXPECT_FALSE(candidates.isConcreteParameter());
	EXPECT_TRUE(Value::overload(-1).isUnresolvedIdentity());
	for (Value other : {Value::overload(1), Value::termOf("f", 0)}) {
		EXPECT_FALSE(areSame(candidates, other));
		EXPECT_NE(order(candidates, other), 0);
	}
	EXPECT_TRUE(is_clean());
}

TEST(Identity, TidyRemapsCallsByOverloadSetIdentity) {
	SimpleOperationSet ops;
	vector<Operand> roots;
	vector<Value> targets = {Value::overload(0), Value::overload(1), Value::overload(0), Value::termOf("f", 0)};
	for (const Value &target : targets) {
		roots.push_back(ops.pushExpr(Operation(Operation::CALL, {target, Operand::varOf(0)})));
	}
	auto mapping = tidy(ops, roots);
	ASSERT_EQ(ops.size(), 3u);
	EXPECT_TRUE(mapping.map(roots[0]) == mapping.map(roots[2]));
	for (size_t i = 0; i < roots.size(); ++i) {
		Operand root = mapping.map(roots[i]);
		ASSERT_TRUE(root.isExpr());
		const Operation *op = ops.getExpr(root.index);
		ASSERT_NE(op, nullptr);
		EXPECT_EQ(op->termId(), i == 3 ? 0 : -1);
		EXPECT_TRUE(areSame(op->operands.front().cnst, targets[i]));
	}
	EXPECT_TRUE(is_clean());
}

TEST(Identity, IncludesBoundsAndIgnoresLabelPositions) {
	Value row = Value::typeOf("word", 4, {8});
	Value matrix = Value::typeOf("word", 4, {8, 2});
	EXPECT_FALSE(areSame(row, matrix));
	EXPECT_LT(order(row, matrix), 0);
	EXPECT_TRUE(Operand(matrix).getSignature() == Signature(Signature::TYPE, 4, {8, 2}));
	Value label = Value::labelOf("x", 2);
	EXPECT_TRUE(areSame(label, Value::labelOf("x", 7)));
	EXPECT_EQ(order(label, Value::labelOf("x", 7)), 0);
	EXPECT_TRUE(label.signature.empty());
	EXPECT_TRUE(is_clean());
}

TEST(Identity, SimulationIgnoresBindingsRecursively) {
	Value a = Value::intOf(3);
	Value b = a;
	a.signature = Signature(Signature::TYPE, 1);
	b.signature = Signature(Signature::TYPE, 2);
	EXPECT_TRUE((a == b).isTrue());
	Expression guard = ident(Expression::varOf(0));
	EXPECT_EQ(passesGuard(State(0, a), State(0, b), guard, nullptr), 1);
	EXPECT_EQ(passesGuard(State(0, a), State(0, Value::intOf(4)), guard, nullptr), 0);
	Value lhs = Value::arrOf({a});
	Value rhs = Value::arrOf({b});
	EXPECT_FALSE(areSame(lhs, rhs));
	EXPECT_LT(order(lhs, rhs), 0);
	EXPECT_TRUE(State(0, lhs) == State(0, rhs));
	EXPECT_FALSE(State(0, lhs) < State(0, rhs));
	EXPECT_TRUE(vacuousAssign(lhs, rhs, true));
	remoteAssign(lhs, rhs, true);
	EXPECT_TRUE(lhs.isValid());
	EXPECT_TRUE(is_clean());
}

TEST(Identity, ComparesStructureTypeBeforeMembers) {
	Value point = Value::structOf("Point", {1, 2}, 0);
	Value alias = Value::structOf("Position", {1, 2}, 0);
	Value changed = Value::structOf("Point", {1, 3}, 0);
	Value other = Value::structOf("Vector", {1, 2}, 1);
	EXPECT_TRUE(areSame(point, point));
	EXPECT_TRUE(areSame(point, alias));
	EXPECT_EQ(order(point, alias), 0);
	EXPECT_FALSE(areSame(point, changed));
	EXPECT_LT(order(point, changed), 0);
	EXPECT_FALSE(areSame(point, other));
	EXPECT_LT(order(changed, other), 0);
	EXPECT_GT(order(other, changed), 0);
	EXPECT_FALSE(areSame(Value::arrOf({point}), Value::arrOf({other})));
	EXPECT_TRUE(is_clean());
}

TEST(Identity, DistinguishesRecursiveIdentityFromParameterReadiness) {
	Value anonymous = Value::structOf("", {Value::intOf(1)});
	EXPECT_FALSE(anonymous.isUnresolvedIdentity());
	EXPECT_TRUE(anonymous.hasUnresolvedIdentity());
	EXPECT_TRUE(anonymous.isConcreteParameter());
	EXPECT_FALSE(anonymous.containsTerm());

	Value nested = Value::structOf("Outer", {Value::arrOf({Value::termOf("f")})}, 1);
	EXPECT_FALSE(nested.isUnresolvedIdentity());
	EXPECT_TRUE(nested.hasUnresolvedIdentity());
	EXPECT_FALSE(nested.isConcreteParameter());
	EXPECT_TRUE(nested.containsTerm());

	nested.arr.front().arr.front() = Value::termOf("f", 2);
	EXPECT_FALSE(nested.hasUnresolvedIdentity());
	EXPECT_TRUE(nested.isConcreteParameter());
	EXPECT_TRUE(nested.containsTerm());
}

TEST(SignatureIdentity, AnonymousLayoutsSurviveRecheckingWithoutARegistry) {
	Signature row(Signature::INTEGER, 7, {2, 3});
	Signature flag(Signature::BOOL, 8);
	Signature inner(Signature::ANONYMOUS);
	inner.members = {row, flag};
	Signature outer(Signature::ANONYMOUS);
	outer.members = {flag, inner};
	EXPECT_TRUE(outer.isType());
	EXPECT_TRUE(outer.isConcrete());
	EXPECT_FALSE(outer.isUnconstrained());
	EXPECT_EQ(outer.id, -1);

	Expression expr = ident(Expression::varOf(0));
	for (int pass = 0; pass < 2; ++pass) {
		Signature checked = checkTypes(expr, {outer});
		ASSERT_TRUE(checked == outer);
		EXPECT_EQ(checked.memberCount(TypeSet()), 2);
		EXPECT_TRUE(checked.memberType(0, TypeSet()) == flag);
		Signature nested = checked.memberType(1, TypeSet());
		ASSERT_TRUE(nested == inner);
		EXPECT_TRUE(nested.memberType(0, TypeSet()) == row);
		EXPECT_TRUE(nested.memberType(-1, TypeSet()).empty());
		EXPECT_TRUE(nested.memberType(2, TypeSet()).empty());
	}

	Signature other = outer;
	other.members[1].members = {flag, row};
	EXPECT_TRUE(other != outer);
	EXPECT_NE(other < outer, outer < other);
	other.members[1].members = {Signature(Signature::INTEGER, 7, {3, 2}), flag};
	EXPECT_FALSE(other == outer);
	EXPECT_NE(other < outer, outer < other);
	other.members[1].members[0] = Signature(Signature::INTEGER);
	EXPECT_FALSE(other.isConcrete());
	EXPECT_TRUE(is_clean());
}

TEST(Identity, AnonymousStructuresShareOnlySortPosition) {
	Value anonymous = Value::structOf("", {1, 2});
	Value named = Value::structOf("Point", {1, 2}, 0);
	EXPECT_FALSE(areSame(anonymous, anonymous));
	EXPECT_FALSE(areSame(anonymous, named));
	EXPECT_FALSE(areSame(named, anonymous));
	EXPECT_EQ(order(anonymous, Value::structOf("", {3})), 0);
	EXPECT_LT(order(anonymous, named), 0);
	EXPECT_GT(order(named, anonymous), 0);

	Value checked = anonymous;
	checked.signature = Signature(Signature::ANONYMOUS);
	checked.signature.members = {Signature(Signature::INTEGER, 1), Signature(Signature::INTEGER, 1)};
	EXPECT_FALSE(areSame(checked, checked));
	EXPECT_TRUE((checked != checked).isTrue());
	EXPECT_TRUE(sameData(checked, anonymous));
	EXPECT_EQ(order(checked, anonymous), 0);
	EXPECT_LT(order(checked, named), 0);
	EXPECT_TRUE(is_clean());
}

TEST(Identity, ReportsUnresolvedComparisons) {
	for (Value unresolved : {Value::typeOf("T"), Value::termOf("f"), Value::structOf("T", {1})}) {
		for (Value other : {unresolved, Value::typeOf("T", 0), Value::termOf("f", 0), Value::structOf("T", {1}, 0)}) {
			for (bool reverse : {false, true}) {
				Value a = reverse ? other : unresolved;
				Value b = reverse ? unresolved : other;
				ASSERT_TRUE(is_clean());
				EXPECT_FALSE(areSame(a, b));
				EXPECT_FALSE(is_clean());
				flag_internal(-1);
				ASSERT_TRUE(is_clean());
				order(a, b);
				EXPECT_FALSE(is_clean());
				flag_internal(-1);
				ASSERT_TRUE(is_clean());
			}
		}
	}
}

TEST(Identity, SkipsUnresolvedAndAnonymousDuplicates) {
	Value checked = Value::structOf("", {1});
	checked.signature = Signature(Signature::ANONYMOUS);
	checked.signature.members = {Signature(Signature::INTEGER, 1)};
	for (Value pending : {Value::typeOf("T"), Value::termOf("f"), Value::arrOf({Value::typeOf("T")}),
			Value::structOf("T", {1}), Value::structOf("", {1}), checked, Value::arrOf({checked}),
			Value::arrOf({Value::structOf("T", {1})})}) {
		Expression expr;
		expr.push(Operation::INVOKE, {pending, Operand::varOf(0)});
		Operand first = expr.top;
		expr.push(Operation::INVOKE, {pending, Operand::varOf(0)});
		Operand second = expr.top;
		EXPECT_NE(first.index, second.index);
		expr.push(Operation::INVOKE, {Value::typeOf("T", 0), Operand::varOf(0)});
		Operand resolved = expr.top;
		Operand alias = expr.pushExpr(Operation(Operation::INVOKE, {Value::typeOf("alias", 0), Operand::varOf(0)}));
		vector<Operand> roots = {first, second, resolved, alias};
		roots = arithmetic::tidy(expr, roots).map(roots);
		ASSERT_EQ(roots.size(), 4u);
		EXPECT_NE(roots[0].index, roots[1].index);
		EXPECT_EQ(roots[2].index, roots[3].index);
		EXPECT_EQ(expr.exprIndex().size(), 3u);
		EXPECT_TRUE(is_clean());
	}
}

TEST(SignatureIdentity, PreservesResolvedTypesTermsAndBounds) {
	for (Signature input : {Signature(Signature::TYPE, 0), Signature(Signature::TERM, 42),
			Signature(Signature::TYPE, 7, {4, 8}), Signature(Signature::TYPE, 7, {0})}) {
		EXPECT_TRUE(ident(input) == input);
	}
	EXPECT_TRUE(is_clean());
}

TEST(SignatureIdentity, ReportsUnresolvedInputAsInternalFailure) {
	ASSERT_TRUE(is_clean());
	EXPECT_TRUE(ident(Signature(Signature::UNKNOWN)).empty());
	EXPECT_FALSE(is_clean());
	flag_internal(-1);
	EXPECT_TRUE(is_clean());
}

TEST(SignatureIdentity, ClassifiesDataSeparatelyFromTermsAndFailedLookups) {
	Signature data(Signature::TYPE, 0);
	EXPECT_TRUE(data.isType());
	EXPECT_TRUE(data.isConcrete());
	for (Signature other : {Signature(Signature::TERM, 0), Signature(Signature::UNKNOWN)}) {
		EXPECT_FALSE(other.isType());
		EXPECT_FALSE(other.isConcrete());
		EXPECT_FALSE(other.isUnconstrained());
	}
}

TEST(SignatureIdentity, IdentifiesOverloadSetsIndependentlyOfTermsAndTemplates) {
	Signature candidates(Signature::OVERLOAD, 0);
	EXPECT_FALSE(candidates.empty());
	EXPECT_FALSE(candidates.isType());
	EXPECT_FALSE(candidates.isConcrete());
	EXPECT_FALSE(candidates.isUnconstrained());
	EXPECT_FALSE(candidates.isNumeric());

	Signature copy = candidates;
	EXPECT_TRUE(copy == candidates);
	EXPECT_TRUE(candidates != Signature(Signature::OVERLOAD, 1));
	EXPECT_TRUE(candidates != Signature(Signature::TERM, 0));
	EXPECT_TRUE(candidates != Signature(Signature::TYPE_TEMPLATE, 0));

	Signature missing(Signature::OVERLOAD, -2);
	EXPECT_TRUE(missing.empty());
	EXPECT_EQ(missing.kind, Signature::UNKNOWN);
	candidates.id = -1;
	EXPECT_TRUE(candidates.empty());
}

TEST(SignatureIdentity, IdentifiesTemplateDeclarationsIndependentlyOfDataTypes) {
	Signature decl(Signature::TYPE_TEMPLATE, 0);
	EXPECT_FALSE(decl.empty());
	EXPECT_FALSE(decl.isType());
	EXPECT_FALSE(decl.isConcrete());
	EXPECT_FALSE(decl.isUnconstrained());
	EXPECT_TRUE(decl == Signature(Signature::TYPE_TEMPLATE, 0));
	EXPECT_TRUE(decl != Signature(Signature::TYPE_TEMPLATE, 1));
	EXPECT_TRUE(decl != Signature(Signature::TYPE, 0));

	Signature missing(Signature::TYPE_TEMPLATE);
	EXPECT_TRUE(missing.empty());
	EXPECT_EQ(missing.kind, Signature::UNKNOWN);
	decl.id = -1;
	EXPECT_TRUE(decl.empty());
}

TEST(SignatureIdentity, ClassifiesShapeKindAndEncodingIndependently) {
	Signature literal(Signature::INTEGER);
	EXPECT_TRUE(literal.isScalar());
	EXPECT_TRUE(literal.isNumeric());
	EXPECT_TRUE(literal.isNumericScalar());
	EXPECT_TRUE(numericScalar(literal));
	EXPECT_FALSE(literal.hasNumericEncoding());

	Signature array(Signature::REAL, 1, {0});
	EXPECT_FALSE(array.isScalar());
	EXPECT_TRUE(array.isNumeric());
	EXPECT_FALSE(array.isNumericScalar());
	EXPECT_FALSE(numericScalar(array));

	array.width = 8;
	EXPECT_TRUE(array.hasNumericEncoding());

	for (auto kind : {Signature::INTEGER, Signature::REAL, Signature::BOOL, Signature::WIRE, Signature::TYPE, Signature::TERM}) {
		Signature encoding(kind, 42);
		EXPECT_EQ(encoding.isNumericScalar(), kind == Signature::INTEGER or kind == Signature::REAL);
		EXPECT_EQ(numericScalar(encoding), encoding.isNumericScalar());
		encoding.width = 1;
		EXPECT_EQ(encoding.hasNumericEncoding(), kind == Signature::INTEGER or kind == Signature::REAL);
		encoding.radix = 1;
		EXPECT_FALSE(encoding.hasNumericEncoding());
	}
}

TEST(SignatureEncoding, ChecksRangeAndSpacingIndependentlyOfIdentity) {
	for (int radix : {2, 3, 10}) {
		Signature source = numeric(Signature::INTEGER, 8, 0, radix, false, 42);
		Signature target = numeric(Signature::REAL, 8, 0, radix, false, -1);
		EXPECT_TRUE(target.accommodates(source));
		EXPECT_TRUE(source.accommodates(target));

		target.offset = -2;
		EXPECT_FALSE(target.accommodates(source));
		target.width = 10;
		EXPECT_TRUE(target.accommodates(source));
		EXPECT_FALSE(source.accommodates(target));

		target.isSigned = true;
		EXPECT_FALSE(target.accommodates(source));
		target.width = 11;
		EXPECT_TRUE(target.accommodates(source));
		source.isSigned = true;
		target.width = 10;
		EXPECT_TRUE(target.accommodates(source));
		target.isSigned = false;
		EXPECT_FALSE(target.accommodates(source));
	}
}

TEST(SignatureEncoding, RequiresKnownScalarEncodingsOfOneRadix) {
	Signature byte = numeric(Signature::INTEGER, 8);
	Signature array = byte;
	array.bounds = {2};
	EXPECT_FALSE(array.accommodates(array));
	for (const Signature &other : {array, Signature(Signature::UNKNOWN), Signature(Signature::INTEGER),
			numeric(Signature::BOOL, 8), numeric(Signature::REAL, 8, 0, 10)}) {
		EXPECT_FALSE(byte.accommodates(other));
		EXPECT_FALSE(other.accommodates(byte));
	}
}

TEST(SignatureEncoding, AlignsExtremeOffsetsWithoutOverflow) {
	const int high = std::numeric_limits<int>::max();
	const int low = std::numeric_limits<int>::min();
	Signature wide = numeric(Signature::REAL, high, low);
	EXPECT_TRUE(wide.accommodates(numeric(Signature::REAL, 1, -2)));
	EXPECT_FALSE(wide.accommodates(numeric(Signature::REAL, 1, -1)));
	EXPECT_FALSE(wide.accommodates(numeric(Signature::REAL, high, high)));
}

TEST(SignatureIdentity, PreservesShapeWithUnconstrainedElements) {
	for (auto kind : {Signature::INTEGER, Signature::REAL, Signature::BOOL, Signature::WIRE}) {
		Signature matrix(kind, -1, {2, 3});
		EXPECT_TRUE(matrix.isUnconstrained());
		EXPECT_FALSE(matrix.isScalar());
		EXPECT_TRUE(matrix != Signature(kind, -1, {3, 2}));
		EXPECT_TRUE(matrix != Signature(kind, 42, {2, 3}));
		EXPECT_TRUE(arithmetic::slice(matrix, 2, 0) == Signature(kind, -1, {0, 3}));
		Signature row = arithmetic::index(matrix, 1);
		EXPECT_TRUE(row == Signature(kind, -1, {3}));
		EXPECT_TRUE(arithmetic::index(row, 0) == Signature(kind));
	}
	EXPECT_TRUE(is_clean());
}

TEST(SignatureIdentity, OnlyBuiltinsWithoutIdsAreUnconstrained) {
	EXPECT_FALSE(Signature(Signature::UNKNOWN).isUnconstrained());
	EXPECT_FALSE(Signature(Signature::TYPE, 0).isUnconstrained());
	EXPECT_FALSE(Signature(Signature::TERM, 0).isUnconstrained());
	for (auto kind : {Signature::INTEGER, Signature::REAL, Signature::BOOL, Signature::WIRE}) {
		EXPECT_TRUE(Signature(kind).isUnconstrained());
	}
}

TEST(SignatureIdentity, PreservesUnconstrainedConstantsWithoutRegistryIds) {
	for (auto kind : {Signature::INTEGER, Signature::REAL, Signature::BOOL, Signature::WIRE}) {
		Signature constant(kind);
		EXPECT_FALSE(constant.empty());
		EXPECT_EQ(constant.kind, kind);
		EXPECT_EQ(constant.id, -1);
		EXPECT_TRUE(constant.bounds.empty());
		EXPECT_TRUE(ident(constant) == constant);
		Signature concrete(kind, 42);
		EXPECT_TRUE(concrete.isConcrete());
		EXPECT_TRUE(concrete.isType());
		EXPECT_FALSE(concrete.isUnconstrained());
		EXPECT_TRUE(concrete != constant);
		EXPECT_EQ(concrete.id, 42);
	}
	for (auto kind : {Signature::TYPE, Signature::TERM}) {
		Signature missing(kind);
		EXPECT_TRUE(missing.empty());
		EXPECT_EQ(missing.kind, Signature::UNKNOWN);
	}
	EXPECT_TRUE(is_clean());
}

TEST(SignatureComparison, OrdersByKindIdAndBounds) {
	vector<Signature> ordered = {
		{Signature::TYPE, 0},
		{Signature::TYPE, 0, {1}},
		{Signature::TYPE, 0, {4}},
		{Signature::TYPE, 0, {4, 8}},
		{Signature::TYPE, 0, {8, 4}},
		{Signature::TYPE, 1},
		{Signature::TERM, 0},
		{Signature::TERM, 1},
		{Signature::INTEGER},
		{Signature::REAL},
		{Signature::BOOL},
		{Signature::WIRE}
	};
	for (size_t i = 0; i < ordered.size(); ++i) {
		for (size_t j = 0; j < ordered.size(); ++j) {
			EXPECT_EQ(ordered[i] == ordered[j], i == j);
			EXPECT_EQ(ordered[i] != ordered[j], i != j);
			EXPECT_EQ(ordered[i] < ordered[j], i < j);
		}
	}
	EXPECT_TRUE(is_clean());
}

TEST(SignatureComparison, ReportsEmptyOperandsAsInternalFailures) {
	Signature empty(Signature::UNKNOWN);
	Signature resolved(Signature::TYPE, 0);
	auto check = [](Signature a, Signature b) {
		ASSERT_TRUE(is_clean());
		EXPECT_FALSE(a == b);
		flag_internal(-1);
		ASSERT_TRUE(is_clean());
		EXPECT_FALSE(a != b);
		flag_internal(-1);
		ASSERT_TRUE(is_clean());
		EXPECT_FALSE(a < b);
		flag_internal(-1);
		ASSERT_TRUE(is_clean());
	};
	check(empty, resolved);
	check(resolved, empty);
	check(empty, empty);
}

}
