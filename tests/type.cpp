#include <gtest/gtest.h>
#include <limits>

#include <arithmetic/algorithm.h>
#include <arithmetic/template.h>
#include <common/message.h>

using namespace arithmetic;

namespace {

TEST(TemplateConstness, ChecksSignatureAndOnlySuppliedDefaults) {
	SignatureTemplate fixed = fixedSignature(8);
	SignatureTemplate dependent = fixedSignature(Expression::varOf(0));
	Expression literal = Expression::intOf(1);
	Expression variable = Expression::varOf(1);

	EXPECT_TRUE(InstanceTemplate("x", fixed).isConst());
	EXPECT_TRUE(InstanceTemplate("x", fixed, literal).isConst());
	EXPECT_FALSE(InstanceTemplate("x", fixed, variable).isConst());
	EXPECT_FALSE(InstanceTemplate("x", dependent).isConst());
	EXPECT_FALSE(InstanceTemplate("x", dependent, literal).isConst());
	EXPECT_FALSE(InstanceTemplate("x", dependent, variable).isConst());
}

TEST(TemplateConstness, BuiltinsWithRequiredParametersAreConstant) {
	EXPECT_TRUE(fixedType().isConst());
	EXPECT_TRUE(ufixedType().isConst());
	EXPECT_TRUE(chanType().isConst());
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

TEST(Identity, AnonymousStructuresShareOnlySortPosition) {
	Value anonymous = Value::structOf("", {1, 2});
	Value named = Value::structOf("Point", {1, 2}, 0);
	EXPECT_FALSE(areSame(anonymous, anonymous));
	EXPECT_FALSE(areSame(anonymous, named));
	EXPECT_FALSE(areSame(named, anonymous));
	EXPECT_EQ(order(anonymous, Value::structOf("", {3})), 0);
	EXPECT_LT(order(anonymous, named), 0);
	EXPECT_GT(order(named, anonymous), 0);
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
	for (Value pending : {Value::typeOf("T"), Value::termOf("f"), Value::arrOf({Value::typeOf("T")}),
			Value::structOf("T", {1}), Value::structOf("", {1}), Value::arrOf({Value::structOf("T", {1})})}) {
		Expression expr;
		expr.push(Operation::INVOKE, {pending, Operand::varOf(0)});
		Operand first = expr.top;
		expr.push(Operation::INVOKE, {pending, Operand::varOf(0)});
		Operand second = expr.top;
		EXPECT_NE(first.index, second.index);
		expr.push(Operation::INVOKE, {Value::typeOf("T", 0), Operand::varOf(0)});
		Operand resolved = expr.top;
		Operand alias = expr.pushExpr(Operation(Operation::INVOKE, {Value::typeOf("alias", 0), Operand::varOf(0)}));
		expr.push(Operation::LEGACY_ARRAY, {first, second, resolved, alias});
		expr.tidy();
		ASSERT_TRUE(expr.top.isExpr());
		auto root = expr.getExpr(expr.top.index);
		ASSERT_EQ(root->operands.size(), 4u);
		EXPECT_NE(root->operands[0].index, root->operands[1].index);
		EXPECT_EQ(root->operands[2].index, root->operands[3].index);
		EXPECT_EQ(expr.exprIndex().size(), 4u);
		EXPECT_TRUE(is_clean());
	}
}

void expectInteger(const Value &value, int64_t expected) {
	ASSERT_EQ(value.type, Value::INT);
	EXPECT_EQ(value.ival, expected);
}

Signature numeric(Signature::Kind kind, int width, int offset = 0, int radix = 2, bool sign = false, int id = 0) {
	Signature result(kind, id);
	result.width = width;
	result.offset = offset;
	result.radix = radix;
	result.isSigned = sign;
	return result;
}

struct ArithmeticType : testing::Test {
	struct Lookup {
		string name;
		vector<Value> params;
	};

	vector<Lookup> lookups;

	Signature resolveType(string name, vector<Value> params) {
		if (name.empty()) {
			return Signature(Signature::UNKNOWN);
		}
		lookups.push_back({name, params});
		int id = (int)lookups.size() - 1;
		if (name == "fixed" or name == "ufixed") {
			return numeric(Signature::REAL, params.empty() ? 0 : (int)params[0].ival,
				params.size() < 2 ? 0 : (int)params[1].ival,
				params.size() < 3 ? 2 : (int)params[2].ival, name == "fixed", id);
		}
		return Signature(name == "bool" ? Signature::BOOL : name == "wire" ? Signature::WIRE : Signature::TYPE, id);
	}

	Signature resolveNumeric(int, Signature) const { return Signature(Signature::UNKNOWN); }

	int resolveTerm(Signature, string, vector<Value>, vector<Signature>) {
		ADD_FAILURE() << "type resolution must not look up terms";
		return -1;
	}
	int resolveMember(int, string) const { return -1; }
	Signature memberType(int, int) const { return Signature(Signature::UNKNOWN); }
	enum { SignedInteger = 30, UnsignedInteger, Fixed, UFixed, Real };
	Signature sample(int id) const {
		switch (id) {
		case SignedInteger: return numeric(Signature::INTEGER, 32, 0, 2, true, id);
		case UnsignedInteger: return numeric(Signature::INTEGER, 16, 0, 2, false, id);
		case Fixed: return numeric(Signature::REAL, 8, -2, 2, true, id);
		case UFixed: return numeric(Signature::REAL, 6, -1, 10, false, id);
		case Real: return Signature(Signature::REAL, id);
		default: return Signature(Signature::UNKNOWN);
		}
	}
	bool isConstExpr(int) const { return false; }
	vector<Signature> termOutputs(int) const {
		ADD_FAILURE() << "unexpected term output query";
		return {};
	}

	void expectSignature(const Signature &signature, string name, vector<Value> params = {}, vector<int> bounds = {}) {
		ASSERT_TRUE(signature.isConcrete());
		ASSERT_GE(signature.id, 0);
		ASSERT_LT((size_t)signature.id, lookups.size());
		const Lookup &lookup = lookups[signature.id];
		EXPECT_EQ(lookup.name, name);
		EXPECT_EQ(signature.bounds, bounds);
		ASSERT_EQ(lookup.params.size(), params.size());
		for (size_t i = 0; i < params.size(); ++i) {
			EXPECT_TRUE(areSame(lookup.params[i], params[i])) << "argument " << i;
		}
	}

	void expectFixedSignature(const Signature &signature, string name, int width, int offset, int radix) {
		expectSignature(signature, name, {Value::intOf(width), Value::intOf(offset), Value::intOf(radix)});
	}
};

struct TermRegistry : ArithmeticType {
	const Signature freeCall{Signature::UNKNOWN};
	const Signature flag{Signature::TYPE, 1};
	const Signature word{Signature::REAL, Fixed};
	const Signature channel{Signature::TYPE, 2};
	const Signature port{Signature::TYPE, 3};

	struct Entry {
		int id;
		Signature receiver;
		string name;
		vector<Value> params;
		vector<Signature> args;
		vector<Signature> outputs;
	};

	int selections = 0;
	mutable vector<int> queries;
	const vector<Entry> entries = {
		{7, freeCall, "increment", {}, {{Signature::INTEGER}}, {word}},
		{8, word, "twice", {}, {}, {word}},
		{10, freeCall, "ready", {}, {}, {flag}},
		{11, freeCall, "test", {}, {{Signature::INTEGER}}, {flag}},
		{17, freeCall, "foo", {Value::intOf(8)}, {flag}, {flag}},
		{23, freeCall, "foo", {Value::intOf(8)}, {word}, {word, flag}},
		{24, freeCall, "foo", {Value::intOf(16)}, {flag}, {flag}},
		{31, channel, "send", {Value::intOf(8)}, {word}, {}},
		{32, port, "send", {Value::intOf(8)}, {word}, {flag}},
		{33, port, "select", {Value::intOf(8)}, {word}, {word}},
	};

	Signature resolveType(string name, vector<Value> params) {
		if (name == "Word" and params.empty()) {
			return word;
		}
		return ArithmeticType::resolveType(name, params);
	}

	int resolveTerm(Signature receiver, string name, vector<Value> params, vector<Signature> args) {
		++selections;
		for (const Entry &entry : entries) {
			if (receiver.empty() != entry.receiver.empty() or (not receiver.empty() and receiver != entry.receiver)) {
				continue;
			}
			if (name == entry.name and args == entry.args
				and std::equal(params.begin(), params.end(), entry.params.begin(), entry.params.end(),
					[](const Value &a, const Value &b) { return areSame(a, b); })) {
				return entry.id;
			}
		}
		return -1;
	}

	bool isConstExpr(int id) const {
		return id == 7 or id == 8 or id == 10 or id == 17;
	}

	vector<Signature> termOutputs(int id) const {
		queries.push_back(id);
		for (const Entry &entry : entries) {
			if (entry.id == id) {
				return entry.outputs;
			}
		}
		ADD_FAILURE() << "unknown term ID " << id;
		return {};
	}
};

TEST_F(TermRegistry, SelectsStableSpecializationsAndOrderedOutputs) {
	TypeSet types(*this);
	vector<Value> width = {Value::intOf(8)};
	int first = types.resolveTerm(freeCall, "foo", width, {flag});
	int second = types.resolveTerm(freeCall, "foo", width, {word});
	EXPECT_EQ(first, 17);
	EXPECT_EQ(second, 23);
	EXPECT_EQ(types.resolveTerm(freeCall, "foo", {Value::intOf(16)}, {flag}), 24);
	EXPECT_EQ(types.resolveTerm(freeCall, "foo", width, {flag}), first);
	EXPECT_TRUE(types.termOutputs(first) == vector<Signature>({flag}));
	EXPECT_TRUE(types.termOutputs(second) == vector<Signature>({word, flag}));
	EXPECT_TRUE(is_clean());
}

TEST_F(TermRegistry, SeparatesReceiverFromArguments) {
	TypeSet types(*this);
	vector<Value> width = {Value::intOf(8)};
	int send = types.resolveTerm(channel, "send", width, {word});
	EXPECT_EQ(send, 31);
	EXPECT_TRUE(types.termOutputs(send).empty());
	EXPECT_EQ(types.resolveTerm(port, "send", width, {word}), 32);
	EXPECT_LT(types.resolveTerm(freeCall, "send", width, {word}), 0);
	EXPECT_LT(types.resolveTerm(channel, "send", width, {channel, word}), 0);
	EXPECT_LT(types.resolveTerm(channel, "send", width, {flag}), 0);
	EXPECT_LT(types.resolveTerm(channel, "send", width, {{Signature::REAL, Fixed, {1}}}), 0);
	EXPECT_LT(types.resolveTerm(channel, "send", {}, {word}), 0);
	EXPECT_LT(types.resolveTerm(channel, "missing", width, {word}), 0);
	EXPECT_TRUE(is_clean());
}

TEST_F(TermRegistry, ChecksNestedCallsAndReusesSelectedIds) {
	Expression width = Expression::intOf(7) + Expression::intOf(1);
	Expression expr = call("foo", {call("ready", {})}, {width});
	for (int pass = 0; pass < 2; ++pass) {
		queries.clear();
		EXPECT_TRUE(checkTypes(expr, {}, *this) == flag);
		EXPECT_EQ(selections, 2);
		EXPECT_EQ(queries, vector<int>({10, 17}));
		ASSERT_EQ(expr.size(), 2u);
		const Operation &outer = *expr.getExpr(expr.top.index);
		ASSERT_EQ(outer.operands.size(), 2u);
		EXPECT_EQ(outer.numParams, 0u);
		EXPECT_TRUE(areSame(outer.operands[0].cnst, Value::termOf("foo", 17)));
		ASSERT_TRUE(outer.operands[1].isExpr());
		const Operation &inner = *expr.getExpr(outer.operands[1].index);
		ASSERT_EQ(inner.operands.size(), 1u);
		EXPECT_TRUE(areSame(inner.operands[0].cnst, Value::termOf("ready", 10)));
		EXPECT_TRUE(is_clean());
	}
}

TEST_F(TermRegistry, KeepsFoldedRuntimeArgumentsWithoutExecutingCall) {
	Expression expr = call("test", {Expression::intOf(1) + Expression::intOf(2)});
	EXPECT_TRUE(checkTypes(expr, {}, *this) == flag);
	ASSERT_EQ(expr.size(), 1u);
	const Operation &op = *expr.getExpr(expr.top.index);
	ASSERT_EQ(op.operands.size(), 2u);
	EXPECT_TRUE(areSame(op.operands[0].cnst, Value::termOf("test", 11)));
	EXPECT_TRUE(op.operands[1] == Operand::intOf(3));
	EXPECT_TRUE(is_clean());
}

TEST_F(TermRegistry, PreservesMemberReceiverOnceForBothBuilders) {
	Expression recv = Expression::varOf(0);
	Expression data = Expression::varOf(1);
	Expression width = Expression::intOf(8);
	for (Expression expr : {memberCall(recv, "send", {data}, {width}),
			memberCall("send", {recv, data}, {width})}) {
		EXPECT_TRUE(checkTypes(expr, {port, word}, *this) == flag);
		const Operation &op = *expr.getExpr(expr.top.index);
		EXPECT_EQ(op.func, Operation::MEMBER_CALL);
		EXPECT_EQ(op.numParams, 0u);
		ASSERT_EQ(op.operands.size(), 3u);
		EXPECT_TRUE(areSame(op.operands[0].cnst, Value::termOf("send", 32)));
		EXPECT_TRUE(op.operands[1] == recv.top);
		EXPECT_TRUE(op.operands[2] == data.top);
		EXPECT_TRUE(is_clean());
	}
}

TEST_F(TermRegistry, RejectsZeroOutputsAndDefersTupleSupport) {
	Expression data = Expression::varOf(1);
	Expression width = Expression::intOf(8);
	for (Expression expr : {memberCall(Expression::varOf(0), "send", {data}, {width}),
			call("foo", {data}, {width})}) {
		EXPECT_TRUE(checkTypes(expr, {channel, word}, *this).empty());
		EXPECT_FALSE(is_clean());
		flag_errors(-1);
		ASSERT_TRUE(is_clean());
		const Operation &op = *expr.getExpr(expr.top.index);
		EXPECT_EQ(op.numParams, 1u);
		EXPECT_EQ(op.operands[0].cnst.type, Value::LABEL);
	}
	EXPECT_EQ(queries, vector<int>({31, 23}));
}

TEST_F(TermRegistry, RejectsBadInputsBeforeSelectionAndPropagatesFailedLookupOnce) {
	Expression variable = Expression::varOf(0);
	Expression width = Expression::intOf(8);
	for (Expression expr : {memberCall("send", {}, {width}), call("foo", {variable}, {variable}),
			call("foo", {variable}, {Expression(Value::termOf("foo", 17))}),
			call("foo", {Expression(Value::typeOf("bool", 1))}, {width})}) {
		EXPECT_TRUE(checkTypes(expr, {flag}, *this).empty());
		EXPECT_FALSE(is_clean());
		flag_errors(-1);
		ASSERT_TRUE(is_clean());
	}
	EXPECT_EQ(selections, 0);
	Expression nested = call("foo", {call("missing", {})}, {width});
	EXPECT_TRUE(checkTypes(nested, {}, *this).empty());
	EXPECT_FALSE(is_clean());
	flag_errors(-1);
	EXPECT_TRUE(is_clean());
	EXPECT_EQ(selections, 1);
	EXPECT_TRUE(queries.empty());
}

TEST_F(ArithmeticType, ChecksBareScalarExpressionsWithoutRegistryLookup) {
	Expression integer = Expression::intOf(3);
	Expression real = Expression::realOf(3.0);
	Expression flag = Expression::boolOf(false);
	Expression wire = Expression::gnd();
	EXPECT_TRUE(arithmetic::checkTypes(integer, {}) == Signature(Signature::INTEGER));
	EXPECT_TRUE(arithmetic::checkTypes(real, {}) == Signature(Signature::REAL));
	EXPECT_TRUE(arithmetic::checkTypes(flag, {}, *this) == Signature(Signature::BOOL));
	EXPECT_TRUE(arithmetic::checkTypes(wire, {}, *this) == Signature(Signature::WIRE));
	EXPECT_TRUE(lookups.empty());
	EXPECT_TRUE(is_clean());
}

TEST(OperandTyping, UsesSeparateVariableAndExpressionIndices) {
	vector<Signature> variables = {{Signature::TYPE, 7}};
	vector<Signature> expressions = {{Signature::INTEGER}, {Signature::TYPE, 9, {4, 0}}};
	EXPECT_TRUE(Operand::varOf(0).getSignature(variables, expressions) == variables[0]);
	EXPECT_TRUE(Operand::exprOf(0).getSignature(variables, expressions) == expressions[0]);
	EXPECT_TRUE(Operand::exprOf(1).getSignature(variables, expressions) == expressions[1]);
	EXPECT_TRUE(Operand::vdd().getSignature() == Signature(Signature::WIRE));
	EXPECT_TRUE(is_clean());
}

TEST(OperandTyping, DistinguishesFailedAndMissingExpressionResults) {
	vector<Signature> expressions = {{Signature::UNKNOWN}};
	EXPECT_TRUE(Operand::exprOf(0).getSignature({}, expressions).empty());
	EXPECT_TRUE(is_clean());
	EXPECT_TRUE(Operand::exprOf(1).getSignature({}, expressions).empty());
	EXPECT_FALSE(is_clean());
	flag_internal(-1);
	EXPECT_TRUE(is_clean());
}

TEST(OperationTyping, IdentityPreservesCompleteSignatures) {
	for (Signature input : {Signature(Signature::TYPE, 7, {4, 0}), Signature(Signature::TERM, 9),
			Signature(Signature::INTEGER), Signature(Signature::REAL),
			Signature(Signature::BOOL), Signature(Signature::WIRE)}) {
		EXPECT_TRUE(Operation::getSignature(Operation::IDENTITY, {input}) == input);
	}
	EXPECT_TRUE(is_clean());
}

TEST(OperationTyping, IdentityReadsEachOperandSource) {
	vector<Signature> variables = {{Signature::TERM, 3}};
	vector<Signature> expressions = {{Signature::TYPE, 7, {2, 4}}};
	Operation variable(Operand::varOf(0));
	Operation expression(Operand::exprOf(0));
	Operation literal(Operand::intOf(42));
	EXPECT_TRUE(variable.getSignature(variables, expressions) == variables[0]);
	EXPECT_TRUE(expression.getSignature(variables, expressions) == expressions[0]);
	EXPECT_TRUE(literal.getSignature(variables, expressions) == Signature(Signature::INTEGER));
	EXPECT_TRUE(is_clean());
}

TEST(OperationTyping, IdentityRejectsInvalidArity) {
	Signature flag(Signature::BOOL);
	for (auto args : {vector<Signature>{}, vector<Signature>{flag, flag}}) {
		EXPECT_TRUE(Operation::getSignature(Operation::IDENTITY, args).empty());
		EXPECT_FALSE(is_clean());
		flag_internal(-1);
		ASSERT_TRUE(is_clean());
	}
}

TEST(OperationTyping, IdentityPropagatesFailureWithoutRepeatingDiagnostics) {
	vector<Signature> variables;
	vector<Signature> expressions = {{Signature::UNKNOWN}};
	Operation failed(Operand::exprOf(0));
	EXPECT_TRUE(failed.getSignature(variables, expressions).empty());
	EXPECT_TRUE(is_clean());
	Operation missing(Operand::varOf(0));
	EXPECT_TRUE(missing.getSignature(variables, expressions).empty());
	EXPECT_FALSE(is_clean());
	flag_internal(-1);
	EXPECT_TRUE(is_clean());
}

TEST(OperationTyping, WireOperationsCheckArityAndPreserveConstantResults) {
	Signature number(Signature::INTEGER);
	Signature wire(Signature::WIRE);
	for (auto func : {Operation::VALIDITY, Operation::WIRE_NOT, Operation::WIRE_AND,
			Operation::WIRE_OR, Operation::WIRE_XOR}) {
		EXPECT_TRUE(Operation::getSignature(func, {number}) == wire);
		EXPECT_TRUE(Operation::getSignature(func, {}).empty());
		EXPECT_FALSE(is_clean());
		flag_internal(-1);
		ASSERT_TRUE(is_clean());
		if (func == Operation::VALIDITY or func == Operation::WIRE_NOT) {
			EXPECT_TRUE(Operation::getSignature(func, {number, wire}).empty());
			EXPECT_FALSE(is_clean());
			flag_internal(-1);
		} else {
			EXPECT_TRUE(Operation::getSignature(func, {number, wire, Signature(Signature::BOOL)}) == wire);
		}
		ASSERT_TRUE(is_clean());
	}
}

TEST_F(ArithmeticType, TraversesMixedWireGatesWithSharedInputs) {
	SimpleOperationSet ops;
	Operand valid = ops.pushExpr(Operation(Operation::VALIDITY, {Operand::varOf(0)}));
	Operand inverted = ops.pushExpr(Operation(Operation::WIRE_NOT, {valid}));
	Operand constants = ops.pushExpr(Operation(Operation::WIRE_AND, {Operand::intOf(2), Operand::gnd()}));
	Operand mixed = ops.pushExpr(Operation(Operation::WIRE_OR, {constants, inverted, valid}));
	Operand result = ops.pushExpr(Operation(Operation::WIRE_XOR, {valid, mixed}));
	vector<Operand> roots = {result, constants, valid, inverted, mixed};
	auto signatures = arithmetic::checkTypes(ops, roots, {{Signature::TYPE, 42, {3}}}, *this);
	ASSERT_EQ(signatures.size(), roots.size());
	EXPECT_TRUE(signatures[1] == Signature(Signature::WIRE));
	for (size_t i : {0, 2, 3, 4}) {
		expectSignature(signatures[i], "wire");
	}
	EXPECT_EQ(lookups.size(), 4u);
	EXPECT_TRUE(is_clean());
}

TEST(RootTyping, WireGatesPropagateOneTermDiagnosticThroughSharedBranches) {
	SimpleOperationSet ops;
	Operand failed = ops.pushExpr(Operation(Operation::WIRE_AND, {Operand::vdd(), Operand::varOf(0)}));
	Operand left = ops.pushExpr(Operation(Operation::WIRE_NOT, {failed}));
	Operand right = ops.pushExpr(Operation(Operation::WIRE_OR, {Operand::gnd(), failed}));
	Operand parent = ops.pushExpr(Operation(Operation::WIRE_XOR, {left, right}));
	vector<Operand> roots = {parent, failed};
	auto results = checkTypes(ops, roots, {{Signature::TERM, 7}});
	ASSERT_EQ(results.size(), roots.size());
	EXPECT_TRUE(results[0].empty());
	EXPECT_TRUE(results[1].empty());
	EXPECT_FALSE(is_clean());
	flag_errors(-1);
	EXPECT_TRUE(is_clean());
}

TEST(RootTyping, FoldsNestedConstantsIntoTheExpressionRoot) {
	Expression expr;
	Operand literal = expr.pushExpr(Operation(Operand::boolOf(false)));
	Operand inverted = expr.pushExpr(Operation(Operation::BOOLEAN_NOT, {literal}));
	Operand valid = expr.pushExpr(Operation(Operation::VALIDITY, {inverted}));
	expr.top = expr.pushExpr(Operation(Operation::WIRE_NOT, {valid}));
	EXPECT_TRUE(checkTypes(expr, {}) == Signature(Signature::WIRE));
	EXPECT_TRUE(expr.top == Operand::gnd());
	EXPECT_EQ(expr.size(), 0u);
	EXPECT_TRUE(checkTypes(expr, {}) == Signature(Signature::WIRE));
	EXPECT_TRUE(is_clean());
}

TEST(RootTyping, KeepsFoldedDependenciesOfUncheckedOperations) {
	SimpleOperationSet ops;
	Operand literal = ops.pushExpr(Operation(Operand::boolOf(true)));
	Operand child = ops.pushExpr(Operation(Operation::BOOLEAN_NOT, {literal}));
	Operand outside = ops.pushExpr(Operation(child));
	vector<Operand> roots = {child};
	EXPECT_TRUE(checkTypes(ops, roots, {}).front() == Signature(Signature::BOOL));
	EXPECT_TRUE(roots.front() == Operand::boolOf(false));
	ASSERT_NE(ops.getExpr(outside.index), nullptr);
	EXPECT_TRUE(ops.getExpr(outside.index)->operands.front() == child);
	ASSERT_NE(ops.getExpr(child.index), nullptr);
	EXPECT_TRUE(ops.getExpr(child.index)->operands.front() == Operand::boolOf(true));
	EXPECT_TRUE(areSame(evaluate(ops, outside, State()).val, Value::boolOf(false)));
	EXPECT_TRUE(is_clean());
}

TEST(RootTyping, RejectsInvalidConstantsBeforeFoldingAndStillRemapsValidRoots) {
	SimpleOperationSet ops;
	Operand number = ops.pushExpr(Operation(Operand::intOf(1)));
	Operand invalid = ops.pushExpr(Operation(Operation::BOOLEAN_AND, {Operand::boolOf(true), number}));
	Operand valid = ops.pushExpr(Operation(Operation::WIRE_XOR, {Operand::vdd(), Operand::gnd()}));
	vector<Operand> roots = {valid, invalid, number, valid};
	auto results = checkTypes(ops, roots, {});
	ASSERT_EQ(results.size(), 4u);
	EXPECT_TRUE(results[1].empty());
	EXPECT_FALSE(is_clean());
	flag_errors(-1);
	EXPECT_TRUE(is_clean());
	EXPECT_TRUE(roots[0] == Operand::vdd());
	EXPECT_TRUE(roots[1] == invalid);
	EXPECT_TRUE(roots[2] == Operand::intOf(1));
	EXPECT_TRUE(roots[3] == roots[0]);
	ASSERT_NE(ops.getExpr(invalid.index), nullptr);
	EXPECT_NE(ops.getExpr(number.index), nullptr);
}

TEST(RootTyping, TraversesIdentityChainsWithoutChangingTheExpression) {
	Expression expr;
	Operand inner = expr.pushExpr(Operation(Operand::varOf(0)));
	expr.top = expr.pushExpr(Operation(inner));
	Operand original = expr.top;
	for (Signature input : {Signature(Signature::TYPE, 7, {2, 0}), Signature(Signature::TERM, 9)}) {
		EXPECT_TRUE(checkTypes(expr, {input}) == input);
		EXPECT_TRUE(expr.top == original);
		EXPECT_TRUE(expr.getExpr(original.index)->operands.front() == inner);
	}
	EXPECT_TRUE(is_clean());
}

TEST(RootTyping, ChecksOnlyReachableOperationsInDependencyOrder) {
	SimpleOperationSet operations;
	operations.pushExpr(Operation(Operand::varOf(99)));
	Operand outer = operations.pushExpr(Operation(Operand::exprOf(2)));
	Operand shared = operations.pushExpr(Operation(Operand::realOf(2.5)));
	ASSERT_EQ(shared.index, 2u);
	Operand other = operations.pushExpr(Operation(shared));
	vector<Operand> roots = {outer, shared, Operand::vdd(), other, outer};
	for (int pass = 0; pass < 2; ++pass) {
		auto results = checkTypes(operations, roots, {});
		ASSERT_EQ(results.size(), roots.size());
		for (size_t i = 0; i < roots.size(); ++i) {
			EXPECT_TRUE(results[i] == Signature(i == 2 ? Signature::WIRE : Signature::REAL));
		}
		std::reverse(roots.begin(), roots.end());
	}
	EXPECT_TRUE(is_clean());
}

TEST(RootTyping, ReportsSharedFailureOnceAndChecksIndependentRoots) {
	SimpleOperationSet operations;
	Operand failed = operations.pushExpr(Operation(Operand::varOf(0)));
	Operand parent = operations.pushExpr(Operation(failed));
	Operand valid = operations.pushExpr(Operation(Operand::boolOf(true)));
	vector<Operand> roots = {failed, parent, valid, failed};
	auto results = checkTypes(operations, roots, {});
	ASSERT_EQ(results.size(), roots.size());
	EXPECT_TRUE(results[0].empty());
	EXPECT_TRUE(results[1].empty());
	EXPECT_TRUE(results[2] == Signature(Signature::BOOL));
	EXPECT_TRUE(results[3].empty());
	EXPECT_FALSE(is_clean());
	flag_internal(-1);
	EXPECT_TRUE(is_clean());
}

TEST(RootTyping, RejectsMissingAndCyclicDependencies) {
	SimpleOperationSet operations;
	Operand cycle = operations.pushExpr(Operation(Operand::exprOf(0)));
	Operand missing = operations.pushExpr(Operation(Operand::exprOf(2)));
	vector<Operand> roots = {cycle, missing};
	auto results = checkTypes(operations, roots, {});
	ASSERT_EQ(results.size(), roots.size());
	EXPECT_TRUE(results[0].empty());
	EXPECT_TRUE(results[1].empty());
	EXPECT_FALSE(is_clean());
	flag_internal(-2);
	EXPECT_TRUE(is_clean());
}

TEST(RootTyping, PreservesUidSignaturesAndRepeatedRootOrder) {
	vector<Signature> variables = {{Signature::TYPE, 17, {4, 0}}, {Signature::TERM, 3}};
	Expression variable = Expression::varOf(1);
	EXPECT_TRUE(checkTypes(variable, variables) == variables[1]);
	EXPECT_TRUE(variable.top == Operand::varOf(1));
	SimpleOperationSet operations;
	vector<Operand> roots = {variable.top, Operand::intOf(7), Operand::varOf(0), variable.top};
	auto original = roots;
	auto results = checkTypes(operations, roots, variables);
	ASSERT_EQ(results.size(), roots.size());
	EXPECT_TRUE(results[0] == variables[1]);
	EXPECT_TRUE(results[1] == Signature(Signature::INTEGER));
	EXPECT_TRUE(results[2] == variables[0]);
	EXPECT_TRUE(results[3] == variables[1]);
	EXPECT_TRUE(roots == original);
	EXPECT_EQ(operations.size(), 0u);
	roots.clear();
	EXPECT_TRUE(checkTypes(operations, roots, variables).empty());
	EXPECT_TRUE(is_clean());
}

TEST(RootTyping, ReportsInvalidVariablesAndContinuesCheckingRoots) {
	vector<Signature> variables = {{Signature::UNKNOWN}, {Signature::BOOL}, {Signature::TYPE, 7}};
	SimpleOperationSet operations;
	vector<Operand> roots = {Operand::varOf(3), Operand::varOf(0), Operand::varOf(2),
		Operand::varOf(1), Operand::vdd()};
	auto results = checkTypes(operations, roots, variables);
	ASSERT_EQ(results.size(), roots.size());
	EXPECT_TRUE(results[0].empty());
	EXPECT_TRUE(results[1].empty());
	EXPECT_TRUE(results[2] == variables[2]);
	EXPECT_TRUE(results[3].empty());
	EXPECT_TRUE(results[4] == Signature(Signature::WIRE));
	EXPECT_FALSE(is_clean());
	flag_internal(-3);
	EXPECT_TRUE(is_clean());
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

TEST_F(ArithmeticType, ValidityAndWireNotProduceOneWire) {
	for (Signature input : {wireSignature().evaluateConst(*this), boolSignature().evaluateConst(*this),
			fixedSignature(8).evaluateConst(*this), SignatureTemplate("Point").evaluateConst(*this)}) {
		expectSignature(isValid(input, *this), "wire");
		expectSignature(wireNot(input, *this), "wire");
		input.bounds = {4};
		expectSignature(isValid(input, *this), "wire");
		expectSignature(wireNot(input, *this), "wire");
		input.bounds = {2, 0};
		expectSignature(isValid(input, *this), "wire");
		expectSignature(wireNot(input, *this), "wire");
	}
	EXPECT_TRUE(is_clean());
}

using Gate = Signature (*)(vector<Signature>, TypeSet);
const Gate wireGates[] = {wireAnd, wireOr, wireXor};
const Gate booleanGates[] = {booleanAnd, booleanOr, booleanXor};

struct BooleanTyping : ArithmeticType {
	int boolId = 42;
	int wireId = 43;

	Signature resolveType(string name, vector<Value> params) {
		if (name == "bool" and params.empty()) {
			return Signature(Signature::BOOL, boolId);
		}
		if (name == "wire" and params.empty()) {
			return Signature(Signature::WIRE, wireId);
		}
		return ArithmeticType::resolveType(name, params);
	}

	void expectFailure(Signature result, bool compilerError) {
		EXPECT_TRUE(result.empty());
		EXPECT_FALSE(is_clean());
		if (compilerError) {
			flag_errors(-1);
		} else {
			flag_internal(-1);
		}
		EXPECT_TRUE(is_clean());
	}
};

struct CastRegistry : BooleanTyping {
	const Signature small{Signature::TYPE, 70}, large{Signature::TYPE, 71};
	int outputCount = 1;
	int selections = 0;

	Signature resolveType(string name, vector<Value> params) {
		if (params.empty() and name == "int") {
			return Signature(Signature::INTEGER, 73);
		}
		if (params.empty() and (name == "real" or name == "Decimal")) {
			return Signature(Signature::REAL, 74);
		}
		if (name == "Byte" and params.empty()) {
			return numeric(Signature::INTEGER, 8, 0, 2, false, 72);
		}
		if (name == "Buffer" and params.size() == 1) {
			return params[0].ival == 8 ? small : params[0].ival == 16 ? large : Signature(Signature::UNKNOWN);
		}
		return BooleanTyping::resolveType(name, params);
	}

	int resolveTerm(Signature receiver, string name, vector<Value> params, vector<Signature> args) {
		++selections;
		if (args.size() != 1) {
			return -1;
		}
		if (name == "wire" and receiver.id == wireId and params.empty() and args[0] == small) {
			return 103;
		}
		if (name != "Buffer" or params.size() != 1 or resolveType(name, params).id != receiver.id) {
			return -1;
		}
		if (args[0] == Signature(Signature::INTEGER)) {
			return receiver == small ? 100 : 101;
		}
		if (args[0] == large) {
			return 102;
		}
		if (args[0] == Signature(Signature::BOOL)) {
			return 104;
		}
		return -1;
	}

	vector<Signature> termOutputs(int id) const {
		if (id == 103) {
			return {Signature(Signature::WIRE, wireId)};
		}
		return vector<Signature>(outputCount, id == 101 or id == 104 ? large : small);
	}

	bool isConstExpr(int id) const { return id == 100; }
};

struct ConstructorCaller {
	vector<int> calls;

	Value evaluateCallConstExpr(int id, vector<Value> args) {
		calls.push_back(id);
		EXPECT_EQ(args.size(), 1u);
		return Value::structOf("Buffer", args, 70);
	}

	ValRef evaluateCall(int id, vector<ValRef> args) {
		calls.push_back(id);
		EXPECT_EQ(args.size(), 1u);
		if (id == 103) {
			return Value::vdd();
		}
		return Value::structOf("Buffer", {args.at(0).val}, id == 101 ? 71 : 70);
	}
};

TEST_F(CastRegistry, PreservesTemplateBoundaryDuringCleanup) {
	Expression expr = cast("Buffer", Expression::intOf(3), {Expression::intOf(8), Expression::intOf(2)});
	expr.tidy();
	ASSERT_TRUE(expr.top.isExpr());
	const Operation *op = expr.getExpr(expr.top.index);
	ASSERT_NE(op, nullptr);
	EXPECT_EQ(op->numParams, 2u);
	EXPECT_EQ(op->format({"Buffer", "8", "2", "3"}), "(Buffer<8,2>)3");
}

TEST(OperationLayout, SeparatesTemplateArgumentsFromRuntimeInputs) {
	Operand label = Value::labelOf("Buffer");
	Operand source = Operand::varOf(0);
	Operand type = Value::typeOf("Buffer", 70);
	Operand term = Value::termOf("Buffer", 102);
	for (auto func : {Operation::CALL, Operation::MEMBER_CALL, Operation::CAST}) {
		Operation op(func, {label, Value::intOf(8), source});
		op.numParams = 1;
		EXPECT_EQ(op.isCall(), func != Operation::CAST);
		EXPECT_FALSE(op.isConstructor());
		EXPECT_FALSE(op.isIntrinsicCast());
		EXPECT_EQ(op.argumentOffset(), 2u);
	}

	Operation call(Operation::CALL, {term});
	EXPECT_TRUE(call.isCall());
	EXPECT_EQ(call.argumentOffset(), call.operands.size());
	Operation member(Operation::MEMBER_CALL, {term, source});
	EXPECT_TRUE(member.isCall());
	EXPECT_EQ(member.argumentOffset(), 1u);

	Operation intrinsic(Operation::CAST, {type, source});
	EXPECT_FALSE(intrinsic.isCall());
	EXPECT_TRUE(intrinsic.isIntrinsicCast());
	EXPECT_FALSE(intrinsic.isConstructor());
	EXPECT_EQ(intrinsic.argumentOffset(), 1u);

	Operation constructor(Operation::CAST, {type, term, source});
	EXPECT_FALSE(constructor.isCall());
	EXPECT_FALSE(constructor.isIntrinsicCast());
	EXPECT_TRUE(constructor.isConstructor());
	EXPECT_EQ(constructor.argumentOffset(), 2u);
	EXPECT_EQ(Operation(source).argumentOffset(), 0u);
}

TEST(OperationLayout, ReadsOnlyResolvedTermIdsWithoutDiagnostics) {
	Operand source = Operand::varOf(0);
	Operand type = Value::typeOf("Buffer", 70);
	Operand term = Value::termOf("Buffer", 102);
	EXPECT_EQ(Operation(Operation::CALL, {Value::termOf("f", 0)}).termId(), 0);
	EXPECT_EQ(Operation(Operation::MEMBER_CALL, {term, source}).termId(), 102);
	EXPECT_EQ(Operation(Operation::CAST, {type, term, source}).termId(), 102);

	Operation pending(Operation::CAST, {Value::labelOf("Buffer"), term, source});
	pending.numParams = 1;
	EXPECT_EQ(pending.termId(), -1);
	EXPECT_EQ(Operation(Operation::CALL, vector<Operand>{}).termId(), -1);
	EXPECT_EQ(Operation(Operation::CALL, {Value::termOf("f")}).termId(), -1);
	EXPECT_EQ(Operation(Operation::MEMBER_CALL, {Value::labelOf("f"), source}).termId(), -1);
	EXPECT_EQ(Operation(Operation::CAST, {type, source}).termId(), -1);
	EXPECT_EQ(Operation(Operation::CAST, {type, type, source}).termId(), -1);
	EXPECT_EQ(Operation(term).termId(), -1);
	EXPECT_TRUE(is_clean());
}

TEST_F(CastRegistry, ResolvesAndExecutesConstructorById) {
	ConstructorCaller caller;
	Expression width = Expression::intOf(4) + Expression::intOf(4);
	Expression expr = cast("Buffer", Expression::varOf(0), {width});
	ASSERT_EQ(expr.getExpr(expr.top.index)->numParams, 1u);
	ASSERT_TRUE(checkTypes(expr, {large}, *this) == small);
	expr.tidy();
	ASSERT_TRUE(checkTypes(expr, {large}, *this) == small);
	EXPECT_EQ(selections, 1);
	const Operation *op = expr.getExpr(expr.top.index);
	ASSERT_NE(op, nullptr);
	EXPECT_EQ(op->func, Operation::CAST);
	EXPECT_EQ(op->numParams, 0u);
	ASSERT_EQ(op->operands.size(), 3u);
	EXPECT_TRUE(op->operands[0].cnst.signature == small);
	EXPECT_TRUE(op->operands[1].cnst.signature == Signature(Signature::TERM, 102));
	EXPECT_TRUE(op->operands[2] == Operand::varOf(0));
	State inputs(0, Value::structOf("Buffer", {}, large.id));
	Value result = evaluate(expr, expr.top, inputs, TypeSet(), caller).val;
	ASSERT_EQ(result.arr.size(), 1u);
	EXPECT_EQ(result.arr[0].signature.id, large.id);
	EXPECT_EQ(caller.calls, vector<int>({102}));
	EXPECT_TRUE(is_clean());
}

TEST_F(CastRegistry, UsesSpecializationEligibilityAndFoldsOnlyWithCaller) {
	ConstructorCaller caller;
	Expression expr = cast("Buffer", Expression::intOf(3), {Expression::intOf(8)});
	expr.tidy();
	EXPECT_FALSE(expr.isConstant(*this));
	ASSERT_TRUE(checkTypes(expr, {}, *this) == small);
	EXPECT_TRUE(expr.isConstant(*this));
	EXPECT_EQ(evaluateConstExpr(expr, expr.top, *this, caller).type, Value::STRUCT);
	ASSERT_TRUE(checkTypes(expr, {}, *this, caller) == small);
	ASSERT_TRUE(expr.top.isConst());
	EXPECT_TRUE(expr.top.cnst.signature == small);
	ASSERT_EQ(expr.top.cnst.arr.size(), 1u);
	expectInteger(expr.top.cnst.arr.front(), 3);

	Expression runtime = cast("Buffer", Expression::intOf(3), {Expression::intOf(16)});
	ASSERT_TRUE(checkTypes(runtime, {}, *this, caller) == large);
	EXPECT_FALSE(runtime.isConstant(*this));
	EXPECT_TRUE(runtime.top.isExpr());
	EXPECT_EQ(evaluate(runtime, runtime.top, State(), TypeSet(), caller).val.type, Value::STRUCT);
	EXPECT_EQ(caller.calls, vector<int>({100, 100, 101}));
	EXPECT_TRUE(is_clean());
}

TEST_F(CastRegistry, UserDataToWireRequiresConstructorAndIdentityDoesNot) {
	ConstructorCaller caller;
	Expression expr = cast("wire", Expression::varOf(0));
	ASSERT_TRUE(checkTypes(expr, {small}, *this) == Signature(Signature::WIRE, wireId));
	State inputs(0, Value::structOf("Buffer", {}, small.id));
	EXPECT_TRUE(sameData(evaluate(expr, expr.top, inputs, TypeSet(), caller).val, Value::vdd()));
	EXPECT_EQ(caller.calls, vector<int>({103}));
	Expression same = cast("Buffer", Expression::varOf(0), {Expression::intOf(8)});
	ASSERT_TRUE(checkTypes(same, {small}, *this) == small);
	EXPECT_TRUE(same.top == Operand::varOf(0));
	EXPECT_EQ(selections, 1);
	EXPECT_TRUE(is_clean());
}

TEST_F(CastRegistry, ConstructorRequiresOneOutput) {
	for (int count : {0, 2}) {
		outputCount = count;
		Expression expr = cast("Buffer", Expression::intOf(1), {Expression::intOf(8)});
		EXPECT_TRUE(checkTypes(expr, {}, *this).empty());
		EXPECT_FALSE(is_clean());
		flag_errors(-1);
		ASSERT_TRUE(is_clean());
	}
}

TEST_F(CastRegistry, BuiltinCastsDoNotSelectConstructors) {
	Signature flag(Signature::BOOL, boolId);
	Expression constant = cast("bool", Expression::intOf(1));
	ASSERT_TRUE(checkTypes(constant, {}, *this) == flag);
	ASSERT_TRUE(constant.top.isConst());
	EXPECT_TRUE(constant.top.cnst.signature == flag);
	EXPECT_TRUE(sameData(constant.top.cnst, Value::boolOf(true)));
	Expression runtime = cast("bool", Expression::varOf(0));
	ASSERT_TRUE(checkTypes(runtime, {Signature(Signature::REAL, Fixed)}, *this) == flag);
	EXPECT_TRUE(sameData(evaluate(runtime, runtime.top, State(0, Value::intOf(0))).val, Value::boolOf(false)));
	EXPECT_EQ(selections, 0);
	EXPECT_TRUE(is_clean());
}

TEST_F(CastRegistry, ExplicitNumericCastsFoldAndExecuteSilently) {
	auto check = [&](string name, vector<Expression> params, Value input, Value expected) {
		Expression constant = cast(name, Expression(input), params);
		Expression runtime = cast(name, Expression::varOf(0), params);
		testing::internal::CaptureStdout();
		Signature folded = checkTypes(constant, {}, *this);
		Signature target = checkTypes(runtime, {sample(Real)}, *this);
		string diagnostics = testing::internal::GetCapturedStdout();
		EXPECT_TRUE(diagnostics.empty()) << diagnostics;
		ASSERT_TRUE(folded.isConcrete());
		ASSERT_TRUE(constant.top.isConst());
		EXPECT_TRUE(constant.top.cnst.signature == folded);
		EXPECT_TRUE(sameData(constant.top.cnst, expected));
		ASSERT_TRUE(runtime.top.isExpr());
		ASSERT_TRUE(target.isConcrete());
		EXPECT_TRUE(checkTypes(runtime, {sample(Real)}, *this) == target);
		EXPECT_TRUE(checkTypes(constant, {}) == folded);
		testing::internal::CaptureStdout();
		Value result = evaluate(runtime, runtime.top, State(0, input)).val;
		diagnostics = testing::internal::GetCapturedStdout();
		EXPECT_TRUE(diagnostics.empty()) << diagnostics;
		EXPECT_TRUE(sameData(result, expected));
	};
	Expression width = Expression::intOf(8);
	Expression offset = Expression::intOf(-1);
	check("fixed", {width}, 1.75, 1.0);
	check("fixed", {width, offset}, -1.75, -2.0);
	check("fixed", {width}, 128, -128);
	check("ufixed", {width}, -1, 255);
	check("fixed", {width, offset, Expression::intOf(10)}, 1.25, 1.2);
	check("Byte", {}, -1.25, 254);
	EXPECT_EQ(selections, 0);
	EXPECT_TRUE(is_clean());
}

TEST_F(CastRegistry, NumericEncodingRequirementsIgnoreSpelling) {
	for (string name : {"int", "real", "Decimal"}) {
		Expression expr = cast(name, Expression::intOf(1));
		expectFailure(checkTypes(expr, {}, *this), false);
	}
	EXPECT_EQ(selections, 0);
}

TEST_F(CastRegistry, RejectsMissingOverloadWrongResultAndInvalidParameters) {
	for (Expression expr : {cast("Buffer", Expression::realOf(1.0), {Expression::intOf(8)}),
			cast("Buffer", Expression::boolOf(true), {Expression::intOf(8)}),
			cast("Buffer", Expression::intOf(1), {Expression::varOf(0)}),
			cast("Buffer", Expression::intOf(1), {Expression::intOf(0)})}) {
		EXPECT_TRUE(checkTypes(expr, {small}, *this).empty());
		EXPECT_FALSE(is_clean());
		flag_errors(-1);
		ASSERT_TRUE(is_clean());
	}
	EXPECT_EQ(selections, 2);
}

TEST_F(BooleanTyping, ExplicitScalarCastsPreserveTarget) {
	for (auto to : {Signature::INTEGER, Signature::REAL, Signature::BOOL, Signature::WIRE}) {
		for (auto from : {Signature::INTEGER, Signature::REAL, Signature::BOOL, Signature::WIRE}) {
			EXPECT_TRUE(cast(Signature(to), Signature(from), TypeSet()) == Signature(to));
		}
	}
	Signature narrow = fixedSignature(8).evaluateConst(*this);
	Signature wide = fixedSignature(16).evaluateConst(*this);
	Signature flag(Signature::BOOL, boolId);
	Signature wire(Signature::WIRE, wireId);
	for (Signature target : {narrow, wide, flag, wire}) {
		for (Signature source : {wide, narrow, flag, wire, Signature(Signature::INTEGER)}) {
			EXPECT_TRUE(cast(target, source, *this) == target);
		}
	}
	EXPECT_TRUE(cast(Signature(Signature::INTEGER), wide, *this) == Signature(Signature::INTEGER));
	expectFailure(bindConstant(Signature(Signature::INTEGER), flag, *this), true);
	expectFailure(bindConstant(Signature(Signature::WIRE), flag, *this), true);
	EXPECT_TRUE(is_clean());
}

TEST_F(BooleanTyping, AggregateCastsPreserveIdentityOrTakeValidity) {
	Signature point = SignatureTemplate("Point").evaluateConst(*this);
	Signature matrix(Signature::TYPE, point.id, {2, 0});
	Signature wire(Signature::WIRE, wireId);
	Signature flag(Signature::BOOL, boolId);
	for (Signature data : {point, matrix}) {
		EXPECT_TRUE(cast(data, data, TypeSet()) == data);
		EXPECT_TRUE(cast(wire, data, *this) == wire);
		expectFailure(cast(flag, data, *this), true);
		expectFailure(cast(data, flag, *this), true);
	}
	expectFailure(cast(matrix, Signature(Signature::TYPE, point.id, {0, 2}), *this), true);
	EXPECT_TRUE(is_clean());
}

TEST_F(BooleanTyping, CastDistinguishesInvalidOperandsFromMissingTypeInformation) {
	Signature flag(Signature::BOOL, boolId);
	Signature term(Signature::TERM, boolId);
	Signature unknown(Signature::UNKNOWN);
	expectFailure(cast(term, term, *this), true);
	expectFailure(cast(term, flag, *this), true);
	expectFailure(cast(Signature(Signature::WIRE), term, *this), true);
	expectFailure(cast(unknown, flag, *this), false);
	expectFailure(cast(flag, unknown, *this), false);
	EXPECT_TRUE(cast(flag, Signature(Signature::INTEGER), TypeSet()) == flag);
	expectFailure(cast(flag, Signature(Signature::TYPE, 999), *this), true);
}

TEST(ConstantTyping, CommonTypeForEveryOrderedPair) {
	using K = Signature::Kind;
	const K kinds[] = {K::INTEGER, K::REAL, K::BOOL, K::WIRE};
	const K expected[4][4] = {
		{K::INTEGER, K::UNKNOWN, K::UNKNOWN, K::UNKNOWN},
		{K::UNKNOWN, K::REAL, K::UNKNOWN, K::UNKNOWN},
		{K::UNKNOWN, K::UNKNOWN, K::BOOL, K::UNKNOWN},
		{K::UNKNOWN, K::UNKNOWN, K::UNKNOWN, K::WIRE}
	};
	for (size_t i = 0; i < 4; ++i) {
		for (size_t j = 0; j < 4; ++j) {
			SCOPED_TRACE(testing::Message() << "row " << i << ", column " << j);
			Signature result = commonType(Signature(kinds[i]), Signature(kinds[j]));
			if (expected[i][j] == K::UNKNOWN) {
				EXPECT_TRUE(result.empty());
				EXPECT_FALSE(is_clean());
				flag_errors(-1);
			} else {
				EXPECT_TRUE(result == Signature(expected[i][j]));
			}
			ASSERT_TRUE(is_clean());
		}
	}
}

TEST(ConstantTyping, CommonTypeRequiresUnconstrainedScalars) {
	Signature integer(Signature::INTEGER);
	for (Signature other : {Signature(Signature::UNKNOWN), Signature(Signature::TYPE, 0),
			Signature(Signature::TERM, 0), Signature(Signature::INTEGER, -1, {2})}) {
		EXPECT_TRUE(commonType(integer, other).empty());
		EXPECT_FALSE(is_clean());
		flag_internal(-1);
		ASSERT_TRUE(is_clean());
	}
}

TEST_F(ArithmeticType, NumericLiteralsKeepTheirKindWithoutLookup) {
	for (Value value : {Value::intOf(1), Value::gnd(Value::INT), Value::U(Value::INT), Value::X(Value::INT)}) {
		EXPECT_TRUE(scalarLiteral(value) == Signature(Signature::INTEGER));
	}
	for (Value value : {Value::realOf(1.0), Value::realOf(1.5), Value::gnd(Value::REAL),
			Value::U(Value::REAL), Value::X(Value::REAL)}) {
		EXPECT_TRUE(scalarLiteral(value) == Signature(Signature::REAL));
	}
	EXPECT_TRUE(lookups.empty());
	EXPECT_TRUE(is_clean());
}

TEST_F(ArithmeticType, BooleanAndWireLiteralsAreUnconstrained) {
	for (Value value : {Value::boolOf(false), Value::boolOf(true), Value::gnd(Value::BOOL),
			Value::U(Value::BOOL), Value::X(Value::BOOL)}) {
		EXPECT_TRUE(scalarLiteral(value) == Signature(Signature::BOOL));
	}
	for (Value value : {Value::vdd(), Value::gnd(), Value::U(), Value::X()}) {
		EXPECT_TRUE(scalarLiteral(value) == Signature(Signature::WIRE));
	}
	EXPECT_TRUE(is_clean());
}

TEST_F(ArithmeticType, BooleanAndWireDeclarationsResolveIndependentlyOfLiterals) {
	for (Value value : {Value::boolOf(true), Value::vdd()}) {
		SignatureTemplate declaration = value.type == Value::BOOL ? boolSignature() : wireSignature();
		Signature literal = scalarLiteral(value);
		Signature scalar = declaration.evaluateConst(*this);
		expectSignature(scalar, declaration.name);
		EXPECT_TRUE(scalar != literal);
		declaration.bounds.push_back(Expression::intOf(2));
		Signature pair = declaration.evaluate(State(), *this, Caller());
		expectSignature(pair, declaration.name, {}, {2});
		EXPECT_TRUE(arithmetic::index(pair) != literal);
	}
	EXPECT_TRUE(is_clean());
}

TEST_F(BooleanTyping, ScalarLiteralReportsUnsupportedKinds) {
	expectFailure(scalarLiteral(Value::undef()), false);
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

TEST_F(BooleanTyping, BooleanDispatchChecksArityAndConstantKinds) {
	Signature flag(Signature::BOOL);
	for (auto func : {Operation::BOOLEAN_NOT, Operation::BOOLEAN_AND,
			Operation::BOOLEAN_OR, Operation::BOOLEAN_XOR}) {
		expectFailure(Operation::getSignature(func, {}), false);
		EXPECT_TRUE(Operation::getSignature(func, {flag}) == flag);
		for (auto kind : {Signature::WIRE, Signature::INTEGER, Signature::REAL}) {
			expectFailure(Operation::getSignature(func, {Signature(kind)}), true);
		}
		if (func == Operation::BOOLEAN_NOT) {
			expectFailure(Operation::getSignature(func, {flag, flag}), false);
		} else {
			EXPECT_TRUE(Operation::getSignature(func, {flag, flag, flag}) == flag);
		}
	}
	EXPECT_TRUE(is_clean());
}

TEST_F(BooleanTyping, TraversesBooleanGatesWithMixedAndConstantInputs) {
	SimpleOperationSet ops;
	Operand literal = Operand::boolOf(true);
	Operand constants = ops.pushExpr(Operation(Operation::BOOLEAN_AND, {literal, Operand::boolOf(false)}));
	Operand mixed = ops.pushExpr(Operation(Operation::BOOLEAN_OR, {constants, Operand::varOf(0)}));
	Operand inverted = ops.pushExpr(Operation(Operation::BOOLEAN_NOT, {mixed}));
	Operand result = ops.pushExpr(Operation(Operation::BOOLEAN_XOR, {inverted, mixed, literal}));
	vector<Operand> roots = {result, inverted, mixed, constants};
	Signature flag(Signature::BOOL, boolId);
	auto signatures = arithmetic::checkTypes(ops, roots, {flag}, *this);
	ASSERT_EQ(signatures.size(), roots.size());
	EXPECT_TRUE(signatures[0] == flag);
	EXPECT_TRUE(signatures[1] == flag);
	EXPECT_TRUE(signatures[2] == flag);
	EXPECT_TRUE(signatures[3] == Signature(Signature::BOOL));
	EXPECT_TRUE(roots[3] == Operand::boolOf(false));
	EXPECT_EQ(ops.getExpr(constants.index), nullptr);
	ASSERT_NE(ops.getExpr(mixed.index), nullptr);
	EXPECT_TRUE(ops.getExpr(mixed.index)->operands[0] == roots[3]);
	EXPECT_TRUE(ops.getExpr(mixed.index)->operands[1] == Operand::varOf(0));
	EXPECT_TRUE(arithmetic::checkTypes(ops, roots, {flag}, *this) == signatures);
	EXPECT_TRUE(is_clean());
}

TEST_F(BooleanTyping, RejectsSharedWireInputWithoutRepeatingDiagnostics) {
	SimpleOperationSet ops;
	Operand wire = ops.pushExpr(Operation(Operation::VALIDITY, {Operand::varOf(0)}));
	Operand invalid = ops.pushExpr(Operation(Operation::BOOLEAN_NOT, {wire}));
	Operand parent = ops.pushExpr(Operation(Operation::BOOLEAN_AND, {invalid, Operand::boolOf(true)}));
	vector<Operand> roots = {parent, invalid, wire};
	auto signatures = arithmetic::checkTypes(ops, roots, {{Signature::BOOL, boolId}}, *this);
	ASSERT_EQ(signatures.size(), roots.size());
	EXPECT_TRUE(signatures[0].empty());
	expectFailure(signatures[1], true);
	EXPECT_TRUE(signatures[2] == Signature(Signature::WIRE, wireId));
}

TEST_F(BooleanTyping, ConstantGatesInferBoolWithoutRegistry) {
	Signature flag(Signature::BOOL);
	EXPECT_TRUE(booleanNot(flag, TypeSet()) == flag);
	for (Gate gate : booleanGates) {
		EXPECT_TRUE(gate({flag}, TypeSet()) == flag);
		EXPECT_TRUE(gate({flag, flag}, TypeSet()) == flag);
		EXPECT_TRUE(gate({flag, flag, flag}, TypeSet()) == flag);
	}
	EXPECT_TRUE(is_clean());
}

TEST_F(BooleanTyping, ConstantGatesRequireOnlyScalarBooleanConstants) {
	Signature flag(Signature::BOOL);
	for (Signature other : {Signature(Signature::WIRE), Signature(Signature::INTEGER),
			Signature(Signature::REAL), Signature(Signature::BOOL, -1, {1})}) {
		expectFailure(booleanNot(other, TypeSet()), true);
		for (Gate gate : booleanGates) {
			expectFailure(gate({flag, other, flag}, TypeSet()), true);
		}
	}
	for (Gate gate : booleanGates) {
		expectFailure(gate({flag, Signature(Signature::UNKNOWN)}, TypeSet()), false);
	}
}

TEST_F(BooleanTyping, MixedGatesInferRegisteredBoolInEitherOrder) {
	Signature literal(Signature::BOOL);
	Signature concrete(Signature::BOOL, boolId);
	for (Gate gate : booleanGates) {
		EXPECT_TRUE(gate({literal, concrete}, *this) == concrete);
		EXPECT_TRUE(gate({concrete, literal}, *this) == concrete);
		EXPECT_TRUE(gate({literal, concrete, literal}, *this) == concrete);
		expectFailure(gate({literal, concrete}, TypeSet()), false);
		for (Signature other : {Signature(Signature::WIRE), Signature(Signature::INTEGER),
				Signature(Signature::REAL), Signature(Signature::BOOL, -1, {1}),
				Signature(Signature::BOOL, boolId + 1)}) {
			expectFailure(gate({literal, other, concrete}, *this), true);
		}
	}
	EXPECT_TRUE(is_clean());
}

TEST_F(BooleanTyping, ReturnsScalarBoolForEveryArity) {
	Signature flag = boolSignature().evaluateConst(*this);
	EXPECT_TRUE(booleanNot(flag, *this) == flag);
	for (Gate gate : booleanGates) {
		EXPECT_TRUE(gate({flag}, *this) == flag);
		EXPECT_TRUE(gate({flag, flag}, *this) == flag);
		EXPECT_TRUE(gate({flag, flag, flag}, *this) == flag);
	}
	EXPECT_TRUE(is_clean());
}

TEST_F(BooleanTyping, RejectsNonBooleanOperandsWithoutConversion) {
	Signature flag = boolSignature().evaluateConst(*this);
	for (Signature other : {wireSignature().evaluateConst(*this), fixedSignature(8).evaluateConst(*this),
			ufixedSignature(16).evaluateConst(*this), SignatureTemplate("Point").evaluateConst(*this),
			Signature(Signature::BOOL, boolId, {4}), Signature(Signature::BOOL, boolId, {0}),
			Signature(Signature::TERM, boolId)}) {
		expectFailure(booleanNot(other, *this), true);
		for (Gate gate : booleanGates) {
			expectFailure(gate({flag, other, flag}, *this), true);
		}
	}
}

TEST_F(BooleanTyping, ReportsMissingInputsAndRegistryAsInternalFailures) {
	Signature unresolved(Signature::UNKNOWN);
	Signature flag(Signature::BOOL, boolId);
	expectFailure(booleanNot(unresolved, *this), false);
	for (Gate gate : booleanGates) {
		expectFailure(gate({}, *this), false);
		expectFailure(gate({flag, unresolved}, *this), false);
	}
	expectFailure(booleanNot(flag, TypeSet()), false);
	boolId = -1;
	expectFailure(booleanNot(flag, *this), false);
}

TEST_F(BooleanTyping, ConstantEqualityInfersBoolWithoutRegistry) {
	using K = Signature::Kind;
	for (auto compare : {arithmetic::equal, arithmetic::notEqual}) {
		for (K lhs : {K::INTEGER, K::REAL, K::BOOL, K::WIRE}) {
			for (K rhs : {K::INTEGER, K::REAL, K::BOOL, K::WIRE}) {
				SCOPED_TRACE(testing::Message() << "lhs " << lhs << ", rhs " << rhs);
				Signature result = compare(Signature(lhs), Signature(rhs), TypeSet());
				if (lhs == rhs) {
					EXPECT_TRUE(result == Signature(K::BOOL));
					EXPECT_TRUE(is_clean());
				} else {
					expectFailure(result, true);
				}
			}
		}
	}
}

TEST_F(BooleanTyping, BindsConstantsOnlyToMatchingRegisteredScalars) {
	Signature flag(Signature::BOOL, boolId);
	Signature wire(Signature::WIRE, wireId);
	Signature literal(Signature::BOOL);
	Signature high(Signature::WIRE);
	EXPECT_TRUE(bindConstant(literal, flag, *this) == flag);
	EXPECT_TRUE(bindConstant(high, wire, *this) == wire);
	expectFailure(bindConstant(literal, wire, *this), true);
	expectFailure(bindConstant(high, flag, *this), true);
	expectFailure(bindConstant(high, Signature(Signature::WIRE, wireId, {1}), *this), true);
	expectFailure(bindConstant(literal, Signature(Signature::TERM, boolId), *this), true);
	expectFailure(bindConstant(literal, Signature(Signature::UNKNOWN), *this), false);
	expectFailure(bindConstant(flag, flag, *this), false);
	expectFailure(bindConstant(literal, flag, TypeSet()), false);
	wireId = -1;
	expectFailure(bindConstant(high, wire, *this), false);
}

TEST_F(BooleanTyping, BindsSeparateLiteralCopiesWithoutMergingThem) {
	Value zero = Value::intOf(0);
	Value a = zero;
	Value b = zero;
	Signature narrow = fixedSignature(8).evaluateConst(*this);
	Signature wide = fixedSignature(16).evaluateConst(*this);
	ASSERT_TRUE(bindConstant(a, narrow, *this) == narrow);
	ASSERT_TRUE(bindConstant(b, wide, *this) == wide);
	EXPECT_TRUE(zero.signature.empty());
	EXPECT_FALSE(areSame(zero, a));
	EXPECT_FALSE(areSame(a, b));
	EXPECT_TRUE(Operand(a).getSignature() == narrow);
	EXPECT_TRUE(Operand(b).getSignature() == wide);
	Expression expr;
	expr.push(Operation::IDENTITY, {Operand(a)});
	Operand first = expr.top;
	expr.push(Operation::IDENTITY, {Operand(b)});
	EXPECT_NE(first.index, expr.top.index);
	EXPECT_TRUE(arithmetic::checkTypes(expr, {}) == wide);
	EXPECT_TRUE(expr.top.isConst());
	EXPECT_TRUE(areSame(expr.top.cnst, b));
	EXPECT_TRUE(is_clean());
	expectFailure(bindConstant(zero, Signature(Signature::BOOL, boolId), *this), true);
	EXPECT_TRUE(zero.signature.empty());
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
	Signature target = fixedSignature(8, -1, 10).evaluateConst(*this);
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
	Signature half = fixedSignature(8, -1).evaluateConst(*this);
	Signature even = fixedSignature(64, 1).evaluateConst(*this);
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
	Signature word = fixedSignature(8).evaluateConst(*this);
	check(word, 127);
	check(word, -128);
	check(word, 128, "overflows");
	check(word, -129, "overflows");
	check(word, 127.25, "loses precision and overflows");
	check(word, -128.25, "loses precision and overflows");
	Signature byte = ufixedSignature(8).evaluateConst(*this);
	check(byte, 255);
	check(byte, 256, "overflows");
	check(byte, -1, "overflows");
	Signature decimal = fixedSignature(3, 0, 10).evaluateConst(*this);
	check(decimal, -500);
	check(decimal, 499);
	check(decimal, -501, "overflows");
	check(decimal, 500, "overflows");
	Signature tenths = ufixedSignature(3, -1, 10).evaluateConst(*this);
	check(tenths, 99.9);
	check(tenths, 100.0, "overflows");
	Signature half = fixedSignature(8, -1).evaluateConst(*this);
	check(half, 63.5);
	check(half, 64, "overflows");
	Signature even = fixedSignature(8, 1).evaluateConst(*this);
	check(even, 254);
	check(even, 255, "loses precision and overflows");
	Signature ternary = fixedSignature(2, 0, 3).evaluateConst(*this);
	check(ternary, -4);
	check(ternary, 4);
	check(ternary, -5, "overflows");
	check(ternary, 5, "overflows");
	Signature wide = fixedSignature(64).evaluateConst(*this);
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
	Signature word = fixedSignature(8).evaluateConst(*this);
	Signature half = fixedSignature(8, -1).evaluateConst(*this);
	SimpleOperationSet ops;
	Operand source = ops.pushExpr(Operation(Operation::ADD, {Operand::realOf(1.0), Operand::realOf(0.5)}));
	Operand array = ops.pushExpr(Operation(Operation::TYPED_ARRAY, {Value::typeOf("fixed", half), source}));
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
	Signature point = SignatureTemplate("Point").evaluateConst(*this);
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

TEST_F(BooleanTyping, NumericEqualityBindsOperandsAndReturnsRegisteredBool) {
	Signature flag(Signature::BOOL, boolId);
	Signature x = fixedSignature(8).evaluateConst(*this);
	Signature y = fixedSignature(16).evaluateConst(*this);
	Signature zero = scalarLiteral(Value::intOf(0));
	EXPECT_TRUE(bindConstant(zero, x, *this) == x);
	EXPECT_TRUE(bindConstant(zero, y, *this) == y);
	for (auto compare : {arithmetic::equal, arithmetic::notEqual}) {
		EXPECT_TRUE(compare(x, zero, *this) == flag);
		EXPECT_TRUE(compare(Signature(Signature::REAL), x, *this) == flag);
		expectFailure(compare(x, y, *this), true);
	}
	EXPECT_TRUE(is_clean());
}

TEST_F(BooleanTyping, MixedEqualityBindsEitherOperandAndReturnsRegisteredBool) {
	Signature flag(Signature::BOOL, boolId);
	Signature wire(Signature::WIRE, wireId);
	for (auto compare : {arithmetic::equal, arithmetic::notEqual}) {
		for (Signature target : {flag, wire}) {
			Signature literal(target.id == boolId ? Signature::BOOL : Signature::WIRE);
			EXPECT_TRUE(compare(target, literal, *this) == flag);
			EXPECT_TRUE(compare(literal, target, *this) == flag);
			expectFailure(compare(target, Signature(Signature::INTEGER), *this), true);
			expectFailure(compare(Signature(Signature::REAL), target, *this), true);
		}
		expectFailure(compare(flag, Signature(Signature::WIRE), *this), true);
		expectFailure(compare(Signature(Signature::BOOL), wire, *this), true);
	}
	EXPECT_TRUE(is_clean());
}

TEST_F(BooleanTyping, EqualityRequiresMatchingDataAndReturnsBool) {
	Signature flag(Signature::BOOL, boolId);
	Signature point = SignatureTemplate("Point").evaluateConst(*this);
	Signature matrix(Signature::TYPE, point.id, {2, 3});
	Signature term(Signature::TERM, point.id);
	for (auto compare : {arithmetic::equal, arithmetic::notEqual}) {
		for (Signature data : {flag, point, matrix, Signature(Signature::TYPE, point.id, {0})}) {
			EXPECT_TRUE(compare(data, data, *this) == flag);
		}
		expectFailure(compare(point, flag, *this), true);
		expectFailure(compare(matrix, Signature(Signature::TYPE, point.id, {3, 2}), *this), true);
		expectFailure(compare(term, term, *this), true);
		expectFailure(compare(Signature(Signature::UNKNOWN), point, *this), false);
		expectFailure(compare(point, Signature(Signature::UNKNOWN), *this), false);
		expectFailure(compare(point, point, TypeSet()), false);
	}
	EXPECT_TRUE(is_clean());
}

TEST_F(BooleanTyping, EqualityRequiresTwoOperands) {
	Signature literal(Signature::INTEGER);
	for (auto op : {Operation::EQUAL, Operation::NOT_EQUAL}) {
		expectFailure(Operation::getSignature(op, {}), false);
		expectFailure(Operation::getSignature(op, {literal}), false);
		expectFailure(Operation::getSignature(op, {literal, literal, literal}), false);
	}
}

TEST(RootTyping, FoldsMatchingNumericEqualityWithoutRegistry) {
	Expression one = Expression::intOf(1);
	for (Expression expr : {one == one, Expression::realOf(2.5) != Expression::realOf(1.0)}) {
		Signature result = checkTypes(expr, {});
		ASSERT_FALSE(result.empty());
		EXPECT_TRUE(result == Signature(Signature::BOOL));
		EXPECT_TRUE(expr.top == Operand::boolOf(true));
		EXPECT_EQ(expr.size(), 0u);
	}
	EXPECT_TRUE(is_clean());
}

TEST(RootTyping, RejectsMixedNumericConstantsBeforeFolding) {
	for (auto op : {Operation::ADD, Operation::SUBTRACT, Operation::MULTIPLY, Operation::INTDIV,
			Operation::INTMOD, Operation::EQUAL, Operation::NOT_EQUAL}) {
		for (bool reverse : {false, true}) {
			SCOPED_TRACE(testing::Message() << "operation " << op << ", reverse " << reverse);
			vector<Operand> args = {Operand::intOf(1), Operand::realOf(1.0)};
			if (reverse) {
				std::swap(args[0], args[1]);
			}
			Expression expr(op, args);
			EXPECT_TRUE(checkTypes(expr, {}).empty());
			EXPECT_TRUE(expr.top.isExpr());
			EXPECT_FALSE(is_clean());
			flag_errors(-1);
			ASSERT_TRUE(is_clean());
		}
	}
}

TEST_F(BooleanTyping, ChecksEqualityWithSharedConstantInEitherTraversalOrder) {
	Signature x = fixedSignature(8).evaluateConst(*this);
	Signature y = fixedSignature(16).evaluateConst(*this);
	Signature flag(Signature::BOOL, boolId);
	for (bool reverse : {false, true}) {
		SimpleOperationSet ops;
		Operand sum = ops.pushExpr(Operation(Operation::ADD, {Operand::intOf(1), Operand::intOf(2)}));
		Operand a = ops.pushExpr(Operation(Operation::EQUAL, {Operand::varOf(0), sum}));
		Operand b = ops.pushExpr(Operation(Operation::NOT_EQUAL, {sum, Operand::varOf(1)}));
		vector<Operand> roots = reverse ? vector<Operand>{b, sum, a} : vector<Operand>{a, sum, b};
		auto results = arithmetic::checkTypes(ops, roots, {x, y}, *this);
		ASSERT_EQ(results.size(), 3u);
		ASSERT_FALSE(results[0].empty());
		ASSERT_FALSE(results[2].empty());
		EXPECT_TRUE(results[0] == flag);
		EXPECT_TRUE(results[2] == flag);
		EXPECT_TRUE(results[1] == Signature(Signature::INTEGER));
		EXPECT_TRUE(roots[1] == Operand::intOf(3));
		EXPECT_EQ(ops.getExpr(sum.index), nullptr);
		ASSERT_NE(ops.getExpr(a.index), nullptr);
		ASSERT_NE(ops.getExpr(b.index), nullptr);
		EXPECT_TRUE(ops.getExpr(a.index)->operands[1].cnst.signature == x);
		EXPECT_TRUE(ops.getExpr(b.index)->operands[0].cnst.signature == y);
		EXPECT_TRUE(arithmetic::checkTypes(ops, roots, {x, y}, *this) == results);
		State inputs(0, Value::realOf(3.0));
		inputs.push_back(Value::intOf(4));
		EXPECT_TRUE(evaluate(ops, a, inputs).val.isTrue());
		EXPECT_TRUE(evaluate(ops, b, inputs).val.isTrue());
	}
	EXPECT_TRUE(is_clean());
}

struct RuntimeBinding : BooleanTyping {
	vector<Signature> termOutputs(int id) const {
		EXPECT_EQ(id, 81);
		return {Signature(Signature::INTEGER)};
	}

	int executions = 0;
	ValRef evaluateCall(int id, vector<ValRef> args) {
		EXPECT_EQ(id, 81);
		EXPECT_TRUE(args.empty());
		++executions;
		return Value::intOf(200);
	}
};

TEST_F(RuntimeBinding, ChecksEachRootUseIndependently) {
	Signature narrow = fixedSignature(8).evaluateConst(*this);
	Signature wide = fixedSignature(16).evaluateConst(*this);
	SimpleOperationSet ops;
	Operand source = ops.pushExpr(Operation(Operation::CALL, {Value::termOf("sample", 81)}));
	vector<Operand> roots = {source, source, source};
	auto inferred = checkTypes(ops, roots, {}, *this);
	EXPECT_TRUE(checkRoot(ops, roots[0], inferred[0], narrow) == narrow);
	EXPECT_TRUE(checkRoot(ops, roots[1], inferred[1], wide) == wide);
	EXPECT_TRUE(roots[2] == source);
	vector<Signature> expected = {narrow, wide, Signature(Signature::INTEGER)};
	EXPECT_TRUE(checkTypes(ops, roots, {}, *this) == expected);
	EXPECT_TRUE(checkRoot(ops, roots[0], narrow, narrow) == narrow);
	ASSERT_EQ(ops.size(), 3u);
	for (int i : {0, 1}) {
		ASSERT_TRUE(roots[i].isExpr());
		EXPECT_TRUE(ops.getExpr(roots[i].index)->operands.back() == source);
		EXPECT_TRUE(sameData(evaluate(ops, roots[i], State(), TypeSet(), *this).val, Value::intOf(i ? 200 : -56)));
	}
	expectFailure(checkRoot(ops, roots[2], inferred[2], {Signature::BOOL, boolId}), true);
	EXPECT_TRUE(roots[2] == source);
	EXPECT_EQ(ops.size(), 3u);
	EXPECT_TRUE(is_clean());
}

TEST_F(RuntimeBinding, BindsLiteralAndPreservesExactReferences) {
	SimpleOperationSet ops;
	Signature fixed = fixedSignature(8).evaluateConst(*this);
	Operand literal = Operand::intOf(3);
	Operand copy = literal;
	EXPECT_TRUE(checkRoot(ops, copy, Signature::INTEGER, fixed) == fixed);
	EXPECT_TRUE(copy.cnst.signature == fixed);
	EXPECT_TRUE(literal.cnst.signature.empty());
	vector<Operand> roots = {copy};
	EXPECT_TRUE(checkTypes(ops, roots, {}).front() == fixed);
	Operand variable = Operand::varOf(0);
	fixed.bounds = {2, 3};
	EXPECT_TRUE(checkRoot(ops, variable, fixed, fixed) == fixed);
	EXPECT_EQ(variable.signature().bounds, fixed.bounds);
	Signature wrong = fixed;
	wrong.bounds = {3, 2};
	expectFailure(checkRoot(ops, variable, fixed, wrong), true);
	expectFailure(checkRoot(ops, variable, Signature::UNKNOWN, fixed), false);
	expectFailure(checkRoot(ops, variable, fixed, Signature::INTEGER), false);
	EXPECT_TRUE(variable == Operand::varOf(0));
	EXPECT_EQ(ops.size(), 0u);
	EXPECT_TRUE(is_clean());
}

TEST_F(RuntimeBinding, ConvertsSharedCallOnlyAtConsumers) {
	Signature narrow = fixedSignature(8).evaluateConst(*this);
	Signature wide = fixedSignature(16).evaluateConst(*this);
	for (bool reverse : {false, true}) {
		SimpleOperationSet ops;
		Operand source = ops.pushExpr(Operation(Operation::CALL, {Value::termOf("sample", 81)}));
		Operand a = ops.pushExpr(Operation(Operation::EQUAL, {source, Operand::varOf(0)}));
		Operand b = ops.pushExpr(Operation(Operation::NOT_EQUAL, {Operand::varOf(1), source}));
		Operand both = ops.pushExpr(Operation(Operation::BOOLEAN_AND, {a, b}));
		Operand array = ops.pushExpr(Operation(Operation::TYPED_ARRAY, {Value::typeOf("fixed", narrow), source, source}));
		vector<Operand> roots = reverse ? vector<Operand>{array, source, both} : vector<Operand>{both, source, array};
		vector<Signature> vars = {narrow, wide};
		auto results = checkTypes(ops, roots, vars, *this);
		EXPECT_TRUE(results[1] == Signature(Signature::INTEGER));
		EXPECT_TRUE(roots[1] == source);
		ASSERT_EQ(ops.size(), 9u);
		auto checkCast = [&](Operand consumer, size_t pos, Signature target) {
			Operand edge = ops.getExpr(consumer.index)->operands.at(pos);
			ASSERT_TRUE(edge.isExpr());
			const Operation *conversion = ops.getExpr(edge.index);
			ASSERT_NE(conversion, nullptr);
			ASSERT_EQ(conversion->func, Operation::CAST);
			ASSERT_EQ(conversion->operands.size(), 2u);
			EXPECT_TRUE(conversion->operands.front().cnst.signature == target);
			EXPECT_TRUE(edge.signature() == target);
			EXPECT_EQ(conversion->operands.back().signature().kind, Signature::INTEGER);
			EXPECT_TRUE(conversion->operands.back().signature().isUnconstrained());
			EXPECT_TRUE(conversion->operands.back() == source);
		};
		checkCast(a, 0, narrow);
		checkCast(b, 1, wide);
		checkCast(array, 1, narrow);
		checkCast(array, 2, narrow);
		EXPECT_TRUE(checkTypes(ops, roots, vars, *this) == results);
		EXPECT_EQ(ops.size(), 9u);
		auto mapping = tidy(ops, roots);
		roots = mapping.map(roots);
		EXPECT_TRUE(checkTypes(ops, roots, vars, *this) == results);
		both = mapping.map(both);
		array = mapping.map(array);
		State inputs(0, Value::intOf(-56));
		inputs.push_back(Value::intOf(-56));
		executions = 0;
		EXPECT_TRUE(evaluate(ops, both, inputs, TypeSet(), *this).val.isTrue());
		EXPECT_EQ(executions, 1);
		EXPECT_TRUE(sameData(evaluate(ops, array, inputs, TypeSet(), *this).val, Value::arrOf({-56, -56})));
		EXPECT_EQ(executions, 2);
	}
	EXPECT_TRUE(is_clean());
}

TEST_F(RuntimeBinding, RejectsIncompatibleUseWithoutInsertingCast) {
	SimpleOperationSet ops;
	Operand source = ops.pushExpr(Operation(Operation::CALL, {Value::termOf("sample", 81)}));
	Operand comparison = ops.pushExpr(Operation(Operation::EQUAL, {source, Operand::varOf(0)}));
	Signature narrow = fixedSignature(8).evaluateConst(*this);
	Operand array = ops.pushExpr(Operation(Operation::TYPED_ARRAY,
		{Value::typeOf("fixed", narrow), source, Operand::varOf(0)}));
	for (Operand consumer : {comparison, array}) {
		vector<Operand> roots = {consumer};
		auto results = checkTypes(ops, roots, {{Signature::BOOL, boolId}}, *this);
		expectFailure(results.front(), true);
		EXPECT_EQ(ops.size(), 3u);
	}
}

TEST_F(BooleanTyping, SharesFoldedValueAcrossArrayAndComparison) {
	Signature narrow = fixedSignature(8).evaluateConst(*this);
	Signature wide = fixedSignature(16).evaluateConst(*this);
	SimpleOperationSet ops;
	Operand sum = ops.pushExpr(Operation(Operation::ADD, {Operand::intOf(1), Operand::intOf(2)}));
	Operand array = ops.pushExpr(Operation(Operation::TYPED_ARRAY, {Value::typeOf("fixed", narrow), sum}));
	Operand comparison = ops.pushExpr(Operation(Operation::NOT_EQUAL, {sum, Operand::varOf(0)}));
	vector<Operand> roots = {array, comparison, sum};
	auto results = arithmetic::checkTypes(ops, roots, {wide}, *this);
	ASSERT_TRUE(roots[0].isConst());
	ASSERT_EQ(roots[0].cnst.arr.size(), 1u);
	EXPECT_TRUE(roots[0].cnst.arr[0].signature == narrow);
	ASSERT_NE(ops.getExpr(comparison.index), nullptr);
	EXPECT_TRUE(ops.getExpr(comparison.index)->operands[0].cnst.signature == wide);
	EXPECT_TRUE(roots[2] == Operand::intOf(3));
	EXPECT_TRUE(roots[2].cnst.signature.empty());
	EXPECT_EQ(roots[2].signature().kind, Signature::INTEGER);
	EXPECT_TRUE(arithmetic::checkTypes(ops, roots, {wide}, *this) == results);
	EXPECT_TRUE(is_clean());
}

TEST_F(BooleanTyping, ChecksEqualityAgainstConcreteData) {
	Signature word = fixedSignature(8).evaluateConst(*this);
	Signature flag(Signature::BOOL, boolId);
	Expression x = Expression::varOf(0);
	for (Expression literal : {Expression::intOf(0), Expression::realOf(1.5)}) {
		Expression expr = x == literal;
		Signature result = arithmetic::checkTypes(expr, {word}, *this);
		ASSERT_FALSE(result.empty());
		EXPECT_TRUE(result == flag);
		ASSERT_TRUE(expr.top.isExpr());
		EXPECT_TRUE(expr.getExpr(expr.top.index)->operands[1].cnst.signature == word);
	}
	Expression bits = arithmetic::array(Expression(Value::typeOf("bool", Signature(Signature::BOOL, boolId))), {Expression::boolOf(true)});
	Expression expr = bits != bits;
	Signature result = arithmetic::checkTypes(expr, {}, *this);
	ASSERT_FALSE(result.empty());
	EXPECT_TRUE(result == flag);
	ASSERT_TRUE(expr.top.isConst());
	EXPECT_TRUE(expr.top.cnst.signature == flag);
	EXPECT_TRUE(sameData(expr.top.cnst, Value::boolOf(false)));
	EXPECT_TRUE(arithmetic::checkTypes(expr, {}) == flag);
	EXPECT_TRUE(is_clean());
}

TEST_F(BooleanTyping, RejectsIncompatibleEqualityBeforeEvaluation) {
	Signature x = fixedSignature(8).evaluateConst(*this);
	Signature y = fixedSignature(16).evaluateConst(*this);
	Expression a = Expression::varOf(0);
	Expression b = Expression::varOf(1);
	for (Expression expr : {a == b, a != b}) {
		expectFailure(arithmetic::checkTypes(expr, {x, y}, *this), true);
		expectFailure(arithmetic::checkTypes(expr, {{Signature::INTEGER, SignedInteger}, {Signature::REAL, Real}}, *this), true);
		expectFailure(arithmetic::checkTypes(expr, {{Signature::REAL, x.id, {4}}, {Signature::REAL, x.id, {3}}}, *this), true);
	}
	Expression invalid = a == Expression::intOf(1);
	expectFailure(arithmetic::checkTypes(invalid, {{Signature::BOOL, boolId}}, *this), true);
	Expression parent = invalid != Expression::boolOf(false);
	expectFailure(arithmetic::checkTypes(parent, {{Signature::BOOL, boolId}}, *this), true);
	EXPECT_TRUE(parent.top.isExpr());
}

TEST(IntrinsicEquality, ComparesMixedNumbersExactlyInBothOrders) {
	auto check = [](int64_t integer, double real, bool equal) {
		Value a = Value::intOf(integer);
		Value b = Value::realOf(real);
		for (auto op : {Operation::EQUAL, Operation::NOT_EQUAL}) {
			Value expected = Value::boolOf(op == Operation::EQUAL ? equal : not equal);
			EXPECT_TRUE(areSame(Operation::evaluateConstExpr(op, {a, b}), expected));
			EXPECT_TRUE(areSame(Operation::evaluateConstExpr(op, {b, a}), expected));
			EXPECT_TRUE(areSame(Operation::evaluate(op, {a, b}).val, expected));
			EXPECT_TRUE(areSame(Operation::evaluate(op, {b, a}).val, expected));
		}
	};
	check(1, 1.0, true);
	check(1, 2.5, false);
	check(-2, -2.5, false);
	check(0, -0.0, true);
	check(9007199254740993LL, 9007199254740992.0, false);
	check(std::numeric_limits<int64_t>::min(), -0x1p63, true);
	check(std::numeric_limits<int64_t>::max(), 0x1p63, false);
	check(0, std::numeric_limits<double>::infinity(), false);
	check(0, std::numeric_limits<double>::quiet_NaN(), false);
	EXPECT_FALSE(areSame(Value::intOf(1), Value::realOf(1.0)));
	EXPECT_TRUE(is_clean());
}

TEST(IntrinsicEquality, PreservesSignalStatesForMixedNumbers) {
	for (Value state : {Value::X(Value::REAL), Value::gnd(Value::REAL), Value::U(Value::REAL)}) {
		Value integer = Value::intOf(1);
		for (Value result : {integer == state, state == integer, integer != state, state != integer}) {
			EXPECT_EQ(result.type, Value::BOOL);
			EXPECT_EQ(result.state, state.state);
		}
	}
	EXPECT_TRUE(is_clean());
}

TEST(IntrinsicEquality, ComparesNestedPayloadsIndependentlyOfCompileTimeIdentity) {
	Value data = Value::arrOf({Value::structOf("Packet", {true, Value::vdd(), Value::arrOf({1, 2})}, 3)});
	Value other = data;
	EXPECT_TRUE(areSame(data == other, Value::boolOf(true)));
	EXPECT_TRUE(areSame(data != other, Value::boolOf(false)));
	other.arr[0].arr[2].arr[1] = 3;
	EXPECT_TRUE(areSame(data == other, Value::boolOf(false)));
	EXPECT_TRUE(areSame(data != other, Value::boolOf(true)));
	other = data;
	other.arr[0].signature.id = 4;
	EXPECT_FALSE(areSame(data, other));
	EXPECT_TRUE((data == other).isTrue());
	Value empty = Value::arrOf({});
	EXPECT_TRUE((empty == empty).isTrue());
	Value anonymous = Value::structOf("", {1});
	EXPECT_TRUE((anonymous != anonymous).isTrue());
}

TEST(IntrinsicEquality, MismatchDoesNotMaskNonValidMembers) {
	Value data = Value::arrOf({1, 2});
	for (Value member : {Value::X(Value::INT), Value::U(Value::INT), Value::gnd(Value::INT)}) {
		Value other = Value::arrOf({0, member});
		for (Value result : {data == other, data != other}) {
			EXPECT_EQ(result.type, Value::BOOL);
			EXPECT_EQ(result.state, member.state);
		}
	}
}

TEST_F(BooleanTyping, ChecksBothTernaryBranchesBeforeFolding) {
	SimpleOperationSet ops;
	auto select = [&](Operand condition, Operand a, Operand b) {
		return ops.pushExpr(Operation(Operation::TERNARY, {condition, a, b}));
	};
	Operand one = Operand::intOf(1), two = Operand::intOf(2);
	Operand yes = Operand::boolOf(true), no = Operand::boolOf(false);
	vector<Operand> roots = {select(yes, one, two), select(no, one, two),
		select(Operand::varOf(0), Operand::realOf(1), Operand::realOf(2))};
	auto results = checkTypes(ops, roots, {{Signature::BOOL, boolId}}, *this);
	EXPECT_TRUE(roots[0] == one);
	EXPECT_TRUE(roots[1] == two);
	EXPECT_TRUE(roots[2].isExpr());
	EXPECT_TRUE(results[2] == Signature(Signature::REAL));
	for (Operand bad : {select(one, one, two), select(yes, one, Operand::realOf(2)),
			select(no, Operand::realOf(1), two)}) {
		vector<Operand> invalid = {bad};
		expectFailure(checkTypes(ops, invalid, {}, *this).front(), true);
	}
}

TEST_F(BooleanTyping, PropagatesTernaryConditionDuringFoldingAndEvaluation) {
	for (Value flag : {Value::gnd(Value::BOOL), Value::U(Value::BOOL), Value::X(Value::BOOL)}) {
		SimpleOperationSet ops;
		Operand choice = ops.pushExpr(Operation(Operation::TERNARY, {flag, Operand::intOf(1), Operand::intOf(3)}));
		vector<Operand> roots = {choice};
		auto result = checkTypes(ops, roots, {});
		EXPECT_TRUE(result.front() == Signature(Signature::INTEGER));
		ASSERT_TRUE(roots.front().isConst());
		EXPECT_EQ(roots.front().cnst.type, Value::INT);
		EXPECT_EQ(roots.front().cnst.state, flag.state);
		Operand dynamic = ops.pushExpr(Operation(Operation::TERNARY, {Operand::varOf(0), Operand::intOf(1), Operand::intOf(3)}));
		vector<Operand> live = {dynamic};
		ASSERT_TRUE(checkTypes(ops, live, {{Signature::BOOL, boolId}}, *this).front() == result.front());
		Value runtime = evaluate(ops, live.front(), State(0, flag)).val;
		EXPECT_EQ(runtime.type, Value::INT);
		EXPECT_EQ(runtime.state, flag.state);
		Value array = Value::arrOf({1, 2});
		Value selected = Operation::evaluateConstExpr(Operation::TERNARY, {flag, array, array});
		ASSERT_EQ(selected.arr.size(), 2u);
		EXPECT_EQ(selected.arr[1].state, flag.state);
	}
	EXPECT_TRUE(is_clean());
}

TEST_F(RuntimeBinding, BindsOnlyTheOpenTernaryBranch) {
	Signature narrow = fixedSignature(8).evaluateConst(*this);
	SimpleOperationSet ops;
	Operand call = ops.pushExpr(Operation(Operation::CALL, {Value::termOf("sample", 81)}));
	Operand flag = Operand::varOf(0), word = Operand::varOf(1);
	Operand a = ops.pushExpr(Operation(Operation::TERNARY, {flag, call, word}));
	Operand b = ops.pushExpr(Operation(Operation::TERNARY, {flag, word, Operand::intOf(1)}));
	vector<Operand> roots = {a, b};
	vector<Signature> vars = {{Signature::BOOL, boolId}, narrow};
	auto result = checkTypes(ops, roots, vars, *this);
	EXPECT_TRUE(result[0] == narrow);
	EXPECT_TRUE(result[1] == narrow);
	Operand cast = ops.getExpr(a.index)->operands[1];
	ASSERT_TRUE(cast.isExpr());
	EXPECT_EQ(ops.getExpr(cast.index)->func, Operation::CAST);
	EXPECT_TRUE(ops.getExpr(b.index)->operands[2].cnst.signature == narrow);
	EXPECT_TRUE(checkTypes(ops, roots, vars, *this) == result);
	EXPECT_EQ(ops.size(), 4u);
	EXPECT_TRUE(is_clean());
}

struct TernaryTyping : BooleanTyping {
	int executions = 0;
	vector<Signature> termOutputs(int) const { return {{Signature::BOOL, boolId}}; }
	ValRef evaluateCall(int, vector<ValRef>) {
		++executions;
		return Value::boolOf(true);
	}
};

TEST_F(TernaryTyping, SharesRuntimeSelectionAcrossRootEncodings) {
	SimpleOperationSet ops;
	Operand flag = ops.pushExpr(Operation(Operation::CALL, {Value::termOf("flag", 81)}));
	Operand choice = ops.pushExpr(Operation(Operation::TERNARY, {flag, Operand::intOf(200), Operand::intOf(1)}));
	vector<Operand> roots = {choice, choice, choice};
	auto inferred = checkTypes(ops, roots, {}, *this);
	Signature narrow = fixedSignature(8).evaluateConst(*this);
	Signature wide = fixedSignature(16).evaluateConst(*this);
	ASSERT_TRUE(inferred[2] == Signature(Signature::INTEGER));
	EXPECT_TRUE(checkRoot(ops, roots[0], inferred[0], narrow) == narrow);
	EXPECT_TRUE(checkRoot(ops, roots[1], inferred[1], wide) == wide);
	vector<Signature> expected = {narrow, wide, inferred[2]};
	EXPECT_TRUE(checkTypes(ops, roots, {}, *this) == expected);
	roots = tidy(ops, roots).map(roots);
	EXPECT_TRUE(checkTypes(ops, roots, {}, *this) == expected);
	ASSERT_EQ(ops.size(), 4u);
	for (int i : {0, 1}) {
		EXPECT_TRUE(ops.getExpr(roots[i].index)->operands.back() == roots[2]);
	}
	Operand both = ops.pushExpr(Operation(Operation::LEGACY_ARRAY, {roots[0], roots[1], roots[2]}));
	EXPECT_TRUE(sameData(evaluate(ops, both, State(), TypeSet(), *this).val, Value::arrOf({-56, 200, 200})));
	EXPECT_EQ(executions, 1);
	EXPECT_TRUE(is_clean());
}

TEST_F(BooleanTyping, ConstantTernaryInfersCommonBranchTypeWithoutRegistry) {
	Signature flag(Signature::BOOL);
	Signature integer(Signature::INTEGER);
	Signature real(Signature::REAL);
	Signature wire(Signature::WIRE);
	for (Signature data : {integer, real, flag, wire}) {
		EXPECT_TRUE(ternary(flag, data, data, TypeSet()) == data);
	}
	expectFailure(ternary(flag, integer, real, TypeSet()), true);
	expectFailure(ternary(flag, real, integer, TypeSet()), true);
	expectFailure(ternary(flag, integer, flag, TypeSet()), true);
	expectFailure(ternary(flag, flag, wire, TypeSet()), true);
	for (Signature condition : {wire, integer, real, Signature(Signature::BOOL, -1, {1})}) {
		expectFailure(ternary(condition, integer, integer, TypeSet()), true);
	}
	EXPECT_TRUE(is_clean());
}

TEST_F(BooleanTyping, ConstantConditionPreservesMatchingConcreteBranches) {
	Signature flag(Signature::BOOL);
	Signature word(Signature::TYPE, 42);
	Signature matrix(Signature::TYPE, 42, {2, 0});
	EXPECT_TRUE(ternary(flag, word, word, TypeSet()) == word);
	EXPECT_TRUE(ternary(flag, matrix, matrix, TypeSet()) == matrix);
	expectFailure(ternary(flag, word, matrix, TypeSet()), true);
	expectFailure(ternary(flag, word, Signature(Signature::INTEGER), TypeSet()), true);
	EXPECT_TRUE(is_clean());
}

TEST_F(BooleanTyping, RuntimeConditionPreservesUnconstrainedBranches) {
	Signature flag(Signature::BOOL, boolId);
	for (Signature::Kind kind : {Signature::INTEGER, Signature::REAL, Signature::BOOL, Signature::WIRE}) {
		Signature branch(kind);
		EXPECT_TRUE(ternary(flag, branch, branch, *this) == branch);
	}
	expectFailure(ternary(flag, Signature(Signature::INTEGER), Signature(Signature::REAL), *this), true);
	expectFailure(ternary(flag, Signature(Signature::WIRE), Signature(Signature::BOOL), *this), true);
	EXPECT_TRUE(is_clean());
}

TEST_F(BooleanTyping, TernaryBindsEitherBranchToItsConcretePeer) {
	Signature flag(Signature::BOOL, boolId);
	Signature wire(Signature::WIRE, wireId);
	Signature word = fixedSignature(8).evaluateConst(*this);
	Signature other = fixedSignature(16).evaluateConst(*this);
	for (Signature condition : {flag, Signature(Signature::BOOL)}) {
		for (Signature literal : {Signature(Signature::INTEGER), Signature(Signature::REAL)}) {
			EXPECT_TRUE(ternary(condition, word, literal, *this) == word);
			EXPECT_TRUE(ternary(condition, literal, word, *this) == word);
		}
		EXPECT_TRUE(ternary(condition, Signature(Signature::BOOL), flag, *this) == flag);
		EXPECT_TRUE(ternary(condition, wire, Signature(Signature::WIRE), *this) == wire);
		expectFailure(ternary(condition, word, other, *this), true);
		expectFailure(ternary(condition, flag, Signature(Signature::INTEGER), *this), true);
		expectFailure(ternary(condition, Signature(Signature::BOOL), wire, *this), true);
	}
	EXPECT_TRUE(is_clean());
}

TEST_F(BooleanTyping, TernaryPreservesBranchSignature) {
	Signature flag(Signature::BOOL, boolId);
	Signature word = fixedSignature(8).evaluateConst(*this);
	for (Signature data : {word, Signature(Signature::REAL, word.id, {2, 3}),
			Signature(Signature::REAL, word.id, {0})}) {
		EXPECT_TRUE(ternary(flag, data, data, *this) == data);
	}
	EXPECT_TRUE(is_clean());
}

TEST_F(BooleanTyping, TernaryRequiresScalarBoolAndMatchingData) {
	Signature flag(Signature::BOOL, boolId);
	Signature word = fixedSignature(8).evaluateConst(*this);
	Signature term(Signature::TERM, boolId);
	for (Signature condition : {wireSignature().evaluateConst(*this), word, term,
			Signature(Signature::BOOL, boolId, {1})}) {
		expectFailure(ternary(condition, word, word, *this), true);
	}
	expectFailure(ternary(flag, word, flag, *this), true);
	expectFailure(ternary(flag, term, term, *this), true);
	Signature matrix(Signature::REAL, word.id, {2, 3});
	expectFailure(ternary(flag, matrix, Signature(Signature::REAL, word.id, {3, 2}), *this), true);
}

TEST_F(BooleanTyping, TernaryReportsUnresolvedInputsAsInternalFailures) {
	Signature flag(Signature::BOOL, boolId);
	Signature unknown(Signature::UNKNOWN);
	expectFailure(ternary(unknown, flag, flag, *this), false);
	expectFailure(ternary(flag, unknown, flag, *this), false);
	expectFailure(ternary(flag, flag, unknown, *this), false);
	expectFailure(ternary(flag, flag, flag, TypeSet()), false);
}

TEST(ConstantTyping, ValidityAndWireGatesInferWireWithoutRegistry) {
	Signature wire(Signature::WIRE);
	vector<Signature> constants = {wire, Signature(Signature::BOOL),
		Signature(Signature::INTEGER), Signature(Signature::REAL)};
	for (Signature value : constants) {
		EXPECT_TRUE(isValid(value, TypeSet()) == wire);
		EXPECT_TRUE(wireNot(value, TypeSet()) == wire);
		for (Gate gate : wireGates) {
			EXPECT_TRUE(gate({value}, TypeSet()) == wire);
		}
	}
	for (Gate gate : wireGates) {
		EXPECT_TRUE(gate(constants, TypeSet()) == wire);
	}
	EXPECT_TRUE(is_clean());
}

TEST_F(ArithmeticType, WireGatesResolveMixedConstantsAndConcreteData) {
	Signature data(Signature::TYPE, 42, {4});
	Signature flag(Signature::BOOL);
	Signature number(Signature::INTEGER);
	for (Gate gate : wireGates) {
		size_t before = lookups.size();
		expectSignature(gate({data, flag, number}, *this), "wire");
		expectSignature(gate({flag, data, number}, *this), "wire");
		expectSignature(gate({flag, number, data}, *this), "wire");
		EXPECT_EQ(lookups.size(), before + 3);
	}
	EXPECT_TRUE(is_clean());
}

TEST_F(ArithmeticType, WireGatesResolveOneWireForMixedData) {
	Signature wire = wireSignature().evaluateConst(*this);
	Signature flag = boolSignature().evaluateConst(*this);
	Signature word = fixedSignature(8).evaluateConst(*this);
	Signature point = SignatureTemplate("Point").evaluateConst(*this);
	Signature flags(Signature::BOOL, flag.id, {4});
	for (Gate gate : wireGates) {
		size_t before = lookups.size();
		expectSignature(gate({flags}, *this), "wire");
		expectSignature(gate({wire, wire}, *this), "wire");
		expectSignature(gate({flag, word}, *this), "wire");
		expectSignature(gate({point, flags}, *this), "wire");
		expectSignature(gate({wire, flag, word}, *this), "wire");
		EXPECT_EQ(lookups.size(), before + 5);
	}
	EXPECT_TRUE(is_clean());
}

TEST_F(ArithmeticType, WireGatesRejectInvalidOperandsBeforeLookup) {
	Signature data(Signature::TYPE, 0);
	for (Gate gate : wireGates) {
		ASSERT_TRUE(is_clean());
		EXPECT_TRUE(gate({data, Signature(Signature::TERM, 1), data}, *this).empty());
		EXPECT_FALSE(is_clean());
		flag_errors(-1);
		ASSERT_TRUE(is_clean());
		EXPECT_TRUE(gate({data, Signature(Signature::UNKNOWN)}, *this).empty());
		EXPECT_FALSE(is_clean());
		flag_internal(-1);
		ASSERT_TRUE(is_clean());
		EXPECT_TRUE(gate({}, *this).empty());
		EXPECT_FALSE(is_clean());
		flag_internal(-1);
		ASSERT_TRUE(is_clean());
	}
	EXPECT_TRUE(lookups.empty());
}

TEST_F(ArithmeticType, WireNotRejectsTermsAndUnresolvedInputs) {
	ASSERT_TRUE(is_clean());
	EXPECT_TRUE(wireNot(Signature(Signature::TERM, 42), *this).empty());
	EXPECT_FALSE(is_clean());
	flag_errors(-1);
	ASSERT_TRUE(is_clean());
	EXPECT_TRUE(wireNot(Signature(Signature::UNKNOWN), *this).empty());
	EXPECT_FALSE(is_clean());
	flag_internal(-1);
	EXPECT_TRUE(is_clean());
	EXPECT_TRUE(lookups.empty());
}

TEST_F(ArithmeticType, ValidityRejectsTermsBeforeLookup) {
	ASSERT_TRUE(is_clean());
	EXPECT_TRUE(isValid(Signature(Signature::TERM, 42), *this).empty());
	EXPECT_FALSE(is_clean());
	flag_errors(-1);
	EXPECT_TRUE(is_clean());
	EXPECT_TRUE(lookups.empty());
}

TEST_F(ArithmeticType, ValidityRequiresResolvedInputAndRegistry) {
	ASSERT_TRUE(is_clean());
	EXPECT_TRUE(isValid(Signature(Signature::UNKNOWN), *this).empty());
	EXPECT_FALSE(is_clean());
	flag_internal(-1);
	ASSERT_TRUE(is_clean());
	EXPECT_TRUE(isValid(Signature(Signature::TYPE, 0), TypeSet()).empty());
	EXPECT_FALSE(is_clean());
	flag_internal(-1);
	EXPECT_TRUE(is_clean());
	EXPECT_TRUE(lookups.empty());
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

TEST(SignatureIdentity, ClassifiesShapeKindAndEncodingIndependently) {
	Signature literal(Signature::INTEGER);
	EXPECT_TRUE(literal.isScalar());
	EXPECT_TRUE(literal.isNumeric());
	EXPECT_FALSE(literal.hasEncoding());

	Signature array(Signature::REAL, 1, {0});
	EXPECT_FALSE(array.isScalar());
	EXPECT_TRUE(array.isNumeric());
	EXPECT_FALSE(numericScalar(array));

	Signature encoding(Signature::BOOL);
	EXPECT_FALSE(encoding.isNumeric());
	encoding.width = 1;
	EXPECT_TRUE(encoding.hasEncoding());
	encoding.radix = 1;
	EXPECT_FALSE(encoding.hasEncoding());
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

TEST(ArrayConstruction, PreservesDeclaredTypeAndInnerBounds) {
	Signature bit(Signature::TYPE, 42);
	Signature empty = arithmetic::array(bit, {});
	EXPECT_TRUE(empty == Signature(Signature::TYPE, 42, {0}));
	EXPECT_TRUE(arithmetic::array(empty, {empty, empty}) == Signature(Signature::TYPE, 42, {2, 0}));
	Signature row = arithmetic::array(bit, {bit, bit, bit});
	EXPECT_TRUE(row == Signature(Signature::TYPE, 42, {3}));
	EXPECT_TRUE(arithmetic::array(row, {row, row}) == Signature(Signature::TYPE, 42, {2, 3}));
	EXPECT_TRUE(bit.bounds.empty());
}

TEST(ArrayConstruction, RejectsIncompatibleAndUnresolvedElements) {
	Signature row(Signature::TYPE, 42, {3});
	for (Signature other : {Signature(Signature::TYPE, 41, {3}), Signature(Signature::TYPE, 42, {4}),
			Signature(Signature::TERM, 42, {3})}) {
		ASSERT_TRUE(is_clean());
		EXPECT_TRUE(arithmetic::array(row, {row, other}).empty());
		EXPECT_FALSE(is_clean());
		flag_errors(-1);
		ASSERT_TRUE(is_clean());
	}
	EXPECT_TRUE(arithmetic::array(row, {Signature(Signature::UNKNOWN)}).empty());
	EXPECT_FALSE(is_clean());
	flag_internal(-1);
	EXPECT_TRUE(is_clean());
}

TEST(ArrayConstruction, ExcludesTypeFromPayloadAndKeepsEmptyDeclaration) {
	Expression type(Value::typeOf("fixed", 42));
	Expression empty = arithmetic::array(type, {});
	empty.tidy();
	ASSERT_TRUE(empty.top.isExpr());
	EXPECT_TRUE(areSame(evaluate(empty, empty.top, State()).val, Value::arrOf({})));
	Expression expr = arithmetic::array(type, {Expression::varOf(0), Expression::intOf(2)});
	EXPECT_TRUE(areSame(evaluate(expr, expr.top, State(0, Value::intOf(1))).val, Value::arrOf({1, 2})));
	Expression parsed = arithmetic::array({type, Expression::intOf(3)});
	EXPECT_TRUE(areSame(evaluate(parsed, parsed.top, State()).val, Value::arrOf({3})));
	EXPECT_TRUE(areSame(Operation::evaluateConstExpr(Operation::LEGACY_ARRAY, {1, 2}), Value::arrOf({1, 2})));
}

TEST(ArrayConstruction, RequiresExplicitType) {
	ASSERT_TRUE(is_clean());
	EXPECT_TRUE(arithmetic::array(vector<Expression>{}).isUndef());
	flag_errors(-1);
	ASSERT_TRUE(is_clean());
	Expression expr = arithmetic::array({Expression::intOf(1), Expression::intOf(2)});
	EXPECT_TRUE(evaluate(expr, expr.top, State()).val.isUndef());
	flag_errors(-1);
	EXPECT_TRUE(is_clean());
}

TEST_F(BooleanTyping, ChecksTypedArrayConstantsAndEmptyShapes) {
	Expression flag(Value::typeOf("bool", Signature(Signature::BOOL, boolId)));
	Expression pair = arithmetic::array(flag, {Expression::boolOf(true), Expression::boolOf(false)});
	Signature result = arithmetic::checkTypes(pair, {}, *this);
	ASSERT_FALSE(result.empty());
	EXPECT_TRUE(result == Signature(Signature::BOOL, boolId, {2}));
	ASSERT_TRUE(pair.top.isConst());
	ASSERT_EQ(pair.top.cnst.arr.size(), 2u);
	EXPECT_TRUE(sameData(pair.top.cnst, Value::arrOf({true, false})));
	for (const Value &element : pair.top.cnst.arr) {
		EXPECT_TRUE(element.signature == Signature(Signature::BOOL, boolId));
	}
	EXPECT_TRUE(arithmetic::checkTypes(pair, {}) == result);

	Expression empty = arithmetic::array(flag, {});
	Expression rows = arithmetic::array(Expression(Value::typeOf("bool", Signature(Signature::BOOL, boolId, {0}))), {empty, empty});
	result = arithmetic::checkTypes(rows, {});
	ASSERT_FALSE(result.empty());
	EXPECT_TRUE(result == Signature(Signature::BOOL, boolId, {2, 0}));
	ASSERT_TRUE(rows.top.isConst());
	ASSERT_EQ(rows.top.cnst.arr.size(), 2u);
	EXPECT_TRUE(rows.top.cnst.arr[0].signature == Signature(Signature::BOOL, boolId, {0}));
	EXPECT_TRUE(arithmetic::checkTypes(rows, {}) == result);
	EXPECT_TRUE(is_clean());
}

TEST_F(BooleanTyping, ResolvesArrayElementTypeBeforeBindingPayload) {
	Expression word = invoke(Expression(Value::typeOf("fixed")), {Expression::intOf(8)});
	Expression pair = arithmetic::array(word, {Expression::intOf(1), Expression::realOf(2.5)});
	Signature result = arithmetic::checkTypes(pair, {}, *this);
	expectSignature(result, "fixed", {Value::intOf(8)}, {2});
	ASSERT_TRUE(pair.top.isConst());
	ASSERT_EQ(pair.top.cnst.arr.size(), 2u);
	for (const Value &element : pair.top.cnst.arr) {
		EXPECT_TRUE(element.signature == Signature(Signature::REAL, result.id));
	}
	EXPECT_TRUE(sameData(pair.top.cnst, Value::arrOf({1, 2.0})));
	EXPECT_TRUE(arithmetic::checkTypes(pair, {}) == result);

	Expression empty = arithmetic::array(Expression(Value::typeOf("fixed", Signature(Signature::REAL, result.id, {4}))), {});
	Signature shape = arithmetic::checkTypes(empty, {});
	ASSERT_FALSE(shape.empty());
	EXPECT_TRUE(shape == Signature(Signature::REAL, result.id, {0, 4}));
	ASSERT_TRUE(empty.top.isConst());
	EXPECT_TRUE(empty.top.cnst.arr.empty());
	EXPECT_TRUE(arithmetic::checkTypes(empty, {}) == shape);
	EXPECT_TRUE(is_clean());
}

TEST_F(BooleanTyping, BindsSharedArrayElementsIndependently) {
	Signature narrow = fixedSignature(8).evaluateConst(*this);
	Signature wide = fixedSignature(16).evaluateConst(*this);
	for (bool reverse : {false, true}) {
		SimpleOperationSet ops;
		Operand sum = ops.pushExpr(Operation(Operation::ADD, {Operand::intOf(1), Operand::intOf(2)}));
		Operand a = ops.pushExpr(Operation(Operation::TYPED_ARRAY, {Value::typeOf("fixed", narrow), sum}));
		Operand b = ops.pushExpr(Operation(Operation::TYPED_ARRAY, {Value::typeOf("fixed", wide), sum, Operand::varOf(0)}));
		vector<Operand> roots = reverse ? vector<Operand>{b, sum, a} : vector<Operand>{a, sum, b};
		auto results = arithmetic::checkTypes(ops, roots, {wide}, *this);
		ASSERT_EQ(results.size(), 3u);
		ASSERT_TRUE(roots[reverse ? 2 : 0].isConst());
		const Value &folded = roots[reverse ? 2 : 0].cnst;
		ASSERT_EQ(folded.arr.size(), 1u);
		EXPECT_TRUE(folded.arr[0].signature == narrow);
		ASSERT_TRUE(roots[1].isConst());
		EXPECT_TRUE(roots[1].cnst.signature.empty());
		EXPECT_TRUE(areSame(roots[1].cnst, Value::intOf(3)));
		const Operation *runtime = ops.getExpr(b.index);
		ASSERT_NE(runtime, nullptr);
		EXPECT_TRUE(runtime->operands[1].cnst.signature == wide);
		EXPECT_TRUE(results[reverse ? 0 : 2] == Signature(Signature::REAL, wide.id, {2}));
		EXPECT_TRUE(arithmetic::checkTypes(ops, roots, {wide}) == results);
		EXPECT_TRUE(sameData(evaluate(ops, b, State(0, Value::intOf(4))).val, Value::arrOf({3, 4})));
	}
	EXPECT_TRUE(is_clean());
}

TEST_F(BooleanTyping, RejectsInvalidTypedArraysBeforeFolding) {
	Expression flag(Value::typeOf("bool", Signature(Signature::BOOL, boolId)));
	Expression x = Expression::varOf(0);
	Expression y = Expression::varOf(1);
	Expression word(Value::typeOf("fixed", Signature(Signature::REAL, Fixed)));
	Expression row(Value::typeOf("fixed", Signature(Signature::REAL, Fixed, {4})));
	for (Expression expr : {arithmetic::array(flag, {Expression::boolOf(true), Expression::intOf(1)}),
			arithmetic::array(flag, {flag}), arithmetic::array(x, {x}), arithmetic::array(word, {x, y}),
			arithmetic::array(row, {x}), arithmetic::array(word, {Expression(Value::termOf("f", Fixed))})}) {
		expectFailure(arithmetic::checkTypes(expr, {{Signature::REAL, Fixed}, {Signature::REAL, UFixed}}, *this), true);
		EXPECT_TRUE(expr.top.isExpr());
	}
	Expression pending = arithmetic::array(Expression(Value::typeOf("fixed")), {});
	expectFailure(arithmetic::checkTypes(pending, {}, *this), false);
	Expression failed = invoke(Expression(Value::typeOf("")), {});
	Expression parent = arithmetic::array(failed, {Expression::intOf(1)});
	expectFailure(arithmetic::checkTypes(parent, {}, *this), false);
}

TEST(SignatureIndex, RemovesOneOuterDimensionWithoutChangingReceiver) {
	Signature array(Signature::TYPE, 42, {4, 8});
	Signature row = arithmetic::index(array);
	EXPECT_EQ(array.bounds, (vector<int>{4, 8}));
	EXPECT_EQ(row.kind, Signature::TYPE);
	EXPECT_EQ(row.id, 42);
	EXPECT_EQ(row.bounds, (vector<int>{8}));

	Signature element = arithmetic::index(row);
	EXPECT_EQ(element.kind, Signature::TYPE);
	EXPECT_EQ(element.id, 42);
	EXPECT_TRUE(element.bounds.empty());
	EXPECT_TRUE(is_clean());
}

TEST(SignatureIndex, ChecksEachConstantIndexAgainstItsOwnDimension) {
	Signature matrix(Signature::TYPE, 42, {4, 8});
	Signature row = arithmetic::index(matrix);
	EXPECT_TRUE(arithmetic::index(matrix, 0) == row);
	EXPECT_TRUE(arithmetic::index(matrix, 3) == row);
	Signature element = arithmetic::index(arithmetic::index(matrix, 2), 7);
	EXPECT_TRUE(element == Signature(Signature::TYPE, 42));
	EXPECT_EQ(matrix.bounds, (vector<int>{4, 8}));
	EXPECT_TRUE(is_clean());
}

TEST(SignatureIndex, RejectsOutOfBoundsConstantsWithoutNarrowing) {
	auto expectError = [](Signature receiver, int64_t idx) {
		ASSERT_TRUE(is_clean());
		EXPECT_TRUE(arithmetic::index(receiver, idx).empty());
		EXPECT_FALSE(is_clean());
		flag_errors(-1);
		ASSERT_TRUE(is_clean());
	};
	Signature matrix(Signature::TYPE, 42, {4, 8});
	expectError(matrix, -1);
	expectError(matrix, 4);
	expectError(matrix, int64_t{1} << 32);
	expectError(matrix, std::numeric_limits<int64_t>::min());
	expectError(arithmetic::index(matrix, 2), 8);
	expectError(Signature(Signature::TYPE, 42, {0}), 0);
	expectError(Signature(Signature::TYPE, 42), 0);
}

TEST(SignatureIndex, ReportsExcessIndexAsCompilerError) {
	ASSERT_TRUE(is_clean());
	Signature element = arithmetic::index(Signature(Signature::TYPE, 42, {8}));
	ASSERT_FALSE(element.empty());
	ASSERT_TRUE(is_clean());
	EXPECT_TRUE(arithmetic::index(element).empty());
	EXPECT_FALSE(is_clean());
	flag_errors(-1);
	EXPECT_TRUE(is_clean());
}

TEST(SignatureIndex, ReportsUnresolvedReceiverAsInternalFailure) {
	ASSERT_TRUE(is_clean());
	EXPECT_TRUE(arithmetic::index(Signature(Signature::UNKNOWN), 0).empty());
	EXPECT_FALSE(is_clean());
	flag_internal(-1);
	ASSERT_TRUE(is_clean());
	EXPECT_TRUE(arithmetic::index(Signature(Signature::UNKNOWN)).empty());
	EXPECT_FALSE(is_clean());
	flag_internal(-1);
	EXPECT_TRUE(is_clean());
}

TEST_F(ArithmeticType, ChecksSliceWithVariableStartAndFoldedLength) {
	Expression a = Expression::varOf(0);
	Expression expr = a(Expression::varOf(1), Expression::intOf(1) + Expression::intOf(2));
	for (int id : {SignedInteger, UnsignedInteger}) {
		Signature result = arithmetic::checkTypes(expr, {{Signature::TYPE, 42, {5}}, {Signature::INTEGER, id}}, *this);
		ASSERT_FALSE(result.empty());
		EXPECT_TRUE(result == Signature(Signature::TYPE, 42, {3}));
	}
	State values(0, Value::arrOf({1, 2, 3, 4, 5}));
	values.push_back(Value::intOf(2));
	ValRef selected = evaluate(expr, expr.top, values);
	ASSERT_FALSE(selected.ref.isUndef());
	EXPECT_TRUE(areSame(selected.val, Value::arrOf({3, 4, 5})));
	values.set(selected.ref, Value::arrOf({6, 7, 8}));
	EXPECT_TRUE(areSame(values.get(0), Value::arrOf({1, 2, 6, 7, 8})));
	values.set(1, Value::intOf(3));
	ValRef invalid = evaluate(expr, expr.top, values);
	EXPECT_TRUE(invalid.val.isUnstable());
	EXPECT_TRUE(invalid.ref.isUndef());
	EXPECT_TRUE(is_clean());
}

TEST_F(ArithmeticType, ChecksEmptyAndConstantSlicesWithoutRegistry) {
	Expression a = Expression::varOf(0);
	for (int length : {0, 2, 4}) {
		Expression expr = a(Operand::intOf(4 - length), Operand::intOf(length));
		Signature result = arithmetic::checkTypes(expr, {{Signature::TYPE, 42, {4, 8}}});
		ASSERT_FALSE(result.empty());
		EXPECT_TRUE(result == Signature(Signature::TYPE, 42, {length, 8}));
	}
	EXPECT_TRUE(is_clean());
}

TEST_F(ArithmeticType, ChecksEmptySliceAtVariableStart) {
	Expression expr = Expression::varOf(0)(Expression::varOf(1), Operand::intOf(0));
	Signature result = arithmetic::checkTypes(expr, {{Signature::TYPE, 42, {4}}, {Signature::INTEGER, SignedInteger}}, *this);
	ASSERT_FALSE(result.empty());
	EXPECT_TRUE(result == Signature(Signature::TYPE, 42, {0}));
	State values(0, Value::arrOf({1, 2, 3, 4}));
	values.push_back(Value::intOf(4));
	EXPECT_TRUE(areSame(evaluate(expr, expr.top, values).val, Value::arrOf({})));
	values.set(1, Value::intOf(5));
	EXPECT_TRUE(evaluate(expr, expr.top, values).val.isUnstable());
	EXPECT_TRUE(is_clean());
}

TEST_F(ArithmeticType, RejectsInvalidSlices) {
	Expression a = Expression::varOf(0);
	Expression i = Expression::varOf(1);
	Expression real = Expression::realOf(1.0);
	Operand zero = Operand::intOf(0);
	Operand two = Operand::intOf(2);
	Operand huge = Operand::intOf(std::numeric_limits<int64_t>::max());
	for (Expression expr : {a(i, i), a(i, real), a(real, two), a(i, Operand::intOf(-1)),
			a(Operand::intOf(-1), two), a(Operand::intOf(3), two), a(i, Operand::intOf(5)),
			a(zero, huge), a(huge, two), a(zero, Expression::U(Value::INT))}) {
		EXPECT_TRUE(arithmetic::checkTypes(expr, {{Signature::TYPE, 42, {4}}, {Signature::INTEGER, SignedInteger}}, *this).empty());
		EXPECT_FALSE(is_clean());
		flag_errors(-1);
		ASSERT_TRUE(is_clean());
	}
}

TEST(SignatureSlice, PreservesRankAndAcceptsEmptyRanges) {
	Signature array(Signature::TYPE, 42, {4, 8});
	for (int from = 0; from <= 4; ++from) {
		for (int length = 0; length <= 4 - from; ++length) {
			Signature result = arithmetic::slice(array, from, length);
			EXPECT_EQ(result.kind, array.kind);
			EXPECT_EQ(result.id, array.id);
			EXPECT_EQ(result.bounds, (vector<int>{length, 8}));
		}
	}
	EXPECT_EQ(array.bounds, (vector<int>{4, 8}));
	Signature empty = arithmetic::slice(array, 4, 0);
	EXPECT_EQ(arithmetic::slice(empty, 0, 0).bounds, (vector<int>{0, 8}));
	EXPECT_TRUE(is_clean());
}

TEST(SignatureSlice, RejectsInvalidRangesAndScalars) {
	Signature array(Signature::TYPE, 42, {4});
	auto expectError = [](Signature receiver, int from, int length) {
		ASSERT_TRUE(is_clean());
		EXPECT_TRUE(arithmetic::slice(receiver, from, length).empty());
		EXPECT_FALSE(is_clean());
		flag_errors(-1);
		ASSERT_TRUE(is_clean());
	};
	expectError(array, -1, 2);
	expectError(array, 3, 2);
	expectError(array, 0, 5);
	expectError(array, 5, 0);
	expectError(array, 0, -1);
	expectError(Signature(Signature::TYPE, 42), 0, 0);
}

TEST(SignatureSlice, ReportsUnresolvedReceiverAsInternalFailure) {
	ASSERT_TRUE(is_clean());
	EXPECT_TRUE(arithmetic::slice(Signature(Signature::UNKNOWN), 0, 0).empty());
	EXPECT_FALSE(is_clean());
	flag_internal(-1);
	EXPECT_TRUE(is_clean());
}

struct MemberResolution : ArithmeticType {
	int resolveMember(int type, string name) const {
		if (type == 12 and name == "inner") {
			return 1;
		}
		if (name == "data" and (type == 10 or type == 11)) {
			return type == 10 ? 0 : 2;
		}
		return -1;
	}

	Signature memberType(int type, int index) const {
		if (type == 12 and index == 1) {
			return Signature(Signature::TYPE, 11);
		}
		if (type == 10 and index == 0) {
			return Signature(Signature::TYPE, 20, {4, 8});
		}
		if (type == 11 and index == 2) {
			return Signature(Signature::TYPE, 21);
		}
		return Signature(Signature::UNKNOWN);
	}
};

TEST_F(ArithmeticType, ChecksFoldedArrayIndicesWithoutRegistry) {
	Expression row = Expression::varOf(0)(Expression::intOf(1) + Expression::intOf(2));
	Expression element = row(Operand::intOf(7));
	vector<Signature> variables = {{Signature::TYPE, 42, {4, 8}}};
	Signature result = arithmetic::checkTypes(row, variables);
	ASSERT_FALSE(result.empty());
	EXPECT_TRUE(result == Signature(Signature::TYPE, 42, {8}));
	result = arithmetic::checkTypes(element, variables);
	ASSERT_FALSE(result.empty());
	EXPECT_TRUE(result == Signature(Signature::TYPE, 42));
	EXPECT_TRUE(is_clean());
}

TEST_F(ArithmeticType, RejectsInvalidArrayIndices) {
	Expression array = Expression::varOf(0);
	for (Expression idx : {Expression::intOf(-1), Expression::intOf(2) + Expression::intOf(2),
			Expression::realOf(1.0), Expression::boolOf(true)}) {
		Expression expr = array(idx);
		EXPECT_TRUE(arithmetic::checkTypes(expr, {{Signature::TYPE, 42, {4}}}).empty());
		EXPECT_FALSE(is_clean());
		flag_errors(-1);
		ASSERT_TRUE(is_clean());
	}
	for (Signature idx : {Signature(Signature::REAL, Fixed), Signature(Signature::REAL, UFixed),
			Signature(Signature::TYPE, 42), Signature(Signature::INTEGER, SignedInteger, {1}),
			Signature(Signature::TERM, SignedInteger)}) {
		Expression expr = array(Expression::varOf(1));
		EXPECT_TRUE(arithmetic::checkTypes(expr, {{Signature::TYPE, 42, {4}}, idx}, *this).empty());
		EXPECT_FALSE(is_clean());
		flag_errors(-1);
		ASSERT_TRUE(is_clean());
	}
}

struct ArithmeticRegistry : BooleanTyping {
	mutable vector<pair<int, Signature>> requests;

	Signature resolveNumeric(int family, Signature encoding) const {
		requests.emplace_back(family, encoding);
		encoding.id = 100 + family;
		return encoding;
	}
};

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
	EXPECT_EQ(conversion->operands.back().signature().width, 9);
	EXPECT_EQ(roots[0].signature().width, 8);
	EXPECT_EQ(roots[1].signature().width, 9);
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
	expectFailure(arithmetic::negation(Signature(Signature::INTEGER, 30), *this), false);
	expectFailure(arithmetic::negation(numeric(Signature::INTEGER, 8), TypeSet()), false);
	expectFailure(arithmetic::negation(numeric(Signature::INTEGER, 8, 0, 2, true, 99), *this), true);
	expectFailure(arithmetic::negation(numeric(Signature::INTEGER, 7, 0, 2, true, 30), *this), false);
	expectFailure(arithmetic::negation(numeric(Signature::INTEGER, std::numeric_limits<int>::max()), *this), true);
}

TEST_F(ArithmeticType, ClassifiesFixedPointWithoutChangingTypeIdentity) {
	TypeSet types(*this);
	Signature binary = types.resolveType("fixed", {8, -2, 2});
	EXPECT_EQ(binary.kind, Signature::REAL);
	EXPECT_EQ(binary.width, 8);
	EXPECT_EQ(binary.offset, -2);
	EXPECT_EQ(binary.radix, 2);
	EXPECT_TRUE(binary.isSigned);
	Signature decimal = types.resolveType("ufixed", {6, -1, 10});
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
	Signature a = fixedSignature(8).evaluateConst(*this);
	Signature b = fixedSignature(16).evaluateConst(*this);
	Expression sum = Expression::varOf(0) + Expression::varOf(1);
	expectFailure(checkTypes(sum, {a, b}, *this), true);
}

TEST_F(MemberResolution, ChecksWritableArrayMemberWithIntegerVariables) {
	Expression data = member(Expression::varOf(0), "data");
	Expression expr = data(Expression::varOf(1))(Expression::varOf(2));
	vector<Signature> variables = {{Signature::TYPE, 10}, {Signature::INTEGER, SignedInteger},
		{Signature::INTEGER, UnsignedInteger}};
	Signature result = arithmetic::checkTypes(expr, variables, *this);
	ASSERT_FALSE(result.empty());
	EXPECT_TRUE(result == Signature(Signature::TYPE, 20));

	Value matrix = Value::arrOf(vector<Value>(4, Value::arrOf(vector<Value>(8, Value::intOf(0)))));
	State values(0, Value::structOf("Bundle", {matrix}, 10));
	values.push_back(Value::intOf(3));
	values.push_back(Value::intOf(7));
	ValRef selected = evaluate(expr, expr.top, values);
	ASSERT_FALSE(selected.ref.isUndef());
	values.set(selected.ref, Value::intOf(9));
	EXPECT_TRUE(areSame(values.get(0).arr[0].arr[3].arr[7], Value::intOf(9)));
	values.set(1, Value::intOf(4));
	EXPECT_TRUE(evaluate(expr, expr.top, values).val.isUnstable());
	EXPECT_TRUE(is_clean());
}

TEST_F(MemberResolution, RechecksIndexedConstantMember) {
	Value matrix = Value::arrOf(vector<Value>(4, Value::arrOf(vector<Value>(8, Value::intOf(5)))));
	Expression data = member(Expression(Value::structOf("Bundle", {matrix}, 10)), "data");
	Expression element = data(Operand::intOf(3))(Operand::intOf(7));
	for (int pass = 0; pass < 2; ++pass) {
		Signature result = arithmetic::checkTypes(element, {}, *this);
		ASSERT_FALSE(result.empty());
		EXPECT_TRUE(result == Signature(Signature::TYPE, 20));
		ASSERT_TRUE(element.top.isConst());
		EXPECT_TRUE(element.top.cnst.signature == result);
		EXPECT_TRUE(sameData(evaluateConstExpr(element, element.top), Value::intOf(5)));
	}
	EXPECT_TRUE(is_clean());
}

TEST_F(MemberResolution, RechecksFoldedEmptySliceWithoutRegistry) {
	Value matrix = Value::arrOf(vector<Value>(4, Value::arrOf(vector<Value>(8, Value::intOf(5)))));
	Expression data = member(Expression(Value::structOf("Bundle", {matrix}, 10)), "data");
	Expression empty = data(Operand::intOf(4), Operand::intOf(0));
	Signature result = arithmetic::checkTypes(empty, {}, *this);
	ASSERT_FALSE(result.empty());
	EXPECT_TRUE(result == Signature(Signature::TYPE, 20, {0, 8}));
	ASSERT_TRUE(empty.top.isConst());
	EXPECT_TRUE(empty.top.cnst.arr.empty());
	EXPECT_TRUE(empty.top.cnst.signature == result);
	EXPECT_TRUE(arithmetic::checkTypes(empty, {}) == result);
	EXPECT_TRUE(is_clean());
}

TEST_F(MemberResolution, PropagatesFailedArrayReceiverOnce) {
	Expression expr = member(Expression::varOf(0), "missing")(Operand::intOf(0));
	EXPECT_TRUE(arithmetic::checkTypes(expr, {{Signature::TYPE, 10}}, *this).empty());
	EXPECT_FALSE(is_clean());
	flag_errors(-1);
	EXPECT_TRUE(is_clean());
}

TEST_F(MemberResolution, ChecksMemberAgainWithChangedLayout) {
	Expression field = member(Expression::varOf(0), "data");
	for (int id : {10, 11, 11}) {
		Signature result = arithmetic::checkTypes(field, {{Signature::TYPE, id}}, *this);
		ASSERT_FALSE(result.empty());
		int index = id == 10 ? 0 : 2;
		EXPECT_TRUE(result == memberType(id, index));
		ASSERT_TRUE(field.top.isExpr());
		EXPECT_EQ(field.getExpr(field.top.index)->operands[1].cnst.memberIndex, index);
	}
	EXPECT_TRUE(arithmetic::checkTypes(field, {{Signature::TYPE, 12}}, *this).empty());
	EXPECT_EQ(field.getExpr(field.top.index)->operands[1].cnst.memberIndex, -1);
	EXPECT_FALSE(is_clean());
	flag_errors(-1);
	EXPECT_TRUE(is_clean());
}

TEST_F(MemberResolution, ChecksNestedWritableMember) {
	Expression field = member(member(Expression::varOf(0), "inner"), "data");
	Signature result = arithmetic::checkTypes(field, {{Signature::TYPE, 12}}, *this);
	ASSERT_FALSE(result.empty());
	EXPECT_TRUE(result == Signature(Signature::TYPE, 21));

	Value inner = Value::structOf("Inner", {1, 2, 3}, 11);
	State values(0, Value::structOf("Outer", {0, inner}, 12));
	ValRef selected = evaluate(field, field.top, values);
	ASSERT_FALSE(selected.ref.isUndef());
	EXPECT_TRUE(areSame(selected.val, Value::intOf(3)));
	values.set(selected.ref, Value::intOf(4));
	inner.arr[2] = Value::intOf(4);
	EXPECT_TRUE(areSame(values.get(0), Value::structOf("Outer", {0, inner}, 12)));
	EXPECT_TRUE(is_clean());
}

TEST_F(MemberResolution, ReportsMissingMemberOnceInChain) {
	Expression field = member(member(Expression::varOf(0), "missing"), "data");
	EXPECT_TRUE(arithmetic::checkTypes(field, {{Signature::TYPE, 12}}, *this).empty());
	EXPECT_FALSE(is_clean());
	flag_errors(-1);
	EXPECT_TRUE(is_clean());
}

TEST_F(MemberResolution, FoldsMemberBeforeTemplateLookup) {
	Expression inner(Value::structOf("Inner", {1, 2, 3}, 11));
	Expression expr = member(inner, "data");
	Operand field = expr.top;
	expr.push(Operation::INVOKE, {Operand(Value::typeOf("fixed")), field});
	vector<Operand> roots = {field, expr.top};
	auto results = arithmetic::checkTypes(expr, roots, {}, *this);
	ASSERT_EQ(results.size(), 2u);
	ASSERT_TRUE(roots[0].isConst());
	EXPECT_TRUE(roots[0].cnst.signature == results[0]);
	EXPECT_TRUE(sameData(roots[0].cnst, Value::intOf(3)));
	expectSignature(results[1], "fixed", {roots[0].cnst});
	EXPECT_TRUE(roots[1].isConst());
	ASSERT_FALSE(results[0].empty());
	EXPECT_TRUE(results[0] == Signature(Signature::TYPE, 21));
	auto rechecked = arithmetic::checkTypes(expr, roots, {}, *this);
	ASSERT_FALSE(rechecked[0].empty());
	EXPECT_TRUE(rechecked[0] == results[0]);
	EXPECT_TRUE(is_clean());
}

TEST_F(MemberResolution, RejectsLiteralReceiverAndMalformedSelection) {
	Expression literal = member(Expression::intOf(1), "data");
	EXPECT_TRUE(arithmetic::checkTypes(literal, {}, *this).empty());
	EXPECT_FALSE(is_clean());
	flag_errors(-1);
	ASSERT_TRUE(is_clean());

	Expression malformed(Operation::MEMBER, vector<Operand>{Operand::varOf(0)});
	EXPECT_TRUE(arithmetic::checkTypes(malformed, {{Signature::TYPE, 10}}, *this).empty());
	EXPECT_FALSE(is_clean());
	flag_internal(-1);
	EXPECT_TRUE(is_clean());
}

TEST_F(MemberResolution, RefreshesIndexAndPreservesMemberBounds) {
	Value label = Value::labelOf("data", 9);
	Signature first = arithmetic::resolveMember(Signature(Signature::TYPE, 10), label, *this);
	EXPECT_EQ(label.memberIndex, 0);
	EXPECT_EQ(first.kind, Signature::TYPE);
	EXPECT_EQ(first.id, 20);
	EXPECT_EQ(first.bounds, (vector<int>{4, 8}));

	Signature second = arithmetic::resolveMember(Signature(Signature::TYPE, 11), label, *this);
	EXPECT_EQ(label.sval, "data");
	EXPECT_EQ(label.memberIndex, 2);
	EXPECT_EQ(second.id, 21);
	EXPECT_TRUE(second.bounds.empty());
	EXPECT_TRUE(is_clean());
}

TEST_F(MemberResolution, ReportsInvalidSelectionsAsCompilerErrors) {
	for (Signature receiver : {Signature(Signature::TYPE, 10), Signature(Signature::TYPE, 10, {2}),
			Signature(Signature::TERM, 10)}) {
		ASSERT_TRUE(is_clean());
		Value label = Value::labelOf(receiver.kind == Signature::TYPE and receiver.bounds.empty() ? "absent" : "data", 0);
		EXPECT_TRUE(arithmetic::resolveMember(receiver, label, *this).empty());
		EXPECT_EQ(label.memberIndex, -1);
		EXPECT_FALSE(is_clean());
		flag_errors(-1);
		ASSERT_TRUE(is_clean());
	}
}

TEST_F(MemberResolution, ReportsInvalidCompilerInputsAsInternalFailures) {
	Signature receiver(Signature::TYPE, 10);
	Value label = Value::labelOf("data", 0);
	Value nonLabel = Value::typeOf("Point", 7);
	ASSERT_TRUE(is_clean());
	EXPECT_TRUE(arithmetic::resolveMember(Signature(Signature::UNKNOWN), label, *this).empty());
	EXPECT_EQ(label.memberIndex, -1);
	EXPECT_TRUE(arithmetic::resolveMember(receiver, nonLabel, *this).empty());
	EXPECT_EQ(nonLabel.signature.id, 7);
	EXPECT_TRUE(arithmetic::resolveMember(receiver, label, TypeSet()).empty());
	flag_internal(-3);
	EXPECT_TRUE(is_clean());
}

TEST(ConstantEvaluation, ReadsNamesThroughNestedIdentities) {
	SimpleOperationSet ops;
	Operand name = ops.pushExpr(Operation(Operand(Value::typeOf("fixed"))));
	Operand root = ops.pushExpr(Operation(name));
	Value value = evaluateConstExpr(ops, root);
	ASSERT_EQ(value.type, Value::TYPE);
	EXPECT_EQ(value.sval, "fixed");
	EXPECT_TRUE(is_clean());
}

TEST(ConstantEvaluation, RequiresArithmeticToBeFolded) {
	Expression sum = Expression::intOf(7) + Expression::intOf(1);
	EXPECT_TRUE(evaluateConstExpr(sum, sum.top).isUndef());
	EXPECT_FALSE(is_clean());
	flag_internal(-1);
	ASSERT_TRUE(is_clean());
	ASSERT_FALSE(checkTypes(sum, {}).empty());
	expectInteger(evaluateConstExpr(sum, sum.top), 8);
}

struct RecordingCaller {
	vector<int> calls;

	Value evaluateCallConstExpr(int id, vector<Value> args) {
		calls.push_back(id);
		if (id == 10 and args.empty()) {
			return Value::boolOf(true);
		}
		if (args.size() == 1) {
			if (id == 7) {
				return args[0] + Value::intOf(1);
			}
			if (id == 8) {
				return args[0] * Value::intOf(2);
			}
			if (id == 17 or id == 24) {
				return args[0];
			}
		}
		ADD_FAILURE() << "unexpected call to " << id;
		return Value::undef();
	}

	ValRef evaluateCall(int id, vector<ValRef> args) {
		if (id == 33 and args.size() == 2) {
			calls.push_back(id);
			EXPECT_EQ(args[0].ref.uid, 0u);
			EXPECT_EQ(args[1].ref.uid, 1u);
			return args[1];
		}
		vector<Value> values;
		for (const ValRef &arg : args) {
			values.push_back(arg.val);
		}
		return evaluateCallConstExpr(id, values);
	}
};

TEST_F(TermRegistry, EligibilityDependsOnSpecializationAndOnlyLimitsConstantDispatch) {
	RecordingCaller caller;
	for (int width : {8, 16}) {
		Expression expr = call("foo", {call("ready", {})}, {Expression::intOf(width)});
		ASSERT_TRUE(checkTypes(expr, {}, *this) == flag);
		EXPECT_FALSE(expr.isConstant());
		EXPECT_EQ(expr.isConstant(*this), width == 8);
		EXPECT_TRUE(areSame(evaluate(expr, expr.top, State(), TypeSet(), caller).val, Value::boolOf(true)));
		caller.calls.clear();
		ASSERT_TRUE(checkTypes(expr, {}, *this, caller) == flag);
		if (width == 8) {
			EXPECT_EQ(caller.calls, vector<int>({10, 17}));
			ASSERT_TRUE(expr.top.isConst());
			EXPECT_TRUE(expr.top.cnst.signature == flag);
			EXPECT_EQ(expr.size(), 0u);
		} else {
			EXPECT_EQ(caller.calls, vector<int>({10}));
			ASSERT_TRUE(expr.top.isExpr());
			EXPECT_EQ(expr.size(), 1u);
			EXPECT_TRUE(evaluateConstExpr(expr, expr.top, *this, caller).isUndef());
			EXPECT_FALSE(is_clean());
			flag_errors(-1);
			EXPECT_EQ(caller.calls, vector<int>({10}));
		}
		EXPECT_TRUE(is_clean());
		caller.calls.clear();
	}
	EXPECT_EQ(selections, 4);
}

TEST_F(TermRegistry, RequiresRegistryForDirectConstantDispatch) {
	RecordingCaller caller;
	Expression expr = call("ready", {});
	ASSERT_TRUE(checkTypes(expr, {}, *this) == flag);
	EXPECT_TRUE(evaluateConstExpr(expr, expr.top, TypeSet(), caller).isUndef());
	EXPECT_FALSE(is_clean());
	flag_internal(-1);
	EXPECT_TRUE(is_clean());
	EXPECT_TRUE(caller.calls.empty());
}

TEST_F(TermRegistry, KeepsEligibleCallsWithRuntimeInputs) {
	RecordingCaller caller;
	Expression expr = call("foo", {Expression::varOf(0)}, {Expression::intOf(8)});
	EXPECT_TRUE(checkTypes(expr, {flag}, *this, caller) == flag);
	EXPECT_TRUE(expr.top.isExpr());
	EXPECT_FALSE(expr.isConstant(*this));
	EXPECT_TRUE(caller.calls.empty());
	EXPECT_TRUE(is_clean());
}

TEST_F(TermRegistry, FoldsSharedMemberCallBeforeEnclosingInvocation) {
	RecordingCaller caller;
	SimpleOperationSet ops;
	Operand three = Operand::intOf(3);
	Operand four = ops.pushExpr(Operation(Operation::CALL, {Operand::labelOf("increment"), three}));
	Operand width = ops.pushExpr(Operation(Operation::MEMBER_CALL, {Operand::labelOf("twice"), four}));
	Operand fixed = ops.pushExpr(Operation(Operation::INVOKE, {Value::typeOf("fixed"), width}));
	vector<Operand> roots = {fixed, width, width};
	auto results = checkTypes(ops, roots, {}, *this, caller);
	EXPECT_EQ(caller.calls, vector<int>({7, 8}));
	ASSERT_EQ(lookups.size(), 1u);
	ASSERT_EQ(lookups[0].params.size(), 1u);
	expectInteger(lookups[0].params[0], 8);
	EXPECT_TRUE(lookups[0].params[0].signature == word);
	EXPECT_TRUE(results[0] == Signature(Signature::REAL, 0));
	EXPECT_TRUE(results[1] == word);
	EXPECT_TRUE(roots[1] == roots[2]);
	EXPECT_EQ(ops.size(), 0u);
	EXPECT_TRUE(is_clean());
}

TEST_F(TermRegistry, EvaluatesReceiverBeforeMemberCall) {
	RecordingCaller caller;
	Expression expr = memberCall(call("increment", {Expression::intOf(3)}), "twice", {});
	ASSERT_TRUE(checkTypes(expr, {}, *this) == word);
	expectInteger(evaluateConstExpr(expr, expr.top, *this, caller), 8);
	expectInteger(evaluate(expr, expr.top, State(), TypeSet(), caller).val, 8);
	EXPECT_EQ(caller.calls, vector<int>({7, 8, 7, 8}));
	EXPECT_TRUE(is_clean());
}

TEST_F(TermRegistry, RuntimeMemberDispatchPreservesReferences) {
	RecordingCaller caller;
	Expression expr = memberCall(Expression::varOf(0), "select", {Expression::varOf(1)}, {Expression::intOf(8)});
	ASSERT_TRUE(checkTypes(expr, {port, word}, *this) == word);
	State inputs(0, Value::intOf(9));
	inputs.push_back(Value::intOf(4));
	ValRef result = evaluate(expr, expr.top, inputs, TypeSet(), caller);
	EXPECT_EQ(result.ref.uid, 1u);
	expectInteger(result.val, 4);
	EXPECT_EQ(caller.calls, vector<int>({33}));
	EXPECT_TRUE(is_clean());
}

TEST_F(TermRegistry, RejectsUnresolvedCallsBeforeDispatch) {
	RecordingCaller caller;
	for (Expression expr : {call("ready", {}), call("foo", {}, {Expression::intOf(8)}),
			memberCall(Expression::intOf(3), "twice", {}),
			Expression(Operation::CALL, vector<Operand>{Value::termOf("ready")})}) {
		EXPECT_TRUE(evaluateConstExpr(expr, expr.top, *this, caller).isUndef());
		EXPECT_FALSE(is_clean());
		flag_internal(-1);
		ASSERT_TRUE(is_clean());
		EXPECT_TRUE(evaluate(expr, expr.top, State(), *this, caller).val.isUndef());
		EXPECT_FALSE(is_clean());
		flag_internal(-1);
		ASSERT_TRUE(is_clean());
	}
	EXPECT_TRUE(caller.calls.empty());
	EXPECT_EQ(selections, 0);
}

TEST_F(TermRegistry, FailedCallStopsEnclosingLookupAndDispatch) {
	RecordingCaller caller;
	Expression bad = call("missing", {});
	Expression nested(Operation::MEMBER_CALL, vector<Expression>{Expression(Value::termOf("twice", 8)), bad});
	SignatureTemplate declaration("buffer", {nested});
	EXPECT_TRUE(declaration.evaluateConst(*this, caller).empty());
	EXPECT_FALSE(is_clean());
	flag_errors(-1);
	ASSERT_TRUE(is_clean());
	EXPECT_TRUE(declaration.evaluate(State(), *this, caller).empty());
	EXPECT_FALSE(is_clean());
	flag_internal(-1);
	ASSERT_TRUE(is_clean());
	EXPECT_TRUE(caller.calls.empty());
	EXPECT_TRUE(lookups.empty());
}

TEST_F(TermRegistry, ChecksConstantDeclarationCallsOnACopy) {
	RecordingCaller caller;
	SignatureTemplate declaration("fixed", {call("increment", {Expression::intOf(7)})});
	Signature result = declaration.evaluateConst(*this, caller);
	Value eight = Value::intOf(8);
	eight.signature = word;
	expectSignature(result, "fixed", {eight});
	EXPECT_EQ(caller.calls, vector<int>({7}));
	EXPECT_EQ(selections, 1);
	const Expression &original = declaration.params.front();
	ASSERT_TRUE(original.top.isExpr());
	EXPECT_EQ(original.getExpr(original.top.index)->operands.front().cnst.type, Value::LABEL);
	EXPECT_TRUE(is_clean());
}

TEST_F(TermRegistry, RejectsNonconstantDeclarationParametersBeforeTypeLookup) {
	RecordingCaller caller;
	Expression runtime = call("foo", {call("ready", {})}, {Expression::intOf(16)});
	SignatureTemplate declaration("buffer", {runtime});
	EXPECT_TRUE(declaration.evaluateConst(*this, caller).empty());
	EXPECT_FALSE(is_clean());
	flag_errors(-1);
	ASSERT_TRUE(is_clean());
	EXPECT_EQ(caller.calls, vector<int>({10}));
	SignatureTemplate missingCaller("buffer", {call("ready", {})});
	EXPECT_TRUE(missingCaller.evaluateConst(*this).empty());
	EXPECT_FALSE(is_clean());
	flag_errors(-1);
	EXPECT_TRUE(is_clean());
	EXPECT_TRUE(lookups.empty());
}

TEST_F(ArithmeticType, ChecksDeclarationArithmeticBeforeTypeLookup) {
	Expression one = Expression::intOf(1);
	Expression real = Expression::realOf(2.5);
	for (Expression arg : {one + real, real + one, Expression::U(Value::INT), Expression::varOf(0)}) {
		SignatureTemplate declaration("fixed", {arg});
		EXPECT_TRUE(declaration.evaluateConst(*this).empty());
		EXPECT_FALSE(is_clean());
		flag_errors(-1);
		ASSERT_TRUE(is_clean());
		EXPECT_TRUE(lookups.empty());
	}
	SignatureTemplate valid("fixed", {Expression::intOf(7) + one});
	expectSignature(valid.evaluateConst(*this), "fixed", {Value::intOf(8)});
	EXPECT_TRUE(is_clean());
}

TEST_F(TermRegistry, EvaluatesCallsInTypeParametersAndMembers) {
	RecordingCaller caller;
	Expression width = call("increment", {Expression::intOf(7)});
	Expression bound = call("increment", {Expression::intOf(3)});
	Expression initial = call("increment", {Expression::intOf(9)});
	for (Expression *expr : {&width, &bound, &initial}) {
		ASSERT_TRUE(checkTypes(*expr, {}, *this) == word);
	}
	SignatureTemplate buffer("buffer", {width}, {bound});
	TypeTemplate declaration("Block",
		{InstanceTemplate("size", SignatureTemplate("Word"), initial)},
		{InstanceTemplate("data", buffer)});
	EXPECT_FALSE(declaration.isConst());
	EXPECT_TRUE(declaration.isConst(*this));
	for (bool constant : {true, false}) {
		Type result = constant ? declaration.evaluateConst(*this, caller) : declaration.evaluate(State(), *this, caller);
		ASSERT_EQ(result.params.size(), 1u);
		expectInteger(result.params[0].defaultValue, 10);
		ASSERT_EQ(result.members.size(), 1u);
		Value eight = Value::intOf(8);
		if (constant) {
			eight.signature = word;
		}
		expectSignature(result.members[0].type, "buffer", {eight}, {4});
	}
	EXPECT_TRUE(is_clean());
}

TEST_F(TermRegistry, InvokesTemplateWithConstantCallResult) {
	RecordingCaller caller;
	Expression width = call("increment", {Expression::intOf(7)});
	ASSERT_TRUE(checkTypes(width, {}, *this) == word);
	Expression expr = invoke(Expression(Value::typeOf("fixed")), {width});
	ASSERT_FALSE(checkTypes(expr, {}, *this, caller).empty());
	Value result = evaluateConstExpr(expr, expr.top, *this, caller);
	ASSERT_EQ(result.type, Value::TYPE);
	Value eight = Value::intOf(8);
	eight.signature = word;
	expectSignature(result.signature, "fixed", {eight});
}

Expression fixedInvocation() {
	return invoke(Expression(Value::typeOf("fixed")), {Expression::intOf(8)});
}

TEST_F(ArithmeticType, ChecksNestedInvocationsAfterSubstitutionWithoutTidy) {
	Expression width = Expression::varOf(0) + Expression::intOf(1);
	Expression data = invoke(Expression(Value::typeOf("fixed")), {width});
	Expression channel = invoke(Expression(Value::typeOf("chan")), {data});
	channel.substitute({0}, {Expression::intOf(7)});
	Signature result = arithmetic::checkTypes(channel, {}, *this);
	ASSERT_TRUE(channel.top.isConst());
	EXPECT_TRUE(areSame(channel.top.cnst, Value::typeOf("chan", 1)));
	EXPECT_EQ(channel.size(), 0u);
	ASSERT_EQ(lookups.size(), 2u);
	expectSignature(Signature(Signature::REAL, 0), "fixed", {Value::intOf(8)});
	expectSignature(result, "chan", {Value::typeOf("fixed", Signature(Signature::REAL, 0))});
	EXPECT_TRUE(arithmetic::checkTypes(channel, {}) == result);
	EXPECT_TRUE(is_clean());
}

TEST_F(ArithmeticType, PreservesArrayTypeThroughSpecialization) {
	Expression word = invoke(Expression(Value::typeOf("fixed", -1, {4})), {Expression::intOf(8)});
	Expression channel = invoke(Expression(Value::typeOf("chan")), {word});
	Signature result = arithmetic::checkTypes(channel, {}, *this);
	ASSERT_EQ(lookups.size(), 2u);
	expectSignature(result, "chan", {Value::typeOf("fixed", Signature(Signature::REAL, 0, {4}))});
	EXPECT_TRUE(is_clean());
}

TEST_F(ArithmeticType, RechecksFoldedStructureWithoutRegistry) {
	Expression point = invoke(Expression(Value::structOf("Point", {1})), {Expression::intOf(8)});
	Signature result = arithmetic::checkTypes(point, {}, *this);
	ASSERT_EQ(lookups.size(), 1u);
	expectSignature(result, "Point", {Value::intOf(8)});
	ASSERT_TRUE(point.top.isConst());
	EXPECT_TRUE(areSame(point.top.cnst, Value::structOf("Point", {1}, result.id)));
	Signature rechecked = arithmetic::checkTypes(point, {});
	ASSERT_FALSE(rechecked.empty());
	EXPECT_TRUE(rechecked == result);
	EXPECT_TRUE(is_clean());
}

TEST_F(ArithmeticType, RejectsStructuresWithoutResolvedIdentity) {
	for (Expression expr : {Expression::structOf("Point", {1}), Expression::structOf("", {1})}) {
		EXPECT_TRUE(arithmetic::checkTypes(expr, {}, *this).empty());
		EXPECT_FALSE(is_clean());
		flag_internal(-1);
		ASSERT_TRUE(is_clean());
	}
	EXPECT_TRUE(lookups.empty());
}

TEST_F(ArithmeticType, SharesFoldedParametersAndResolvedIdentities) {
	SimpleOperationSet ops;
	Operand width = ops.pushExpr(Operation(Operation::MULTIPLY, {Operand::intOf(2), Operand::intOf(4)}));
	Operand word = ops.pushExpr(Operation(Operation::INVOKE, {Value::typeOf("fixed"), width}));
	Operand channel = ops.pushExpr(Operation(Operation::INVOKE, {Value::typeOf("chan"), word}));
	Operand term(Value::termOf("foo", 42));
	vector<Operand> roots = {channel, term, width, word, channel};
	auto results = arithmetic::checkTypes(ops, roots, {}, *this);
	ASSERT_EQ(results.size(), roots.size());
	ASSERT_EQ(lookups.size(), 2u);
	EXPECT_EQ(ops.size(), 0u);
	expectSignature(results[3], "fixed", {Value::intOf(8)});
	expectSignature(results[0], "chan", {Value::typeOf("fixed", Signature(Signature::REAL, results[3].id))});
	EXPECT_TRUE(results[1] == Signature(Signature::TERM, 42));
	EXPECT_TRUE(areSame(roots[1].cnst, Value::termOf("foo", 42)));
	EXPECT_TRUE(results[2] == Signature(Signature::INTEGER));
	EXPECT_TRUE(roots[2] == Operand::intOf(8));
	EXPECT_TRUE(results[4] == results[0]);
	EXPECT_TRUE(roots[4] == roots[0]);
	EXPECT_TRUE(is_clean());
}

TEST_F(ArithmeticType, ChecksConstantArithmeticInTheCommonNumericKind) {
	Expression one = Expression::intOf(1);
	Expression real = Expression::realOf(2.5);
	for (Expression sum : {Expression::realOf(1.0) + real, real + Expression::realOf(1.0)}) {
		EXPECT_TRUE(arithmetic::checkTypes(sum, {}) == Signature(Signature::REAL));
		EXPECT_TRUE(sum.top == Operand::realOf(3.5));
		EXPECT_EQ(sum.size(), 0u);
	}
	Expression value = -(Expression::intOf(9) - one) / Expression::intOf(3);
	EXPECT_TRUE(arithmetic::checkTypes(value, {}) == Signature(Signature::INTEGER));
	EXPECT_TRUE(value.top == Operand::intOf(-2));
	Expression remainder = Expression::intOf(9) % Expression::intOf(4);
	EXPECT_TRUE(arithmetic::checkTypes(remainder, {}) == Signature(Signature::INTEGER));
	EXPECT_TRUE(remainder.top == Operand::intOf(1));
	EXPECT_TRUE(is_clean());
}

TEST_F(ArithmeticType, ChecksInvocationFailuresOnceBeforeLookingUpConsumers) {
	Expression bad = invoke(Expression(Value::typeOf("")), {Expression::intOf(8)});
	Expression channel = invoke(Expression(Value::typeOf("chan")), {bad});
	Expression deferred = invoke(Expression(Value::typeOf("fixed")), {Expression::varOf(0)});
	Expression unknown = invoke(Expression(Value::typeOf("fixed")), {Expression::U(Value::INT)});
	for (Expression expr : {channel, deferred, unknown}) {
		EXPECT_TRUE(arithmetic::checkTypes(expr, {{Signature::TYPE, 7}}, *this).empty());
		EXPECT_TRUE(expr.isUndef());
		EXPECT_FALSE(is_clean());
		flag_internal(-1);
		ASSERT_TRUE(is_clean());
	}
	Expression missing = fixedInvocation();
	EXPECT_TRUE(arithmetic::checkTypes(missing, {}).empty());
	EXPECT_TRUE(missing.isUndef());
	EXPECT_FALSE(is_clean());
	flag_internal(-1);
	EXPECT_TRUE(is_clean());
	EXPECT_TRUE(lookups.empty());
}

TEST_F(ArithmeticType, RejectsInvalidArithmeticBeforeTemplateLookup) {
	Expression one = Expression::intOf(1);
	Expression maxInt = Expression::intOf(std::numeric_limits<int64_t>::max());
	Expression maxReal = Expression::realOf(std::numeric_limits<double>::max());
	for (Expression width : {one + Expression::realOf(2.5), Expression::realOf(2.5) + one,
			one + Expression::boolOf(true), maxInt + one,
			maxReal * Expression::realOf(2.0), one / Expression::intOf(0), one % Expression::realOf(2.0)}) {
		Expression expr = invoke(Expression(Value::typeOf("fixed")), {width});
		EXPECT_TRUE(arithmetic::checkTypes(expr, {}, *this).empty());
		EXPECT_TRUE(expr.isUndef());
		EXPECT_FALSE(is_clean());
		flag_errors(-1);
		ASSERT_TRUE(is_clean());
	}
	EXPECT_TRUE(lookups.empty());
}

TEST_F(ArithmeticType, DistinguishesResolvedTypeValuesFromData) {
	Expression expr = isValid(fixedInvocation());
	EXPECT_TRUE(arithmetic::checkTypes(expr, {}, *this).empty());
	EXPECT_FALSE(is_clean());
	flag_errors(-1);
	EXPECT_TRUE(is_clean());
	ASSERT_EQ(lookups.size(), 1u);
	EXPECT_EQ(lookups.front().name, "fixed");
}

TEST_F(ArithmeticType, TidyDefersInvocationsWithoutRegistry) {
	for (Expression expr : {fixedInvocation(), invoke(Expression(Value::typeOf("wire")), {})}) {
		expr.tidy();
		ASSERT_TRUE(expr.top.isExpr());
		EXPECT_EQ(expr.getExpr(expr.top.index)->func, Operation::INVOKE);
		expr.tidy(*this);
		ASSERT_TRUE(expr.top.isConst());
		EXPECT_EQ(expr.top.cnst.type, Value::TYPE);
		EXPECT_EQ(expr.size(), 0u);
	}
	ASSERT_EQ(lookups.size(), 2u);
	EXPECT_EQ(lookups[0].name, "fixed");
	EXPECT_EQ(lookups[1].name, "wire");
	EXPECT_TRUE(lookups[1].params.empty());
}

TEST_F(ArithmeticType, TidySpecializesNestedInvocationsAfterSubstitution) {
	Expression width = Expression::varOf(0) + Expression::intOf(1);
	Expression data = invoke(Expression(Value::typeOf("fixed")), {width});
	Expression channel = invoke(Expression(Value::typeOf("chan")), {data});
	channel.tidy(*this);
	EXPECT_TRUE(lookups.empty());
	ASSERT_TRUE(channel.top.isExpr());

	channel.substitute({0}, {Expression::intOf(7)});
	channel.tidy(*this);
	ASSERT_TRUE(channel.top.isConst());
	EXPECT_TRUE(areSame(channel.top.cnst, Value::typeOf("chan", 1)));
	EXPECT_EQ(channel.size(), 0u);
	expectSignature(Signature(Signature::REAL, 0), "fixed", {Value::intOf(8)});
	expectSignature(Signature(Signature::TYPE, 1), "chan", {Value::typeOf("fixed", Signature(Signature::REAL, 0))});
	channel.tidy(*this);
	EXPECT_EQ(lookups.size(), 2u);
}

TEST_F(ArithmeticType, TidyDefersUnresolvedParameters) {
	for (Expression param : {Expression::varOf(0), Expression(Value::typeOf("T")),
			Expression(Value::termOf("f")), Expression::arrOf({Value::typeOf("T")}),
			Expression::U(Value::INT)}) {
		Expression expr = invoke(Expression(Value::typeOf("buffer")), {param});
		expr.tidy(*this);
		ASSERT_TRUE(expr.top.isExpr());
		EXPECT_EQ(expr.getExpr(expr.top.index)->func, Operation::INVOKE);
	}
	EXPECT_TRUE(lookups.empty());
}

TEST_F(ArithmeticType, DeclarationLookupNeverFallsBackToTerms) {
	SignatureTemplate missing("", {Expression::intOf(8)});
	for (bool constant : {true, false}) {
		Signature result = constant ? missing.evaluateConst(*this) : missing.evaluate(State(), *this, Caller());
		EXPECT_TRUE(result.empty());
		EXPECT_FALSE(is_clean());
		flag_errors(-1);
		ASSERT_TRUE(is_clean());
	}
}

TEST_F(ArithmeticType, RejectsTermsAsTypeParameters) {
	Value term = Value::termOf("foo", 42);
	for (Value param : {term, Value::arrOf({term})}) {
		SignatureTemplate declaration("chan", {Expression(param)});
		for (bool constant : {true, false}) {
			Signature result = constant ? declaration.evaluateConst(*this) : declaration.evaluate(State(), *this, Caller());
			EXPECT_TRUE(result.empty());
			EXPECT_FALSE(is_clean());
			flag_errors(-1);
			ASSERT_TRUE(is_clean());
		}
		Expression expr = invoke(Expression(Value::typeOf("chan")), {Expression(param)});
		EXPECT_TRUE(arithmetic::checkTypes(expr, {}, *this).empty());
		EXPECT_TRUE(expr.isUndef());
		EXPECT_FALSE(is_clean());
		flag_errors(-1);
		ASSERT_TRUE(is_clean());
	}
	EXPECT_TRUE(lookups.empty());
}

void expectInvocationFailure(Expression expr, TypeSet types, bool requireConcrete) {
	ASSERT_TRUE(is_clean());
	expr.tidy(types, requireConcrete);
	EXPECT_FALSE(is_clean());
	flag_internal(-1);
	ASSERT_TRUE(is_clean());
	EXPECT_TRUE(expr.isUndef());
}

TEST_F(ArithmeticType, RequireConcreteResolvesAndPreservesConstants) {
	Expression expr = fixedInvocation();
	expr.tidy(*this, true);
	ASSERT_TRUE(expr.top.isConst());
	EXPECT_TRUE(areSame(expr.top.cnst, Value::typeOf("fixed", Signature(Signature::REAL, 0))));
	expr.tidy(TypeSet(), true);
	ASSERT_TRUE(expr.top.isConst());
	EXPECT_TRUE(areSame(expr.top.cnst, Value::typeOf("fixed", Signature(Signature::REAL, 0))));
	EXPECT_EQ(lookups.size(), 1u);
	EXPECT_TRUE(is_clean());
}

TEST_F(ArithmeticType, RequireConcreteRejectsDeferredInvocations) {
	Expression data = invoke(Expression(Value::typeOf("fixed")), {Expression::varOf(0)});
	Expression channel = invoke(Expression(Value::typeOf("chan")), {data});
	expectInvocationFailure(data, *this, true);
	expectInvocationFailure(channel, *this, true);
	expectInvocationFailure(fixedInvocation(), TypeSet(), true);
	EXPECT_TRUE(lookups.empty());
}

TEST_F(ArithmeticType, FailedLookupsReportOnceInEitherMode) {
	Expression unnamed = invoke(Expression(Value::typeOf("")), {Expression::intOf(8)});
	Expression channel = invoke(Expression(Value::typeOf("chan")), {unnamed});
	for (bool requireConcrete : {false, true}) {
		expectInvocationFailure(unnamed, *this, requireConcrete);
		expectInvocationFailure(channel, *this, requireConcrete);
	}
	EXPECT_TRUE(lookups.empty());
}

TEST_F(ArithmeticType, InvocationDoesNotSpecializeTerms) {
	for (Value target : {Value::termOf("foo"), Value::termOf("foo", 42)}) {
		Expression expr = invoke(Expression(target), {Expression::intOf(8)});
		expr.tidy(*this);
		ASSERT_TRUE(expr.top.isExpr());
		expectInvocationFailure(expr, *this, true);
		EXPECT_TRUE(arithmetic::checkTypes(expr, {}, *this).empty());
		EXPECT_TRUE(expr.isUndef());
		EXPECT_FALSE(is_clean());
		flag_internal(-1);
		ASSERT_TRUE(is_clean());

		EXPECT_TRUE(arithmetic::invoke(target, {Value::intOf(8)}, *this).isUnstable());
		EXPECT_FALSE(is_clean());
		flag_errors(-1);
		ASSERT_TRUE(is_clean());
	}
	EXPECT_TRUE(lookups.empty());
}

TEST_F(ArithmeticType, PreservesInvocationParameterOrderAndDependencies) {
	Expression width = Expression::varOf(0) + Expression::intOf(1);
	Expression offset = Expression::varOf(1) - Expression::intOf(3);
	Expression expr = invoke(Expression(Value::typeOf("fixed")), {width, offset, Expression::intOf(2)});
	EXPECT_FALSE(expr.isConstant());
	State inputs(0, Value::intOf(7));
	inputs.push_back(Value::intOf(1));
	Value result = evaluate(expr, expr.top, inputs, *this).val;
	ASSERT_EQ(result.type, Value::TYPE);
	expectFixedSignature(result.signature, "fixed", 8, -2, 2);
}

TEST_F(ArithmeticType, EvaluatesNestedConstantInvocationsInsideOut) {
	Expression channel = invoke(Expression(Value::typeOf("chan")), {fixedInvocation()});
	ASSERT_FALSE(checkTypes(channel, {}, *this).empty());
	Value result = evaluateConstExpr(channel, channel.top, *this);

	ASSERT_EQ(lookups.size(), 2u);
	EXPECT_EQ(lookups[0].name, "fixed");
	ASSERT_EQ(lookups[0].params.size(), 1u);
	expectInteger(lookups[0].params[0], 8);
	EXPECT_EQ(lookups[1].name, "chan");
	ASSERT_EQ(lookups[1].params.size(), 1u);
	EXPECT_TRUE(areSame(lookups[1].params[0], Value::typeOf("fixed", Signature(Signature::REAL, 0))));
	EXPECT_TRUE(areSame(result, Value::typeOf("chan", 1)));
}

TEST_F(ArithmeticType, ResolvesConstantSignatureArgument) {
	Signature channel = chanSignature(fixedInvocation()).evaluateConst(*this);
	expectSignature(channel, "chan", {Value::typeOf("fixed", Signature(Signature::REAL, 0))});
}

TEST_F(ArithmeticType, ChecksSuppliedDefaultsBeforeEvaluation) {
	Expression one = Expression::intOf(1);
	Expression half = Expression::realOf(2.5);
	for (Expression expr : {one + half, half + one}) {
		InstanceTemplate declaration("x", fixedSignature(8), expr);
		EXPECT_TRUE(declaration.evaluateConst(*this).defaultValue.isUndef());
		EXPECT_FALSE(is_clean());
		flag_errors(-1);
		ASSERT_TRUE(is_clean());
	}
}

TEST_F(BooleanTyping, BindsLiteralDefaultsOnCopies) {
	for (Expression literal : {Expression::intOf(8), Expression::realOf(2.5)}) {
		InstanceTemplate declaration("x", fixedSignature(8), literal);
		Instance result = declaration.evaluateConst(*this);
		ASSERT_FALSE(result.defaultValue.isUndef());
		EXPECT_TRUE(result.defaultValue.signature == result.type);
		EXPECT_TRUE(sameData(result.defaultValue, literal.top.cnst.type == Value::REAL ? Value::realOf(2.0) : Value::intOf(8)));
		EXPECT_TRUE(sameData(declaration.defaultValue.top.cnst, literal.top.cnst));
		EXPECT_TRUE(declaration.defaultValue.top.cnst.signature.empty());
	}
	InstanceTemplate flag("flag", boolSignature(), Expression::boolOf(true));
	Instance result = flag.evaluateConst(*this);
	EXPECT_TRUE(result.defaultValue.signature == result.type);
	EXPECT_TRUE(InstanceTemplate("x", fixedSignature(8)).evaluateConst(*this).defaultValue.isUndef());
	EXPECT_TRUE(is_clean());
}

TEST_F(BooleanTyping, RejectsIncompatibleDefaultKindsAndBounds) {
	Value array = Value::arrOf({Value::boolOf(true)});
	array.signature = Signature(Signature::BOOL, boolId, {1});
	for (const auto &declaration : {
			InstanceTemplate("flag", boolSignature(), Expression::intOf(1)),
			InstanceTemplate("element", typeSignature(), Expression::intOf(1)),
			InstanceTemplate("x", fixedSignature(8), fixedInvocation()),
			InstanceTemplate("flags", SignatureTemplate("bool", {}, {Expression::intOf(2)}), Expression(array))}) {
		Instance result = declaration.evaluateConst(*this);
		EXPECT_FALSE(result.type.empty());
		EXPECT_TRUE(result.defaultValue.isUndef());
		EXPECT_FALSE(is_clean());
		flag_errors(-1);
		ASSERT_TRUE(is_clean());
	}
}

TEST_F(TermRegistry, RequiresExactTypeForFoldedDefault) {
	RecordingCaller caller;
	Expression initial = call("increment", {Expression::intOf(7)});
	InstanceTemplate declaration("size", SignatureTemplate("Word"), initial);
	Instance result = declaration.evaluateConst(*this, caller);
	EXPECT_TRUE(result.defaultValue.signature == word);
	EXPECT_TRUE(is_clean());
	InstanceTemplate mismatch("size", ufixedSignature(16), initial);
	EXPECT_TRUE(mismatch.evaluateConst(*this, caller).defaultValue.isUndef());
	EXPECT_FALSE(is_clean());
	flag_errors(-1);
	ASSERT_TRUE(is_clean());
	InstanceTemplate missing("size", SignatureTemplate(""), initial);
	EXPECT_TRUE(missing.evaluateConst(*this, caller).type.empty());
	EXPECT_EQ(caller.calls, vector<int>({7, 7}));
	flag_errors(-1);
	EXPECT_TRUE(is_clean());
}

TEST_F(ArithmeticType, ResolvesConstantInstanceDefault) {
	InstanceTemplate declaration("element", typeSignature(), fixedInvocation());
	Instance instance = declaration.evaluateConst(*this);
	ASSERT_EQ(instance.defaultValue.type, Value::TYPE);
	expectSignature(instance.defaultValue.signature, "fixed", {Value::intOf(8)});
}

TEST_F(ArithmeticType, ResolvesInvocationBeforeCheckingBoundKind) {
	SignatureTemplate declaration("wire", {}, {fixedInvocation()});
	ASSERT_TRUE(is_clean());
	Signature signature = declaration.evaluateConst(*this);
	EXPECT_FALSE(is_clean());
	flag_errors(-1);
	EXPECT_TRUE(is_clean());
	EXPECT_TRUE(signature.empty());
	ASSERT_EQ(lookups.size(), 2u);
	EXPECT_EQ(lookups[1].name, "fixed");
}

TEST_F(ArithmeticType, EvaluatesSignatureParametersAndBoundsSeparately) {
	State values;
	values.push_back(Value::intOf(4));
	values.push_back(Value::intOf(8));

	SignatureTemplate declaration("buffer",
		{Expression::varOf(1) + Expression::intOf(1)},
		{Expression::varOf(0), Expression::intOf(2)});
	Signature signature = declaration.evaluate(values, *this, Caller());

	expectSignature(signature, "buffer", {Value::intOf(9)}, {4, 2});
}

TEST_F(ArithmeticType, ChecksConstantBoundArithmeticBeforeRangeValidation) {
	Expression one = Expression::intOf(1);
	Expression real = Expression::realOf(2.5);
	for (Expression bound : {one + real, real + one, Expression::varOf(0)}) {
		SignatureTemplate declaration("wire", {}, {one, bound});
		Signature result = declaration.evaluateConst(*this);
		EXPECT_TRUE(result.empty());
		EXPECT_TRUE(result.bounds.empty());
		EXPECT_FALSE(is_clean());
		flag_errors(-1);
		ASSERT_TRUE(is_clean());
	}
	SignatureTemplate valid("wire", {}, {Expression::intOf(7) + one});
	expectSignature(valid.evaluateConst(*this), "wire", {}, {8});
	EXPECT_TRUE(is_clean());
}

TEST_F(TermRegistry, ChecksConstantBoundsOnCopiesAndStopsAtFirstFailure) {
	RecordingCaller caller;
	Expression seven = Expression::intOf(7);
	Expression bound = call("increment", {seven});
	SignatureTemplate valid("wire", {}, {bound});
	expectSignature(valid.evaluateConst(*this, caller), "wire", {}, {8});
	EXPECT_EQ(caller.calls, vector<int>({7}));
	const Expression &original = valid.bounds.front();
	ASSERT_TRUE(original.top.isExpr());
	EXPECT_EQ(original.getExpr(original.top.index)->operands.front().cnst.type, Value::LABEL);

	SignatureTemplate invalid("wire", {}, {seven, call("test", {seven}), bound});
	Signature result = invalid.evaluateConst(*this, caller);
	EXPECT_TRUE(result.empty());
	EXPECT_TRUE(result.bounds.empty());
	EXPECT_FALSE(is_clean());
	flag_errors(-1);
	EXPECT_TRUE(is_clean());
	EXPECT_EQ(selections, 2);
	EXPECT_EQ(caller.calls, vector<int>({7}));
}

TEST_F(ArithmeticType, AcceptsZeroAndMaximumArrayBounds) {
	const int maximum = std::numeric_limits<int>::max();
	SignatureTemplate declaration("wire", {}, {Expression::intOf(0), Expression::intOf(maximum)});
	expectSignature(declaration.evaluateConst(*this), "wire", {}, {0, maximum});
	expectSignature(declaration.evaluate(State(), *this, Caller()), "wire", {}, {0, maximum});
	EXPECT_TRUE(is_clean());
}

TEST_F(ArithmeticType, RejectsInvalidArrayBoundsWithoutPartialSignatures) {
	for (const Expression &bound : {Expression::boolOf(true), Expression::realOf(1.5),
			Expression::U(Value::INT), Expression::intOf(-1),
			Expression::intOf(int64_t(std::numeric_limits<int>::max()) + 1)}) {
		SignatureTemplate declaration("wire", {}, {Expression::intOf(4), bound});
		for (bool constant : {true, false}) {
			ASSERT_TRUE(is_clean());
			Signature signature = constant ? declaration.evaluateConst(*this)
				: declaration.evaluate(State(), *this, Caller());
			EXPECT_FALSE(is_clean());
			flag_errors(-1);
			EXPECT_TRUE(signature.empty());
			EXPECT_TRUE(signature.bounds.empty());
		}
	}
}

TEST_F(ArithmeticType, ResolvesConstantSignatureWithMixedArguments) {
	SignatureTemplate declaration("buffer", {Expression::intOf(12), Expression::boolOf(true)},
		{Expression::intOf(3), Expression::intOf(5)});
	Signature signature = declaration.evaluateConst(*this);
	expectSignature(signature, "buffer", {Value::intOf(12), Value::boolOf(true)}, {3, 5});
}

TEST_F(ArithmeticType, EvaluatesTypeParametersAndMembers) {
	State values;
	values.push_back(Value::intOf(13));

	TypeTemplate declaration("register",
		{InstanceTemplate("width", ufixedSignature(Expression::intOf(16)), Expression::varOf(0))},
		{InstanceTemplate("data", fixedSignature(Expression::varOf(0), Expression::intOf(-2))),
		 InstanceTemplate("ready", boolSignature(), Expression::boolOf(false))});
	Type type = declaration.evaluate(values, *this, Caller());

	EXPECT_EQ(type.name, "register");
	ASSERT_EQ(type.params.size(), 1u);
	EXPECT_EQ(type.params[0].name, "width");
	expectFixedSignature(type.params[0].type, "ufixed", 16, 0, 2);
	expectInteger(type.params[0].defaultValue, 13);
	ASSERT_EQ(type.members.size(), 2u);
	EXPECT_EQ(type.members[0].name, "data");
	expectFixedSignature(type.members[0].type, "fixed", 13, -2, 2);
	EXPECT_TRUE(type.members[0].defaultValue.isUndef());
	EXPECT_EQ(type.members[1].name, "ready");
	expectSignature(type.members[1].type, "bool");
	ASSERT_EQ(type.members[1].defaultValue.type, Value::BOOL);
	EXPECT_FALSE(type.members[1].defaultValue.bval);
}

TEST_F(ArithmeticType, EvaluatesBuiltinSignatures) {
	expectSignature(typeSignature().evaluateConst(*this), "type");
	expectSignature(wireSignature().evaluateConst(*this), "wire");
	expectSignature(boolSignature().evaluateConst(*this), "bool");

	Value wire = Value::typeOf("wire", 1);
	State values(0, wire);
	expectSignature(chanSignature(Expression::varOf(0)).evaluate(values, *this, Caller()), "chan", {wire});
	expectSignature(chanSignature(wire).evaluateConst(*this), "chan", {wire});

	expectFixedSignature(ufixedSignature(16).evaluateConst(*this), "ufixed", 16, 0, 2);
	expectFixedSignature(fixedSignature(32, -4, 10).evaluateConst(*this), "fixed", 32, -4, 10);
	expectFixedSignature(fixedSignature(Expression::intOf(32), Expression::intOf(-4),
		Expression::intOf(10)).evaluate(State(), *this, Caller()), "fixed", 32, -4, 10);
}

TEST_F(ArithmeticType, DeclaresBuiltinTypeParameters) {
	for (const TypeTemplate &declaration : {typeType(), wireType(), boolType()}) {
		Type type = declaration.evaluate(State(), *this, Caller());
		EXPECT_EQ(type.name, declaration.name);
		EXPECT_TRUE(type.params.empty());
		EXPECT_TRUE(type.members.empty());
	}

	Type channel = chanType().evaluate(State(), *this, Caller());
	EXPECT_EQ(channel.name, "chan");
	ASSERT_EQ(channel.params.size(), 1u);
	EXPECT_EQ(channel.params[0].name, "type");
	expectSignature(channel.params[0].type, "type");
	EXPECT_TRUE(channel.params[0].defaultValue.isUndef());
	EXPECT_TRUE(channel.members.empty());

	for (const TypeTemplate &declaration : {ufixedType(), fixedType()}) {
		SCOPED_TRACE(declaration.name);
		Type type = declaration.evaluate(State(), *this, Caller());
		EXPECT_EQ(type.name, declaration.name);
		EXPECT_TRUE(type.members.empty());
		ASSERT_EQ(type.params.size(), 3u);
		EXPECT_EQ(type.params[0].name, "width");
		expectFixedSignature(type.params[0].type, "ufixed", 16, 0, 2);
		EXPECT_TRUE(type.params[0].defaultValue.isUndef());
		EXPECT_EQ(type.params[1].name, "offset");
		expectFixedSignature(type.params[1].type, "fixed", 32, 0, 2);
		expectInteger(type.params[1].defaultValue, 0);
		EXPECT_EQ(type.params[2].name, "radix");
		expectFixedSignature(type.params[2].type, "ufixed", 8, 0, 2);
		expectInteger(type.params[2].defaultValue, 2);
	}
}

}
