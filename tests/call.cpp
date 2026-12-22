#include "type_fixtures.h"
#include <arithmetic/action.h>

namespace arithmetic_test {

TEST(CallBuilder, KeepsTargetParametersAndInputsInOrder) {
	Expression target = member(Expression::labelOf("geometry"), "distance");
	Expression expr = call(target, {Expression::varOf(1), Expression::varOf(0)},
		{Expression::intOf(8), Expression::intOf(2)});
	ASSERT_TRUE(expr.top.isExpr());
	const Operation &op = *expr.getExpr(expr.top.index);
	EXPECT_EQ(op.func, Operation::CALL);
	EXPECT_EQ(op.numParams, 2u);
	ASSERT_EQ(op.operands.size(), 5u);
	ASSERT_TRUE(op.operands[0].isExpr());
	const Operation &selection = *expr.getExpr(op.operands[0].index);
	EXPECT_EQ(selection.func, Operation::MEMBER);
	EXPECT_TRUE(selection.operands == vector<Operand>({Operand::labelOf("geometry"), Operand::labelOf("distance")}));
	EXPECT_TRUE(op.operands[1] == Operand::intOf(8));
	EXPECT_TRUE(op.operands[2] == Operand::intOf(2));
	EXPECT_TRUE(op.operands[3] == Operand::varOf(1));
	EXPECT_TRUE(op.operands[4] == Operand::varOf(0));
}

TEST(CallBuilder, RemapsSharedTargetForZeroInputCall) {
	Expression target = member(Expression::varOf(0), "ready");
	target.push(Operation::IDENTITY, {target.top});
	Expression source = call(target, {});
	Expression graph = member(Expression::varOf(1), "other");
	Operand root = graph.append(source);
	ASSERT_TRUE(root.isExpr());
	const Operation &op = *graph.getExpr(root.index);
	EXPECT_EQ(op.numParams, 0u);
	ASSERT_EQ(op.operands.size(), 1u);
	const Operand shared = op.operands[0];
	ASSERT_TRUE(shared.isExpr());
	const Operation &identity = *graph.getExpr(shared.index);
	ASSERT_EQ(identity.func, Operation::IDENTITY);
	ASSERT_EQ(identity.operands.size(), 1u);
	ASSERT_TRUE(identity.operands[0].isExpr());
	const Operation &selection = *graph.getExpr(identity.operands[0].index);
	EXPECT_TRUE(selection.operands == vector<Operand>({Operand::varOf(0), Operand::labelOf("ready")}));
	graph.push(Operation::CALL, {shared, Operand::varOf(2)});
	EXPECT_TRUE(graph.getExpr(graph.top.index)->operands[0] == graph.getExpr(root.index)->operands[0]);
}

struct StaticCalls : TermRegistry {
	mutable vector<int> owners;
	vector<int> sets;

	Member resolveMember(int owner, string name) const {
		owners.push_back(owner);
		if ((owner == -1 or owner == 10) and name == "Widget") return {Signature(Signature::TYPE, 11)};
		if (name == "read" and (owner == -1 or owner == 10 or owner == 11)) {
			return {Signature(Signature::OVERLOAD, owner == 11 ? 1 : 0)};
		}
		error("", "unknown function", __FILE__, __LINE__);
		return {};
	}

	int specializeTerm(int set, bool hasReceiver, vector<Value> params, vector<Signature> args) {
		sets.push_back(set);
		EXPECT_FALSE(hasReceiver);
		if (params.empty()) params.push_back(Value::intOf(8));
		if (args == vector<Signature>{flag} and params.size() == 1 and areSame(params[0], Value::intOf(8))) {
			return set == 0 ? 17 : 24;
		}
		error("", args.empty() ? "no matching overload" : "ambiguous overload", __FILE__, __LINE__);
		return -1;
	}
};

TEST_F(StaticCalls, UsesSelectedOwnerAndDefaultsOnce) {
	Expression a(Value::typeOf("A", 10)), b(Value::typeOf("B", 11));
	Expression x = Expression::varOf(0);
	vector<Expression> calls = {
		call("read", {x}),
		call(member(a, "read"), {x}, {Expression::intOf(7) + Expression::intOf(1)}),
		call(ident(member(b, "read")), {x}),
		call(member(member(a, "Widget"), "read"), {x}),
		call(Expression(Value::overload(1)), {x})
	};
	for (int pass = 0; pass < 2; ++pass) {
		for (size_t i = 0; i < calls.size(); ++i) {
			Expression &expr = calls[i];
			ASSERT_TRUE(checkTypes(expr, {flag}, *this) == flag);
			ASSERT_TRUE(expr.top.isExpr());
			const Operation &op = *expr.getExpr(expr.top.index);
			EXPECT_EQ(op.termId(), i < 2 ? 17 : 24);
			EXPECT_EQ(op.numParams, 0u);
			ASSERT_EQ(op.operands.size(), 2u);
			EXPECT_TRUE(op.operands[1] == x.top);
		}
	}
	EXPECT_EQ(owners, vector<int>({-1, 10, 11, 10, 11}));
	EXPECT_EQ(sets, vector<int>({0, 0, 1, 1, 1}));
	EXPECT_TRUE(is_clean());
}

TEST_F(StaticCalls, RejectsTypeNamesBeforeSpecialization) {
	Expression scope(Value::typeOf("A", 10));
	for (Expression expr : {call("Widget", {}), call(member(scope, "Widget"), {})}) {
		EXPECT_TRUE(checkTypes(expr, {}, *this).empty());
		ASSERT_FALSE(is_clean());
		flag_errors(-1);
		ASSERT_TRUE(is_clean());
	}
	EXPECT_TRUE(sets.empty());
	EXPECT_TRUE(queries.empty());
}

TEST_F(StaticCalls, StopsAtFirstFailedLookupWithoutFallback) {
	Expression scope(Value::typeOf("B", 11));
	Expression target = member(scope, "read");
	for (Expression expr : {call(member(scope, "missing"), {}), call(target, {}),
			call(target, {Expression::varOf(0)})}) {
		EXPECT_TRUE(checkTypes(expr, {word}, *this).empty());
		ASSERT_FALSE(is_clean());
		flag_errors(-1);
		ASSERT_TRUE(is_clean());
	}
	EXPECT_EQ(owners, vector<int>({11, 11, 11}));
	EXPECT_EQ(sets, vector<int>({1, 1}));
	EXPECT_TRUE(queries.empty());
}

struct InstanceCalls : TermRegistry {
	vector<int> calls;
	mutable int lookups = 0;

	void SetUp() override {
		entries = {
			{60, freeCall, "make", {}, {}, {port}},
			{61, port, "read", {}, {}, {flag}},
			{62, port, "read", {}, {flag}, {flag}},
			{63, freeCall, "read", {}, {flag}, {flag}},
			{64, freeCall, "read", {}, {word}, {flag}},
			{65, port, "read", {Value::intOf(8)}, {flag}, {flag}, true},
		};
	}

	Member resolveMember(int owner, string name) const {
		EXPECT_EQ(owner, port.id);
		EXPECT_EQ(name, "read");
		++lookups;
		return {Signature(Signature::OVERLOAD, 0)};
	}

	int specializeTerm(int set, bool hasReceiver, vector<Value> params, vector<Signature> args) {
		EXPECT_EQ(set, 0);
		int id = matchOverload(hasReceiver ? port : freeCall, "read", params, args);
		if (id < 0) error("", "no matching overload", __FILE__, __LINE__);
		return id;
	}

	Value evaluateCallConstExpr(int id, vector<Value> args) {
		calls.push_back(id);
		EXPECT_EQ(id, 65);
		EXPECT_EQ(args.size(), 2u);
		EXPECT_TRUE(args.at(0).signature == port);
		EXPECT_TRUE(args.at(0).arr.at(0).bval);
		EXPECT_TRUE(args.at(1).signature == flag);
		return args.at(1);
	}

	ValRef evaluateCall(int id, vector<ValRef> args) {
		calls.push_back(id);
		if (id == 60) return Value::structOf("Port", {Value::boolOf(true)}, port.id);
		EXPECT_TRUE(args.at(0).val.signature == port);
		EXPECT_EQ(args.size(), id == 61 ? 1u : 2u);
		return id == 61 ? args.at(0).val.arr.at(0) : args.at(1).val;
	}
};

TEST_F(InstanceCalls, RejectsEscapingSelectionsWithoutInvalidatingSharedCalls) {
	SimpleOperationSet ops;
	Operand method = ops.pushExpr(Operation(Operation::MEMBER, {Operand::varOf(0), Operand::labelOf("read")}));
	Operand wrapped = ops.pushExpr(Operation(method));
	Operand read = ops.pushExpr(Operation(Operation::CALL, {wrapped}));
	vector<Operand> roots = {method, wrapped, read};
	auto results = checkTypes(ops, roots, {port}, *this);
	ASSERT_EQ(results.size(), 3u);
	EXPECT_TRUE(results[0].empty());
	EXPECT_TRUE(results[1].empty());
	ASSERT_NE(ops.getExpr(method.index), nullptr);
	EXPECT_TRUE(roots[0] == method and roots[1] == method);
	EXPECT_TRUE(results[2] == flag);
	EXPECT_EQ(ops.getExpr(roots[2].index)->termId(), 61);
	EXPECT_FALSE(is_clean());
	flag_errors(-2);
	EXPECT_TRUE(is_clean());
}

TEST_F(InstanceCalls, PreservesSelectionForUncheckedConsumer) {
	SimpleOperationSet ops;
	Operand method = ops.pushExpr(Operation(Operation::MEMBER, {Operand::varOf(0), Operand::labelOf("read")}));
	Operand first = ops.pushExpr(Operation(Operation::CALL, {method}));
	Operand second = ops.pushExpr(Operation(Operation::CALL, {method}));
	for (Operand call : {first, second}) {
		vector<Operand> roots = {call};
		ASSERT_TRUE(checkTypes(ops, roots, {port}, *this).front() == flag);
		EXPECT_EQ(ops.getExpr(call.index)->termId(), 61);
		EXPECT_EQ(ops.getExpr(method.index) != nullptr, call == first);
	}
	EXPECT_TRUE(is_clean());
}

TEST_F(InstanceCalls, RejectsMethodAsExplicitInputBeforeOverloadMatching) {
	Expression method = member(Expression::varOf(0), "read");
	Expression expr = call(method, {ident(method)});
	EXPECT_TRUE(checkTypes(expr, {port}, *this).empty());
	EXPECT_EQ(selections, 0);
	EXPECT_FALSE(is_clean());
	flag_errors(-1);
	EXPECT_TRUE(is_clean());
}

TEST_F(InstanceCalls, FoldingAndRuntimeUseTheSameSpecializedInputs) {
	Value object = Value::structOf("Port", {Value::boolOf(true)}, port.id);
	Value arg = Value::boolOf(false);
	arg.signature = flag;
	Expression expr = call(member(Expression(object), "read"), {Expression(arg)}, {Expression::intOf(8)});
	ASSERT_TRUE(checkTypes(expr, {}, *this) == flag);
	ASSERT_TRUE(expr.top.isExpr());
	Value runtime = evaluate(expr, expr.top, State(), *this, *this).val;
	ASSERT_TRUE(checkTypes(expr, {}, *this, *this) == flag);
	ASSERT_TRUE(expr.top.isConst());
	EXPECT_TRUE(areSame(runtime, expr.top.cnst));
	EXPECT_TRUE(runtime.signature == flag);
	EXPECT_TRUE(runtime.isValid());
	EXPECT_FALSE(runtime.bval);
	EXPECT_EQ(calls, vector<int>({65, 65}));
	EXPECT_EQ(queries, vector<int>({65, 65}));
	EXPECT_EQ(lookups, 1);
	EXPECT_EQ(selections, 1);
	EXPECT_TRUE(is_clean());
}

TEST_F(InstanceCalls, CapturesSharedProducerOnceAcrossOverloads) {
	SimpleOperationSet ops;
	Operand object = ops.pushExpr(Operation(Operation::CALL, {Value::termOf("make", 60)}));
	Operand method = ops.pushExpr(Operation(Operation::MEMBER, {object, Operand::labelOf("read")}));
	Operand wrapped = ops.pushExpr(Operation(method));
	Operand first = ops.pushExpr(Operation(Operation::CALL, {wrapped}));
	Operand second = ops.pushExpr(Operation(Operation::CALL, {method, Operand::varOf(0)}));
	vector<Operand> roots = {first, second};
	for (int pass = 0; pass < 2; ++pass) {
		ASSERT_TRUE(checkTypes(ops, roots, {flag}, *this) == vector<Signature>({flag, flag}));
		EXPECT_EQ(lookups, 1);
		EXPECT_EQ(selections, 2);
		for (int i = 0; i < 2; ++i) {
			const Operation &op = *ops.getExpr(roots[i].index);
			EXPECT_EQ(op.termId(), 61 + i);
			ASSERT_EQ(op.operands.size(), 2u + i);
			EXPECT_TRUE(op.operands[1] == object);
		}
	}
	auto values = evaluate(ops, roots, State(0, Value::boolOf(false)), *this, *this);
	ASSERT_EQ(values.size(), 2u);
	ASSERT_EQ(calls.size(), 3u);
	EXPECT_EQ(calls.front(), 60);
	EXPECT_EQ(std::count(calls.begin(), calls.end(), 61), 1);
	EXPECT_EQ(std::count(calls.begin(), calls.end(), 62), 1);
	ASSERT_TRUE(values[0].val.isValid() and values[1].val.isValid());
	EXPECT_TRUE(values[0].val.bval);
	EXPECT_FALSE(values[1].val.bval);
	EXPECT_TRUE(is_clean());
}

TEST_F(InstanceCalls, PreservesRemappedConstantReceiverThroughPartialCleanup) {
	Value object = Value::structOf("Port", {Value::boolOf(true)}, port.id);
	Expression target = member(Expression::varOf(1), "read");
	Expression expr = call(ident(ident(target)), {Expression::varOf(0)}, {Expression::intOf(8)});
	expr.tidy(*this, false);
	ASSERT_TRUE(checkTypes(expr, {flag}, *this, {}, State(1, object)) == flag);
	const Operation &op = *expr.getExpr(expr.top.index);
	EXPECT_EQ(op.termId(), 65);
	EXPECT_EQ(op.numParams, 0u);
	ASSERT_EQ(op.operands.size(), 3u);
	EXPECT_TRUE(areSame(op.operands[1].cnst, object));
	EXPECT_TRUE(op.operands[2] == Operand::varOf(0));
	EXPECT_TRUE(is_clean());
}

TEST_F(InstanceCalls, FiltersStaticAndInstanceCandidatesBeforeMatching) {
	Expression object = member(Expression::varOf(0), "read");
	Expression type = member(Expression(Value::typeOf("Port", port.id)), "read");
	Expression x = Expression::varOf(1);
	Expression instance = call(object, {x}), shared = call(type, {x});
	ASSERT_TRUE(checkTypes(instance, {port, flag}, *this) == flag);
	ASSERT_TRUE(checkTypes(shared, {port, flag}, *this) == flag);
	EXPECT_EQ(instance.getExpr(instance.top.index)->termId(), 62);
	EXPECT_EQ(shared.getExpr(shared.top.index)->termId(), 63);
	for (Expression bad : {call(type, {}), call(object, {x})}) {
		EXPECT_TRUE(checkTypes(bad, {port, word}, *this).empty());
		EXPECT_FALSE(is_clean());
		flag_errors(-1);
		ASSERT_TRUE(is_clean());
	}
	EXPECT_EQ(selections, 4);
}

TEST_F(TermRegistry, ChecksLabelTargetsLikeNamedCalls) {
	Expression expr = call(Expression::labelOf("foo"), {Expression::varOf(0)}, {Expression::intOf(8)});
	ASSERT_TRUE(checkTypes(expr, {flag}, *this) == flag);
	ASSERT_TRUE(expr.top.isExpr());
	const Operation &op = *expr.getExpr(expr.top.index);
	EXPECT_EQ(op.termId(), 17);
	EXPECT_EQ(op.numParams, 0u);
	ASSERT_EQ(op.operands.size(), 2u);
	EXPECT_TRUE(op.operands[1] == Operand::varOf(0));
}

TEST_F(TermRegistry, SelectsSpecializationsFromBoundTemplateValues) {
	Value eight = Value::intOf(8), sixteen = Value::intOf(16);
	eight.signature = sixteen.signature = sample(UnsignedInteger);
	entries.push_back({41, freeCall, "foo", {eight}, {flag}, {flag}});
	entries.push_back({42, freeCall, "foo", {sixteen}, {flag}, {flag}});
	const Expression source = call("foo", {Expression::varOf(0)}, {Expression::varOf(1)});
	for (int id : {41, 42, 41}) {
		Expression expr = source;
		State parameters(1, id == 41 ? eight : sixteen);
		ASSERT_TRUE(checkTypes(expr, {flag}, *this, {}, parameters) == flag);
		ASSERT_TRUE(expr.top.isExpr());
		const Operation &op = *expr.getExpr(expr.top.index);
		EXPECT_EQ(op.termId(), id);
		EXPECT_EQ(op.numParams, 0u);
		ASSERT_EQ(op.operands.size(), 2u);
		EXPECT_TRUE(op.operands[1] == Operand::varOf(0));
	}
	EXPECT_EQ(selections, 3);
	const Operation &original = *source.getExpr(source.top.index);
	EXPECT_EQ(original.numParams, 1u);
	EXPECT_TRUE(original.operands.at(1) == Operand::varOf(1));
	EXPECT_TRUE(is_clean());
}

TEST_F(TermRegistry, SelectsOverloadsFromBoundArgumentSignatures) {
	const Signature byte = numeric(Signature::INTEGER, 8, 0, 2, false, 51);
	const Signature wide = sample(UnsignedInteger);
	entries.push_back({43, freeCall, "foo", {}, {byte}, {byte}});
	entries.push_back({44, freeCall, "foo", {}, {wide}, {wide}});
	const Expression source = call("foo", {Expression::varOf(0)});
	for (int id : {43, 44}) {
		Value value = Value::intOf(8);
		value.signature = id == 43 ? byte : wide;
		Expression expr = source;
		ASSERT_TRUE(checkTypes(expr, {}, *this, {}, State(0, value)) == value.signature);
		ASSERT_TRUE(expr.top.isExpr());
		const Operation &op = *expr.getExpr(expr.top.index);
		EXPECT_EQ(op.termId(), id);
		ASSERT_EQ(op.operands.size(), 2u);
		ASSERT_TRUE(op.operands[1].isConst());
		EXPECT_TRUE(areSame(op.operands[1].cnst, value));
	}
	EXPECT_EQ(selections, 2);
	EXPECT_TRUE(is_clean());
}

TEST_F(TermRegistry, SelectsStableSpecializationsAndOrderedOutputs) {
	TypeSet types(*this);
	vector<Value> width = {Value::intOf(8)};
	int set = types.resolveMember(-1, "foo").type.id;
	int first = types.specializeTerm(set, false, width, {flag});
	int second = types.specializeTerm(set, false, width, {word});
	EXPECT_EQ(first, 17);
	EXPECT_EQ(second, 23);
	EXPECT_EQ(types.specializeTerm(set, false, {Value::intOf(16)}, {flag}), 24);
	EXPECT_EQ(types.specializeTerm(set, false, width, {flag}), first);
	EXPECT_TRUE(types.termSignature(first).outputs == vector<Signature>({flag}));
	EXPECT_TRUE(types.termSignature(second).outputs == vector<Signature>({word, flag}));
	EXPECT_TRUE(is_clean());
}

TEST_F(TermRegistry, ReturnsInputsInExecutionOrder) {
	TypeSet types(*this);
	vector<Value> width = {Value::intOf(8)};
	int ready = types.specializeTerm(types.resolveMember(-1, "ready").type.id, false, {}, {});
	int foo = types.specializeTerm(types.resolveMember(-1, "foo").type.id, false, width, {word});
	int set = types.resolveMember(channel.id, "send").type.id;
	int send = types.specializeTerm(set, true, width, {word});
	EXPECT_TRUE(types.termSignature(ready).inputs.empty());
	EXPECT_TRUE(types.termSignature(foo).inputs == vector<Signature>({word}));
	EXPECT_TRUE(types.termSignature(send).inputs == vector<Signature>({channel, word}));
	EXPECT_EQ(selections, 3);
	EXPECT_TRUE(is_clean());
}

TEST_F(TermRegistry, SeparatesReceiverFromArguments) {
	TypeSet types(*this);
	vector<Value> width = {Value::intOf(8)};
	int set = types.resolveMember(channel.id, "send").type.id;
	int send = types.specializeTerm(set, true, width, {word});
	EXPECT_EQ(send, 31);
	EXPECT_TRUE(types.termSignature(send).outputs.empty());
	EXPECT_EQ(types.specializeTerm(types.resolveMember(port.id, "send").type.id, true, width, {word}), 32);
	EXPECT_NE(types.resolveMember(-1, "send").type.kind, Signature::OVERLOAD);
	EXPECT_LT(types.specializeTerm(set, true, width, {channel, word}), 0);
	EXPECT_LT(types.specializeTerm(set, true, width, {flag}), 0);
	EXPECT_LT(types.specializeTerm(set, true, width, {{Signature::REAL, Fixed, {1}}}), 0);
	EXPECT_LT(types.specializeTerm(set, true, {}, {word}), 0);
	EXPECT_TRUE(types.resolveMember(channel.id, "missing").type.empty());
	flag_errors(-5);
	EXPECT_TRUE(is_clean());
}

TEST_F(TermRegistry, ResolvesCopyWithFoldedParametersAndOriginalArgumentSignature) {
	Operation original(Operation::CALL, {Value::labelOf("foo"), Operand::exprOf(0), Operand::exprOf(1)});
	original.numParams = 1;
	Operation curr = original;
	curr.operands[1] = Operand::intOf(8);
	// The payload alone would infer an unconstrained bool instead of the registered flag.
	curr.operands[2] = Operand::boolOf(true);
	vector<pair<size_t, Signature>> casts;
	Signature result = curr.checkOperands(ConstOperationSet(), original, {}, {{Signature::INTEGER}, flag}, *this, casts);
	ASSERT_FALSE(result.empty());
	EXPECT_TRUE(result == flag);
	EXPECT_TRUE(casts.empty());
	EXPECT_EQ(curr.termId(), 17);
	ASSERT_EQ(curr.operands.size(), 2u);
	EXPECT_TRUE(curr.operands[1] == Operand::boolOf(true));
	EXPECT_EQ(original.numParams, 1u);
	EXPECT_TRUE(original.operands[1].isExpr());
	EXPECT_TRUE(original.operands[2].isExpr());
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
	expectInteger(op.operands[1].cnst, 3);
	EXPECT_TRUE(op.operands[1].cnst.signature == integer);
	EXPECT_TRUE(is_clean());
}

TEST_F(TermRegistry, PreservesMemberReceiverOnce) {
	Expression recv = Expression::varOf(0);
	Expression data = Expression::varOf(1);
	Expression width = Expression::intOf(8);
	Expression expr = call(member(recv, "send"), {data}, {width});
	for (int pass = 0; pass < 2; ++pass) {
		EXPECT_TRUE(checkTypes(expr, {port, word}, *this) == flag);
		const Operation &op = *expr.getExpr(expr.top.index);
		EXPECT_EQ(op.func, Operation::CALL);
		EXPECT_EQ(op.numParams, 0u);
		ASSERT_EQ(op.operands.size(), 3u);
		EXPECT_TRUE(areSame(op.operands[0].cnst, Value::termOf("send", 32)));
		EXPECT_TRUE(op.operands[1] == recv.top);
		EXPECT_TRUE(op.operands[2] == data.top);
		EXPECT_TRUE(is_clean());
	}
}

TEST_F(TermRegistry, RejectsZeroOutputs) {
	Expression expr = call(member(Expression::varOf(0), "send"), {Expression::varOf(1)}, {Expression::intOf(8)});
	EXPECT_TRUE(checkTypes(expr, {channel, word}, *this).empty());
	EXPECT_FALSE(is_clean());
	flag_errors(-1);
	ASSERT_TRUE(is_clean());
	const Operation &op = *expr.getExpr(expr.top.index);
	EXPECT_EQ(op.numParams, 1u);
	ASSERT_TRUE(op.operands[0].isExpr());
	EXPECT_EQ(expr.getExpr(op.operands[0].index)->func, Operation::MEMBER);
	EXPECT_EQ(queries, vector<int>({31}));
}

TEST_F(TermRegistry, RechecksOrderedOutputsByTermId) {
	Signature matrix(Signature::INTEGER, 44, {2, 3});
	entries.push_back({34, port, "read", {}, {}, {flag, matrix, word}});
	Expression recv = Expression::varOf(0);
	Expression data = Expression::varOf(1);
	Expression free = call("foo", {data}, {Expression::intOf(8)});
	Expression method = call(member(recv, "read"), {});
	Signature pair(Signature::ANONYMOUS);
	pair.members = {word, flag};
	Signature triple(Signature::ANONYMOUS);
	triple.members = {flag, matrix, word};
	for (int pass = 0; pass < 2; ++pass) {
		if (pass == 1) entries.reserve(entries.capacity() + 1);
		ASSERT_TRUE(checkTypes(free, {port, word}, *this) == pair);
		ASSERT_TRUE(checkTypes(method, {port, word}, *this) == triple);
		const Operation &fn = *free.getExpr(free.top.index);
		const Operation &member = *method.getExpr(method.top.index);
		EXPECT_TRUE(fn.signature == pair);
		EXPECT_TRUE(member.signature == triple);
		EXPECT_EQ(fn.termId(), 23);
		EXPECT_EQ(fn.numParams, 0u);
		EXPECT_EQ(member.termId(), 34);
		ASSERT_EQ(member.operands.size(), 2u);
		EXPECT_TRUE(member.operands[1] == recv.top);
	}
	EXPECT_EQ(selections, 2);
	EXPECT_EQ(queries, vector<int>({23, 34, 23, 34}));
	EXPECT_TRUE(is_clean());
}

TEST_F(TermRegistry, RejectsNonConcreteLaterOutputBeforeRewritingCall) {
	entries.push_back({34, freeCall, "read", {}, {}, {word, Signature(Signature::INTEGER)}});
	Expression expr = call("read", {});
	EXPECT_TRUE(checkTypes(expr, {}, *this).empty());
	EXPECT_FALSE(is_clean());
	flag_internal(-1);
	EXPECT_TRUE(is_clean());
	EXPECT_EQ(expr.getExpr(expr.top.index)->operands.front().cnst.type, Value::LABEL);
}

TEST_F(TermRegistry, RejectsBadInputsBeforeSelectionAndPropagatesFailedLookupOnce) {
	Expression variable = Expression::varOf(0);
	Expression width = Expression::intOf(8);
	for (Expression expr : {call("send", {}, {width}), call("foo", {variable}, {variable}),
			call("foo", {variable}, {Expression(Value::termOf("foo", 17))}),
			call("foo", {Expression(Value::overload(17))}, {width}),
			call("foo", {variable}, {Expression(Value::overload(17))}),
			call("foo", {Expression(Value::typeOf("bool", 1))}, {width})}) {
		EXPECT_TRUE(checkTypes(expr, {flag}, *this).empty());
		EXPECT_FALSE(is_clean());
		flag_errors(-1);
		ASSERT_TRUE(is_clean());
	}
	EXPECT_EQ(selections, 0);
	Expression missing = call("foo", {call("missing", {})}, {width});
	EXPECT_TRUE(checkTypes(missing, {}, *this).empty());
	EXPECT_FALSE(is_clean());
	flag_errors(-1);
	ASSERT_TRUE(is_clean());
	EXPECT_EQ(selections, 0);
	Expression nested = call("foo", {call("ready", {variable})}, {width});
	EXPECT_TRUE(checkTypes(nested, {flag}, *this).empty());
	EXPECT_FALSE(is_clean());
	flag_errors(-1);
	EXPECT_TRUE(is_clean());
	EXPECT_EQ(selections, 1);
	EXPECT_TRUE(queries.empty());
}

struct CallBinding : BooleanTyping {
	const Signature port{Signature::TYPE, 41};
	const Signature byte = numeric(Signature::INTEGER, 8, 0, 2, false, 45);
	const Signature word = numeric(Signature::INTEGER, 16, 0, 2, false, 46);
	int selections = 0;
	int executions = 0;

	Member resolveMember(int owner, string name) const {
		if (owner == port.id and name == "store") return {Signature(Signature::OVERLOAD, 2)};
		if (owner == -1 and name == "take") return {Signature(Signature::OVERLOAD, 1)};
		return BooleanTyping::resolveMember(owner, name);
	}

	int specializeTerm(int set, bool hasReceiver, vector<Value> params, vector<Signature> args) {
		++selections;
		if (set == 2) {
			EXPECT_TRUE(hasReceiver);
			return params.size() == 1 and args.size() == 2 ? 51 : -1;
		}
		EXPECT_EQ(set, 1);
		EXPECT_FALSE(hasReceiver);
		return params.empty() and args.size() == 1 ? 52 : -1;
	}

	TermSignature termSignature(int id) const {
		if (id == 50) return {{}, {{Signature::BOOL, boolId}}};
		if (id == 51) return {{port, byte, word}, {byte}};
		return {{byte}, {byte}};
	}

	ValRef evaluateCall(int id, vector<ValRef> args) {
		if (id == 50) {
			++executions;
			return Value::boolOf(true);
		}
		EXPECT_EQ(id, 51);
		EXPECT_EQ(args.size(), 3u);
		EXPECT_TRUE(args.at(0).val.signature == port);
		EXPECT_TRUE(args.at(1).val.signature == byte);
		EXPECT_TRUE(args.at(2).val.signature == word);
		expectInteger(args.at(2).val, 257);
		return args.at(1);
	}
};

TEST_F(CallBinding, BindsFoldedLiteralAndWarnsOnlyOnce) {
	Expression expr = call("take", {Expression::intOf(256) + Expression::intOf(1)});
	testing::internal::CaptureStdout();
	Signature result = checkTypes(expr, {}, *this);
	string output = testing::internal::GetCapturedStdout();
	EXPECT_NE(output.find("overflows"), string::npos);
	flag_warnings(-1);
	ASSERT_TRUE(result == byte);
	const Value &arg = expr.getExpr(expr.top.index)->operands.at(1).cnst;
	EXPECT_TRUE(arg.signature == byte);
	expectInteger(arg, 1);
	EXPECT_TRUE(checkTypes(expr, {}, *this) == byte);
	EXPECT_EQ(selections, 1);
	EXPECT_TRUE(is_clean());
}

TEST_F(CallBinding, BindsSharedMemberArgumentsAfterRemovingTemplateParameters) {
	SimpleOperationSet ops;
	Operand flag = ops.pushExpr(Operation(Operation::CALL, {Value::termOf("flag", 50)}));
	Operand source = ops.pushExpr(Operation(Operation::TERNARY, {flag, Operand::intOf(257), Operand::intOf(1)}));
	Operand method = ops.pushExpr(Operation(Operation::MEMBER, {Operand::varOf(0), Operand::labelOf("store")}));
	Operation store(Operation::CALL, {method, Operand::intOf(8), source, source});
	store.numParams = 1;
	vector<Operand> roots = {ops.pushExpr(store), source};
	vector<Signature> expected = {byte, Signature(Signature::INTEGER)};
	for (int pass = 0; pass < 2; ++pass) {
		ASSERT_TRUE(checkTypes(ops, roots, {port}, *this) == expected);
		ASSERT_EQ(ops.size(), 5u);
		const Operation &op = *ops.getExpr(roots[0].index);
		ASSERT_EQ(op.operands.size(), 4u);
		EXPECT_TRUE(op.operands[1] == Operand::varOf(0));
		for (int i : {2, 3}) {
			ASSERT_TRUE(op.operands[i].isExpr());
			const Operation &conversion = *ops.getExpr(op.operands[i].index);
			EXPECT_TRUE(conversion.isIntrinsicCast());
			EXPECT_TRUE(conversion.signature == (i == 2 ? byte : word));
			EXPECT_EQ(conversion.signature.width, i == 2 ? 8 : 16);
			EXPECT_EQ(conversion.signature.offset, 0);
			EXPECT_EQ(conversion.signature.radix, 2);
			EXPECT_FALSE(conversion.signature.isSigned);
			EXPECT_TRUE(conversion.operands.back() == source);
		}
	}
	EXPECT_EQ(selections, 1);
	State state(0, Value::structOf("Port", {}, port.id));
	expectInteger(evaluate(ops, roots[0], state, TypeSet(), *this).val, 1);
	EXPECT_EQ(executions, 1);
	EXPECT_TRUE(is_clean());
}

TEST_F(CallBinding, RejectsMismatchedResolvedInputsBeforeInsertingCasts) {
	SimpleOperationSet ops;
	Operand flag = ops.pushExpr(Operation(Operation::CALL, {Value::termOf("flag", 50)}));
	Operand source = ops.pushExpr(Operation(Operation::TERNARY, {flag, Operand::intOf(257), Operand::intOf(1)}));
	Operand store = ops.pushExpr(Operation(Operation::CALL,
		{Value::termOf("store", 51), Operand::varOf(0), source, Operand::varOf(1)}));
	vector<Operand> roots = {store};
	EXPECT_TRUE(checkTypes(ops, roots, {port, byte}, *this).front().empty());
	EXPECT_FALSE(is_clean());
	flag_errors(-1);
	EXPECT_EQ(ops.size(), 3u);
	EXPECT_EQ(selections, 0);
	EXPECT_TRUE(is_clean());
}

struct CastRegistry : BooleanTyping {
	const Signature small{Signature::TYPE, 70}, large{Signature::TYPE, 71};
	int outputCount = 1;
	int selections = 0;

	enum { SmallSet = 200, LargeSet, WireSet };
	Member smallConstructors{Signature(Signature::OVERLOAD, SmallSet)};
	mutable int constructorLookups = 0;
	bool ambiguous = false;

	Member resolveMember(int owner, string name) const {
		if (name.empty()) {
			++constructorLookups;
			if (owner == small.id) return smallConstructors;
			if (owner == large.id) return {Signature(Signature::OVERLOAD, LargeSet)};
			if (owner == wireId) return {Signature(Signature::OVERLOAD, WireSet)};
			error("", "no constructor set for this receiver", __FILE__, __LINE__);
			return {};
		}
		if (owner == -1 and name == "int") return {Signature(Signature::INTEGER, 73)};
		if (owner == -1 and (name == "real" or name == "Decimal")) return {Signature(Signature::REAL, 74)};
		if (owner == 90 or owner == -1) {
			if (name == "Buffer") return {Signature(Signature::TYPE_TEMPLATE, 91)};
			if (name == "Buffer8") return {small};
			if (name == "Byte") return {numeric(Signature::INTEGER, 8, 0, 2, false, 72)};
		}
		return BooleanTyping::resolveMember(owner, name);
	}

	Signature specializeType(int id, vector<Value> params) {
		if (id != 91) return BooleanTyping::specializeType(id, params);
		if (params.empty() or (params.size() == 1 and params[0].ival == 8)) return small;
		if (params.size() == 1 and params[0].ival == 16) return large;
		error("", "invalid buffer width", __FILE__, __LINE__);
		return Signature(Signature::UNKNOWN);
	}

	int specializeTerm(int set, bool hasReceiver, vector<Value> params, vector<Signature> args) {
		++selections;
		if (ambiguous) {
			error("", "ambiguous constructor", __FILE__, __LINE__);
			return -1;
		}
		if (not hasReceiver and params.empty() and args.size() == 1) {
			if (set == WireSet and args[0] == small) return 103;
			if (set == SmallSet or set == LargeSet) {
				if (args[0] == Signature(Signature::INTEGER)) return set == SmallSet ? 100 : 101;
				if (args[0] == large) return 102;
				if (args[0] == Signature(Signature::BOOL)) return 104;
			}
		}
		error("", "no matching constructor", __FILE__, __LINE__);
		return -1;
	}

	mutable vector<int> queries;
	TermSignature termSignature(int id) const {
		queries.push_back(id);
		Signature output = id == 101 or id == 104 ? large : small;
		vector<Signature> outputs(outputCount, output);
		switch (id) {
		case 100:
		case 101: return {{numeric(Signature::INTEGER, 8, 0, 2, false, 72)}, outputs, id == 100};
		case 102: return {{large}, outputs};
		case 103: return {{small}, {{Signature::WIRE, wireId}}};
		case 104: return {{{Signature::BOOL, boolId}}, outputs};
		default:
			ADD_FAILURE() << "unknown constructor ID " << id;
			return {};
		}
	}
};

TEST_F(CastRegistry, ConstructorSetFollowsConcreteTarget) {
	TypeSet types(*this);
	auto constructors = [&](string name, vector<Value> params) {
		Signature target = resolveSignature(Value::typeOf(name), params, types);
		Member set = types.resolveMember(target.id, "");
		EXPECT_EQ(set.type.kind, Signature::OVERLOAD);
		EXPECT_EQ(set.index, -1);
		return set.type.id;
	};
	int first = constructors("Buffer", {Value::intOf(8)});
	int second = constructors("Buffer", {Value::intOf(16)});
	EXPECT_NE(first, second);
	EXPECT_EQ(constructors("Buffer8", {}), first);
	EXPECT_EQ(constructors("Buffer", {}), first);

	Signature literal(Signature::INTEGER);
	EXPECT_EQ(types.specializeTerm(first, false, {}, {literal}), 100);
	EXPECT_EQ(types.specializeTerm(second, false, {}, {literal}), 101);
	int id = types.specializeTerm(first, false, {}, {large});
	ASSERT_EQ(id, 102);
	EXPECT_TRUE(types.termSignature(id).inputs == vector<Signature>({large}));
	EXPECT_TRUE(types.termSignature(id).outputs == vector<Signature>({small}));
	EXPECT_TRUE(is_clean());
}

TEST_F(CastRegistry, EmptyNamesAreReservedForCasts) {
	Expression object = member(Expression::varOf(0), "");
	Expression type = member(Expression(Value::typeOf("Buffer", small)), "");
	expectFailure(checkTypes(object, {small}, *this), true);
	expectFailure(checkTypes(type, {}, *this), true);
	EXPECT_EQ(constructorLookups, 0);
	TypeSet types(*this);
	for (int receiver : {-1, -2}) {
		expectFailure(types.resolveMember(receiver, "").type, true);
	}
}

TEST_F(CastRegistry, MissingConstructorSetReportsOneError) {
	Expression missing = cast(member(Expression(Value::typeOf("storage", 90)), "Byte"), Expression::varOf(0));
	expectFailure(checkTypes(missing, {small}, *this), true);
	EXPECT_EQ(selections, 0);
}

TEST_F(CastRegistry, AmbiguousConstructorReportsOneError) {
	ambiguous = true;
	Expression expr = cast("Buffer8", Expression::varOf(0));
	expectFailure(checkTypes(expr, {large}, *this), true);
	EXPECT_EQ(selections, 1);
}

TEST_F(CastRegistry, MalformedConstructorSetsAreInternalErrors) {
	// Constructing an overload with a negative ID would normalize it to UNKNOWN.
	Member badId = smallConstructors;
	badId.type.id = -1;
	for (Member invalid : {Member{small}, Member{Signature(Signature::OVERLOAD, SmallSet), 0}, badId}) {
		smallConstructors = invalid;
		Expression expr = cast("Buffer8", Expression::varOf(0));
		expectFailure(checkTypes(expr, {large}, *this), false);
	}
	EXPECT_EQ(selections, 0);
}

TEST_F(CastRegistry, ConstructorInputsIncludeOnlySource) {
	TypeSet types(*this);
	int id = types.specializeTerm(types.resolveMember(small.id, "").type.id, false, {}, {large});
	ASSERT_EQ(id, 102);
	EXPECT_TRUE(types.termSignature(id).inputs == vector<Signature>({large}));
	EXPECT_EQ(selections, 1);
	EXPECT_TRUE(is_clean());
}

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
			return ValRef(Value::vdd(), args.at(0).ref);
		}
		return Value::structOf("Buffer", {args.at(0).val}, id == 101 ? 71 : 70);
	}
};

TEST_F(CastRegistry, NamedAndQualifiedCastsSelectTheSameConstructorOnce) {
	Expression module(Value::typeOf("storage", 90));
	Expression buffer = member(module, "Buffer");
	Expression width = Expression::intOf(4) + Expression::intOf(4);
	Expression source = Expression::varOf(0);
	for (Expression expr : {cast("Buffer", source), cast("Buffer", source, {width}), cast("Buffer8", source),
			cast(member(module, "Buffer8"), source), cast(buffer, source), cast(invoke(buffer, {width}), source),
			cast(Expression(Value::typeOf("Buffer", small)), source)}) {
		ConstructorCaller caller;
		int before = selections;
		int lookupsBefore = constructorLookups;
		ASSERT_TRUE(checkTypes(expr, {large}, *this) == small);
		expr.tidy();
		ASSERT_TRUE(checkTypes(expr, {large}, *this) == small);
		EXPECT_EQ(selections, before + 1);
		EXPECT_EQ(constructorLookups, lookupsBefore + 1);
		ASSERT_TRUE(expr.top.isExpr());
		const Operation &op = *expr.getExpr(expr.top.index);
		ASSERT_TRUE(op.isConstructor());
		EXPECT_TRUE(op.operands.front().cnst.signature == small);
		EXPECT_EQ(op.termId(), 102);
		State inputs(0, Value::structOf("Buffer", {}, large.id));
		Value result = evaluate(expr, expr.top, inputs, TypeSet(), caller).val;
		EXPECT_TRUE(result.signature == small);
		EXPECT_EQ(caller.calls, vector<int>({102}));
	}
	EXPECT_TRUE(is_clean());
}

TEST_F(CastRegistry, NamedAndQualifiedCastsFoldTheSameEligibleConstructor) {
	Expression buffer = member(Expression(Value::typeOf("storage", 90)), "Buffer");
	ConstructorCaller caller;
	Expression expr = cast(invoke(buffer, {Expression::intOf(16)}), Expression::intOf(3));
	ASSERT_TRUE(checkTypes(expr, {}, *this, caller) == large);
	ASSERT_TRUE(expr.top.isExpr());
	EXPECT_EQ(expr.getExpr(expr.top.index)->termId(), 101);
	EXPECT_TRUE(caller.calls.empty());
	expr = cast(buffer, Expression::intOf(3));
	ASSERT_TRUE(checkTypes(expr, {}, *this, caller) == small);
	ASSERT_TRUE(expr.top.isConst());
	Expression named = cast("Buffer", Expression::intOf(3), {Expression::intOf(8)});
	ASSERT_TRUE(checkTypes(named, {}, *this, caller) == small);
	ASSERT_TRUE(named.top.isConst());
	EXPECT_TRUE(areSame(named.top.cnst, expr.top.cnst));
	EXPECT_TRUE(expr.top.cnst.signature == small);
	EXPECT_EQ(caller.calls, vector<int>({100, 100}));
	EXPECT_TRUE(is_clean());
}

TEST_F(CastRegistry, QualifiedIdentityAndNumericCastsSkipConstructors) {
	Expression module(Value::typeOf("storage", 90));
	Expression same = cast(member(module, "Buffer8"), Expression::varOf(0));
	ASSERT_TRUE(checkTypes(same, {small}, *this) == small);
	ASSERT_TRUE(same.top.isExpr());
	EXPECT_TRUE(same.getExpr(same.top.index)->isIntrinsicCast());
	Expression byte = cast(member(module, "Byte"), Expression::intOf(259));
	ASSERT_TRUE(checkTypes(byte, {}, *this) == numeric(Signature::INTEGER, 8, 0, 2, false, 72));
	ASSERT_TRUE(byte.top.isConst());
	expectInteger(byte.top.cnst, 3);
	EXPECT_EQ(constructorLookups, 0);
	EXPECT_EQ(selections, 0);
	EXPECT_TRUE(is_clean());
}

TEST_F(CastRegistry, FailedQualifiedCastCannotBecomeIntrinsicOnRetry) {
	Expression module(Value::typeOf("storage", 90));
	Expression expr = cast(member(module, "Buffer8"), Expression::realOf(1.5));
	expectFailure(checkTypes(expr, {}, *this), true);
	EXPECT_FALSE(expr.isConstant(*this));
	expectFailure(checkTypes(expr, {}, *this), true);
	EXPECT_EQ(selections, 2);
	expr = cast(member(module, "Byte"), Expression::varOf(0));
	expectFailure(checkTypes(expr, {small}, *this), true);
	expr = cast(Expression::intOf(8), Expression::varOf(0));
	expectFailure(checkTypes(expr, {small}, *this), true);
	EXPECT_EQ(selections, 2);
}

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
	for (auto func : {Operation::CALL, Operation::CAST}) {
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
	Operation member(Operation::CALL, {term, source});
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
	EXPECT_EQ(Operation(Operation::CALL, {term, source}).termId(), 102);
	EXPECT_EQ(Operation(Operation::CAST, {type, term, source}).termId(), 102);

	Operation pending(Operation::CAST, {Value::labelOf("Buffer"), term, source});
	pending.numParams = 1;
	EXPECT_EQ(pending.termId(), -1);
	EXPECT_EQ(Operation(Operation::CALL, vector<Operand>{}).termId(), -1);
	EXPECT_EQ(Operation(Operation::CALL, {Value::termOf("f")}).termId(), -1);
	EXPECT_EQ(Operation(Operation::CALL, {Value::labelOf("f"), source}).termId(), -1);
	EXPECT_EQ(Operation(Operation::CAST, {type, source}).termId(), -1);
	EXPECT_EQ(Operation(Operation::CAST, {type, type, source}).termId(), -1);
	EXPECT_EQ(Operation(term).termId(), -1);
	EXPECT_TRUE(is_clean());
}

TEST_F(CastRegistry, RejectsUnresolvedCastsBeforeConversionOrDispatch) {
	ConstructorCaller caller;
	Value source = Value::intOf(1);
	for (Operation op : {
			Operation(Operation::CAST, {Value::labelOf("bool"), source}),
			Operation(Operation::CAST, {Value::typeOf("bool", Signature(Signature::BOOL)), source}),
			Operation(Operation::CAST, {Value::typeOf("Buffer"), Value::termOf("Buffer", 100), source}),
			Operation(Operation::CAST, {Value::typeOf("Buffer", small), Value::termOf("Buffer"), source}),
			Operation(Operation::CAST, vector<Operand>{})}) {
		EXPECT_TRUE(op.evaluateConstExpr({}, *this, caller).isUndef());
		EXPECT_FALSE(is_clean());
		flag_internal(-1);
		EXPECT_TRUE(is_clean());
		EXPECT_TRUE(op.evaluate(State(), {}, *this, caller).val.isUndef());
		EXPECT_FALSE(is_clean());
		flag_internal(-1);
		EXPECT_TRUE(is_clean());
	}
	EXPECT_TRUE(caller.calls.empty());
}

TEST_F(CastRegistry, SubstitutionChecksSourceBeforeReusingResolvedCast) {
	Signature byte = sample(UnsignedInteger);
	Expression expr = cast("bool", Expression::varOf(0));
	Signature target = checkTypes(expr, {byte}, *this);
	ASSERT_EQ(target.kind, Signature::BOOL);
	for (Signature type : {Signature(Signature::UNKNOWN), Signature(Signature::TERM, 8), sample(Fixed)}) {
		Expression replacement = Expression::varOf(1);
		replacement.top.cacheSignature(type);
		expr.substitute({0}, {replacement});
		flag_internal(-1);
		EXPECT_TRUE(expr.getExpr(expr.top.index)->operands.back() == Operand::varOf(0));
		EXPECT_TRUE(expr.top.signature(expr) == target);
		EXPECT_TRUE(is_clean());
	}
}

TEST_F(CastRegistry, SubstitutionPreservesConstructorSelection) {
	Expression expr = cast("Buffer", Expression::varOf(0), {Expression::intOf(8)});
	ASSERT_TRUE(checkTypes(expr, {large}, *this) == small);
	Expression other = Expression::varOf(1);
	checkTypes(other, {large, small}, *this);
	expr.substitute({0}, {other});
	flag_internal(-1);
	EXPECT_TRUE(expr.getExpr(expr.top.index)->operands.back() == Operand::varOf(0));
	checkTypes(other, {large, large}, *this);
	expr.substitute({0}, {other});
	EXPECT_TRUE(checkTypes(expr, {large, large}, *this) == small);
	EXPECT_EQ(expr.getExpr(expr.top.index)->termId(), 102);
	EXPECT_EQ(selections, 1);
	EXPECT_TRUE(is_clean());
}

TEST_F(TermRegistry, SubstitutionChecksFreeArgumentsAndMemberReceivers) {
	Expression x = Expression::varOf(0), width = Expression::intOf(8);
	for (Expression expr : {call("foo", {x}, {width}),
			call(member(x, "send"), {Expression::varOf(1)}, {width})}) {
		bool member = expr.getExpr(expr.top.index)->operands.front().isExpr();
		vector<Signature> vars = {member ? port : flag, word};
		ASSERT_TRUE(checkTypes(expr, vars, *this) == flag);
		Operand other = Operand::varOf(1);
		other.cacheSignature(word);
		Mapping<Operand> mapping;
		mapping.set(x.top, other);
		expr.substitute(mapping);
		flag_internal(-1);
		EXPECT_TRUE(expr.getExpr(expr.top.index)->operands[1] == x.top);
		EXPECT_EQ(expr.getExpr(expr.top.index)->termId(), member ? 32 : 17);
		EXPECT_TRUE(is_clean());
	}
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
	EXPECT_EQ(queries, vector<int>({100}));
	EXPECT_TRUE(expr.isConstant(*this));
	EXPECT_EQ(evaluateConstExpr(expr, expr.top, *this, caller).type, Value::STRUCT);
	queries.clear();
	ASSERT_TRUE(checkTypes(expr, {}, *this, caller) == small);
	EXPECT_EQ(queries, vector<int>({100}));
	ASSERT_TRUE(expr.top.isConst());
	EXPECT_TRUE(expr.top.cnst.signature == small);
	ASSERT_EQ(expr.top.cnst.arr.size(), 1u);
	expectInteger(expr.top.cnst.arr.front(), 3);
	EXPECT_TRUE(expr.top.cnst.arr.front().signature == numeric(Signature::INTEGER, 8, 0, 2, false, 72));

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
	ValRef converted = evaluate(expr, expr.top, inputs, TypeSet(), caller);
	EXPECT_TRUE(sameData(converted.val, Value::vdd()));
	EXPECT_TRUE(converted.ref.isUndef());
	EXPECT_EQ(caller.calls, vector<int>({103}));
	Expression same = cast("Buffer", Expression::varOf(0), {Expression::intOf(8)});
	ASSERT_TRUE(checkTypes(same, {small}, *this) == small);
	same.tidy();
	ASSERT_TRUE(checkTypes(same, {small}, *this) == small);
	ASSERT_TRUE(same.top.isExpr());
	EXPECT_TRUE(same.getExpr(same.top.index)->isIntrinsicCast());
	ValRef result = evaluate(same, same.top, inputs);
	EXPECT_TRUE(result.ref.isUndef());
	EXPECT_TRUE(sameData(result.val, inputs.values[0]));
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
		ValRef result = evaluate(runtime, runtime.top, State(0, input));
		diagnostics = testing::internal::GetCapturedStdout();
		EXPECT_TRUE(diagnostics.empty()) << diagnostics;
		EXPECT_TRUE(result.ref.isUndef());
		EXPECT_TRUE(result.val.signature == target);
		EXPECT_TRUE(sameData(result.val, expected));
		// Independent lookups in this fixture allocate fresh IDs.
		EXPECT_EQ(target.kind, folded.kind);
		EXPECT_EQ(target.width, folded.width);
		EXPECT_EQ(target.offset, folded.offset);
		EXPECT_EQ(target.radix, folded.radix);
		EXPECT_EQ(target.isSigned, folded.isSigned);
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

TEST_F(TermRegistry, EligibilityDependsOnSpecializationAndOnlyLimitsConstantDispatch) {
	RecordingCaller caller;
	for (int width : {8, 16}) {
		Expression expr = call("foo", {call("ready", {})}, {Expression::intOf(width)});
		ASSERT_TRUE(checkTypes(expr, {}, *this) == flag);
		EXPECT_FALSE(expr.isConstant());
		EXPECT_EQ(expr.isConstant(*this), width == 8);
		Value output = evaluate(expr, expr.top, State(), TypeSet(), caller).val;
		EXPECT_TRUE(sameData(output, Value::boolOf(true)));
		EXPECT_TRUE(output.signature == flag);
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
	Operand twice = ops.pushExpr(Operation(Operation::MEMBER, {four, Operand::labelOf("twice")}));
	Operand width = ops.pushExpr(Operation(Operation::CALL, {twice}));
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

struct TupleCalls : TermRegistry {
	Signature row{Signature::INTEGER, 44, {2}};
	Signature nested{Signature::ANONYMOUS};
	Signature result{Signature::ANONYMOUS};
	Value payload = Value::structOf("", {Value::intOf(9),
		Value::structOf("", {Value::boolOf(true), Value::arrOf({1, 2})})});
	vector<int> calls;

	void SetUp() override {
		nested.members = {flag, row};
		result.members = {word, nested};
		entries = {{61, freeCall, "read", {}, {}, result.members, true},
			{62, port, "read", {}, {}, result.members, true}};
		payload.arr[0].signature = integer;
	}

	Value evaluateCallConstExpr(int id, vector<Value> args) {
		calls.push_back(id);
		EXPECT_EQ(args.size(), id == 61 ? 0u : 1u);
		return payload;
	}

	ValRef evaluateCall(int id, vector<ValRef> args) {
		calls.push_back(id);
		EXPECT_EQ(args.size(), id == 61 ? 0u : 1u);
		return ValRef(payload, Reference(0));
	}

	void expectResult(const Value &value) {
		ASSERT_TRUE(sameData(value, payload));
		EXPECT_TRUE(value.signature == result);
		EXPECT_TRUE(value.arr[0].signature == word);
		EXPECT_TRUE(value.arr[1].signature == nested);
		EXPECT_TRUE(value.arr[1].arr[0].signature == flag);
		EXPECT_TRUE(value.arr[1].arr[1].signature == row);
	}
};

TEST_F(TupleCalls, PreservesNestedOutputsAcrossDispatchAndFolding) {
	Expression receiver(Value::structOf("Port", {}, port.id));
	for (Expression expr : {call("read", {}), call(member(receiver, "read"), {})}) {
		ASSERT_TRUE(checkTypes(expr, {}, *this) == result);
		ValRef runtime = evaluate(expr, expr.top, State(), TypeSet(), *this);
		EXPECT_TRUE(runtime.ref.isUndef());
		expectResult(runtime.val);
		expectResult(evaluateConstExpr(expr, expr.top, *this, *this));
		ASSERT_TRUE(checkTypes(expr, {}, *this, *this) == result);
		ASSERT_TRUE(expr.top.isConst());
		expectResult(expr.top.cnst);
		ASSERT_TRUE(checkTypes(expr, {}, *this, *this) == result);
		expectResult(expr.top.cnst);
	}
	EXPECT_EQ(calls, vector<int>({61, 61, 61, 62, 62, 62}));
	EXPECT_TRUE(is_clean());
}

TEST_F(TupleCalls, ProjectsSharedOutputsOnceAtRuntimeAndWhenFolded) {
	SimpleOperationSet ops;
	Operand shared = ops.pushExpr(Operation(Operation::CALL, {Operand::labelOf("read")}));
	Operand first = ops.pushExpr(Operation(Operation::MEMBER, {shared, Operand::intOf(0)}));
	Operand second = ops.pushExpr(Operation(Operation::MEMBER, {shared, Operand::intOf(1)}));
	vector<Operand> roots = {second, first};
	vector<Signature> expected = {nested, word};
	ASSERT_TRUE(checkTypes(ops, roots, {}, *this) == expected);
	for (Operand root : roots) {
		EXPECT_FALSE(checkWritable(ops, root));
		EXPECT_FALSE(is_clean());
		flag_errors(-1);
	}
	vector<ValRef> values = evaluate(ops, roots, State(), TypeSet(), *this);
	ASSERT_EQ(values.size(), 2u);
	EXPECT_EQ(calls, vector<int>({61}));
	for (size_t i = 0; i < roots.size(); ++i) {
		EXPECT_TRUE(values[i].ref.isUndef());
		EXPECT_TRUE(values[i].val.signature == expected[i]);
		EXPECT_TRUE(sameData(values[i].val, payload.arr[1-i]));
	}

	ASSERT_TRUE(checkTypes(ops, roots, {}, *this, *this) == expected);
	for (size_t i = 0; i < roots.size(); ++i) {
		ASSERT_TRUE(roots[i].isConst());
		EXPECT_TRUE(roots[i].cnst.signature == expected[i]);
		EXPECT_TRUE(sameData(roots[i].cnst, payload.arr[1-i]));
	}
	ASSERT_TRUE(checkTypes(ops, roots, {}, *this, *this) == expected);
	EXPECT_EQ(calls, vector<int>({61, 61}));
	EXPECT_TRUE(is_clean());
}

TEST_F(TupleCalls, SharedCallFeedsNestedSelectionsAndRepeatedRootsOnce) {
	SimpleOperationSet ops;
	Operand source = ops.pushExpr(Operation(Operation::CALL, {Operand::labelOf("read")}));
	Operand inner = ops.pushExpr(Operation(Operation::MEMBER, {source, 1}));
	Operand data = ops.pushExpr(Operation(Operation::MEMBER, {inner, 1}));
	Operand slice = ops.pushExpr(Operation(Operation::INDEX, {data, 1, 1}));
	Operand item = ops.pushExpr(Operation(Operation::INDEX, {slice, 0}));
	vector<Operand> roots = {item, source, slice, data, item};
	Signature element = row, single = row;
	element.bounds.clear();
	single.bounds = {1};
	vector<Signature> expected = {element, result, single, row, element};
	vector<Value> values = {2, payload, Value::arrOf({2}), Value::arrOf({1, 2}), 2};
	ASSERT_TRUE(checkTypes(ops, roots, {}, *this) == expected);
	EXPECT_TRUE(calls.empty());
	auto runtime = evaluate(ops, roots, State(), TypeSet(), *this);
	ASSERT_EQ(runtime.size(), roots.size());
	EXPECT_EQ(calls, vector<int>({61}));
	ASSERT_TRUE(checkTypes(ops, roots, {}, *this, *this) == expected);
	EXPECT_EQ(calls, vector<int>({61, 61}));
	for (size_t i = 0; i < roots.size(); ++i) {
		SCOPED_TRACE(i);
		ASSERT_TRUE(roots[i].isConst());
		EXPECT_TRUE(roots[i].signature() == expected[i]);
		EXPECT_TRUE(sameData(roots[i].cnst, values[i]));
		EXPECT_TRUE(runtime[i].val.signature == expected[i]);
		EXPECT_TRUE(sameData(runtime[i].val, values[i]));
		EXPECT_TRUE(runtime[i].ref.isUndef());
	}
	EXPECT_TRUE(checkTypes(ops, roots, {}, *this, *this) == expected);
	EXPECT_EQ(calls, vector<int>({61, 61}));
	EXPECT_TRUE(is_clean());
}

TEST_F(TupleCalls, ProjectsNestedArrayWithBounds) {
	Expression expr = member(member(call("read", {}), 1), 1);
	ASSERT_TRUE(checkTypes(expr, {}, *this, *this) == row);
	ASSERT_TRUE(expr.top.isConst());
	Value value = evaluateConstExpr(expr, expr.top);
	EXPECT_TRUE(value.signature == row);
	EXPECT_TRUE(sameData(value, payload.arr[1].arr[1]));
	EXPECT_TRUE(is_clean());
}

TEST_F(TupleCalls, RejectsInvalidSelectors) {
	Expression tuple = Expression::varOf(0);
	Expression dynamic(Operation::MEMBER, vector<Operand>{Operand::varOf(0), Operand::varOf(1)});
	for (Expression expr : {member(tuple, -1), member(tuple, 2), member(tuple, "data"),
			member(Expression::varOf(2), 0), dynamic}) {
		EXPECT_TRUE(checkTypes(expr, {result, integer, port}).empty());
		EXPECT_FALSE(is_clean());
		flag_errors(-1);
		ASSERT_TRUE(is_clean());
	}
}

TEST_F(TupleCalls, UnpacksOneCallThroughChoiceAndParallel) {
	Expression x = Expression::varOf(0), y = Expression::varOf(1), z = Expression::varOf(2);
	Expression dest = construct({x, construct({y, z})});
	Expression source = call("read", {});
	ASSERT_TRUE(checkTypes(dest, {word, flag, row}) == result);
	ASSERT_TRUE(checkWritable(dest, dest.top));
	ASSERT_TRUE(checkTypes(source, {}, *this) == result);
	Choice choice({Parallel({Action(dest, source)})});
	Region writes = choice.evaluate(State(), TypeSet(), *this);
	ASSERT_EQ(writes.states.size(), 1u);
	EXPECT_EQ(calls, vector<int>({61}));
	expectInteger(writes.states[0].get(0), 9);
	EXPECT_TRUE(sameData(writes.states[0].get(1), Value::boolOf(true)));
	EXPECT_TRUE(sameData(writes.states[0].get(2), Value::arrOf({1, 2})));
	EXPECT_TRUE(is_clean());
}

TEST_F(TupleCalls, RejectsMalformedReturnsInEveryDispatchPath) {
	for (Value malformed : {Value::intOf(1), Value::structOf("Named", {1, 2}, 42),
			Value::structOf("", {1}), Value::structOf("", {1, 2, 3}),
			Value::structOf("", {1, Value::structOf("", {2})})}) {
		payload = malformed;
		Expression expr = call("read", {});
		ASSERT_TRUE(checkTypes(expr, {}, *this) == result);
		EXPECT_TRUE(evaluate(expr, expr.top, State(), TypeSet(), *this).val.isUndef());
		EXPECT_FALSE(is_clean());
		flag_internal(-1);
		ASSERT_TRUE(is_clean());
		EXPECT_TRUE(evaluateConstExpr(expr, expr.top, *this, *this).isUndef());
		EXPECT_FALSE(is_clean());
		flag_internal(-1);
		ASSERT_TRUE(is_clean());
		EXPECT_TRUE(checkTypes(expr, {}, *this, *this).empty());
		EXPECT_FALSE(is_clean());
		flag_internal(-1);
		ASSERT_TRUE(is_clean());
	}
}

TEST_F(TermRegistry, EvaluatesSharedRootsOnceInRequestOrder) {
	SimpleOperationSet ops;
	Operand shared = ops.pushExpr(Operation(Operation::CALL, {Value::termOf("increment", 7), Operand::varOf(0)}));
	Operand twice = ops.pushExpr(Operation(Operation::ADD, {shared, shared}));
	Operand next = ops.pushExpr(Operation(Operation::ADD, {shared, Operand::intOf(1)}));
	ops.pushExpr(Operation(Operation::CALL, {Value::termOf("unused", 10)}));

	RecordingCaller caller;
	State inputs(0, Value::intOf(3));
	EXPECT_TRUE(evaluate(ops, vector<Operand>{}, inputs, *this, caller).empty());
	EXPECT_TRUE(caller.calls.empty());
	vector<Operand> roots = {next, shared, twice, shared};
	for (int pass = 0; pass < 2; ++pass) {
		caller.calls.clear();
		vector<ValRef> results = evaluate(ops, roots, inputs, *this, caller);
		ASSERT_EQ(results.size(), roots.size());
		EXPECT_EQ(caller.calls, vector<int>({7}));
		for (size_t i = 0; i < roots.size(); ++i) {
			RecordingCaller separate;
			ValRef expected = evaluate(ops, roots[i], inputs, *this, separate);
			EXPECT_TRUE(areSame(results[i].val, expected.val));
			EXPECT_TRUE(results[i].ref.isUndef());
		}
		expectInteger(results[1].val, 4 + pass);
		inputs.set(0, Value::intOf(4));
		swap(roots[0], roots[2]);
	}
	EXPECT_TRUE(is_clean());
}

TEST_F(TermRegistry, FailedRootReturnsNoPartialResults) {
	Expression unresolved = call("ready", {});
	vector<Operand> roots = {Operand::varOf(0), unresolved.top};
	vector<ValRef> results = evaluate(unresolved, roots, State(0, Value::intOf(3)));
	EXPECT_FALSE(is_clean());
	flag_internal(-1);
	ASSERT_TRUE(is_clean());
	ASSERT_EQ(results.size(), roots.size());
	for (const ValRef &result : results) {
		EXPECT_TRUE(result.val.isUndef());
		EXPECT_TRUE(result.ref.isUndef());
	}
}

TEST_F(TermRegistry, CollectsBareRootsAndWritableSelections) {
	Expression item = Expression::varOf(0)(Expression::varOf(1));
	Signature array = word;
	array.bounds = {3};
	vector<Operand> roots = {Operand::varOf(1), item.top, Operand::intOf(9), item.top};
	ASSERT_EQ(checkTypes(item, roots, {array, sample(UnsignedInteger)}, *this).size(), roots.size());
	State inputs(0, Value::arrOf({10, 20, 30}));
	inputs.push_back(Value::intOf(1));
	vector<ValRef> results = evaluate(item, roots, inputs);
	ASSERT_EQ(results.size(), 4u);
	expectInteger(results[0].val, 1);
	EXPECT_EQ(results[0].ref.uid, 1u);
	expectInteger(results[2].val, 9);
	EXPECT_TRUE(results[2].ref.isUndef());
	for (int i : {1, 3}) {
		expectInteger(results[i].val, 20);
		EXPECT_TRUE(results[i].val.signature == word);
		ASSERT_EQ(results[i].ref.uid, 0u);
	}
	inputs.set(results[1].ref, Value::intOf(99));
	EXPECT_TRUE(sameData(inputs.get(0), Value::arrOf({10, 99, 30})));
	expectInteger(inputs[results[3].ref], 99);
	expectInteger(results[3].val, 20);
	EXPECT_TRUE(is_clean());
}

TEST_F(TermRegistry, EvaluatesReceiverBeforeMemberCall) {
	RecordingCaller caller;
	Expression expr = call(member(call("increment", {Expression::intOf(3)}), "twice"), {});
	ASSERT_TRUE(checkTypes(expr, {}, *this) == word);
	expectInteger(evaluateConstExpr(expr, expr.top, *this, caller), 8);
	expectInteger(evaluate(expr, expr.top, State(), TypeSet(), caller).val, 8);
	EXPECT_EQ(caller.calls, vector<int>({7, 8, 7, 8}));
	EXPECT_TRUE(is_clean());
}

TEST_F(TermRegistry, RuntimeFreeCallReadsIndexedValueAfterCleanup) {
	RecordingCaller caller;
	Signature flags = flag;
	flags.bounds = {3};
	Expression data = Expression::varOf(0);
	Expression index = Expression::varOf(1);
	Expression expr = call("foo", {ident(data(index))}, {Expression::intOf(16)});
	ASSERT_TRUE(checkTypes(expr, {flags, sample(UnsignedInteger)}, *this) == flag);
	expr.minimize();
	ASSERT_TRUE(checkTypes(expr, {flags, sample(UnsignedInteger)}, *this) == flag);

	State inputs(0, Value::arrOf({10,20,30}));
	inputs.push_back(Value::intOf(1));
	ValRef result = evaluate(expr, expr.top, inputs, TypeSet(), caller);
	expectInteger(result.val, 20);
	EXPECT_TRUE(result.ref.isUndef());
	EXPECT_EQ(caller.calls, vector<int>({24}));
	EXPECT_TRUE(sameData(inputs.get(0), Value::arrOf({10,20,30})));
	EXPECT_TRUE(is_clean());
}

struct ValueArgument : ArithmeticRegistry {
	Signature input = resolveNumeric(7, numeric(Signature::INTEGER, 9));

	TermSignature termSignature(int) const { return {{input}, {input}}; }

	ValRef evaluateCall(int id, vector<ValRef> args) {
		EXPECT_EQ(id, 83);
		EXPECT_EQ(args.size(), 1u);
		EXPECT_TRUE(args.at(0).val.signature == input);
		return args[0];
	}
};

TEST_F(ValueArgument, RuntimeCallAcceptsComputedAndLiteralInputs) {
	Expression x = Expression::varOf(0);
	Expression f(Value::termOf("f", 83));
	Signature byte = numeric(Signature::INTEGER, 8, 0, 2, false, 7);
	for (Expression arg : {x+Expression::intOf(1), Expression::intOf(3)}) {
		SCOPED_TRACE(arg.to_string());
		Expression expr(Operation::CALL, vector<Expression>{f,arg});
		ASSERT_TRUE(checkTypes(expr, {byte}, *this) == input);
		State state(0, Value::intOf(2));
		ValRef result = evaluate(expr, expr.top, state, TypeSet(), *this);
		expectInteger(result.val, 3);
		EXPECT_TRUE(result.ref.isUndef());
	}
	EXPECT_TRUE(is_clean());
}

TEST_F(ValueArgument, IndexingReturnedArrayDoesNotRecoverArgumentStorage) {
	Signature element = input;
	input.bounds = {2};
	Expression result(Operation::CALL, vector<Operand>{Value::termOf("f", 83), Operand::varOf(0)});
	Expression selected = result(Expression::intOf(1));
	ASSERT_TRUE(checkTypes(selected, {input}, *this) == element);
	EXPECT_FALSE(checkWritable(selected, selected.top));
	EXPECT_FALSE(is_clean());
	flag_errors(-1);
	State state(0, Value::arrOf({3, 7}));
	ValRef value = evaluate(selected, selected.top, state, TypeSet(), *this);
	expectInteger(value.val, 7);
	EXPECT_TRUE(value.val.signature == element);
	EXPECT_TRUE(value.ref.isUndef());
	EXPECT_TRUE(is_clean());
}

TEST_F(TermRegistry, RuntimeMemberDispatchReturnsOnlyValue) {
	RecordingCaller caller;
	Expression expr = call(member(Expression::varOf(0), "select"), {Expression::varOf(1)}, {Expression::intOf(8)});
	ASSERT_TRUE(checkTypes(expr, {port, word}, *this) == word);
	State inputs(0, Value::intOf(9));
	inputs.push_back(Value::intOf(4));
	ValRef result = evaluate(expr, expr.top, inputs, TypeSet(), caller);
	EXPECT_TRUE(result.ref.isUndef());
	expectInteger(result.val, 4);
	EXPECT_EQ(caller.calls, vector<int>({33}));
	EXPECT_TRUE(is_clean());
}

TEST_F(TermRegistry, RejectsUnresolvedCallsBeforeDispatch) {
	RecordingCaller caller;
	for (Expression expr : {call("ready", {}), call("foo", {}, {Expression::intOf(8)}),
			call(member(Expression::intOf(3), "twice"), {}),
			Expression(Operation::CALL, vector<Operand>{Value::overload(10)}),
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
	Expression nested(Operation::CALL, vector<Expression>{Expression(Value::termOf("twice", 8)), bad});
	SignatureTemplate declaration("buffer", {nested});
	EXPECT_TRUE(declaration.evaluate({}, *this, caller).empty());
	EXPECT_FALSE(is_clean());
	flag_errors(-1);
	ASSERT_TRUE(is_clean());
	EXPECT_TRUE(caller.calls.empty());
	EXPECT_TRUE(lookups.empty());
}

}
