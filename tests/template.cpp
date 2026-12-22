#include "type_fixtures.h"
#include <map>

namespace arithmetic_test {

TEST_F(ArithmeticRegistry, ChecksBoundParameterRootsAndFoldsTypedArithmetic) {
	Value width = Value::intOf(8);
	width.signature = numeric(Signature::INTEGER, 8);
	State parameters(0, width);
	Expression w = Expression::varOf(0);
	Expression bare = w;
	EXPECT_TRUE(checkTypes(bare, {}, *this, {}, parameters) == width.signature);
	ASSERT_TRUE(bare.top.isConst());
	EXPECT_TRUE(areSame(bare.top.cnst, width));

	Value one = Value::intOf(1);
	one.signature = width.signature;
	Expression sum = w + Expression(one);
	Signature result = checkTypes(sum, {}, *this, {}, parameters);
	ASSERT_TRUE(result.isConcrete());
	EXPECT_EQ(result.width, 9);
	ASSERT_TRUE(sum.top.isConst());
	EXPECT_EQ(sum.top.cnst.ival, 9);
	EXPECT_TRUE(sum.top.cnst.signature == result);
	EXPECT_EQ(sum.size(), 0u);
	EXPECT_TRUE(is_clean());

	Expression mixed = w + Expression::intOf(1);
	EXPECT_TRUE(checkTypes(mixed, {}, *this, {}, parameters) == result);
	ASSERT_TRUE(mixed.top.isConst());
	EXPECT_TRUE(areSame(mixed.top.cnst, sum.top.cnst));
}

TEST_F(ArithmeticRegistry, ChecksSparseBindingsAndKeepsLiveOperationsWithMatchingIndices) {
	Value width = Value::intOf(8);
	width.signature = numeric(Signature::INTEGER, 8);
	State parameters(0, width);
	parameters.set(2, width);
	ASSERT_TRUE(parameters.values[1].isUndef());
	SimpleOperationSet ops;
	Operand w = Operand::varOf(0), x = Operand::varOf(1), d = Operand::varOf(2);
	Operand sum = ops.pushExpr(Operation(Operation::ADD, {x, w}));
	ASSERT_EQ(sum.index, w.index);
	vector<Operand> roots = {sum, w, x, d, sum, w};
	vector<Signature> variables = {Signature(Signature::UNKNOWN), width.signature};
	auto results = checkTypes(ops, roots, variables, *this, {}, parameters);
	ASSERT_EQ(results.size(), roots.size());
	EXPECT_EQ(results[0].width, 9);
	EXPECT_TRUE(results[0] == results[4]);
	for (size_t i : {1, 3, 5}) {
		ASSERT_TRUE(roots[i].isConst());
		EXPECT_TRUE(areSame(roots[i].cnst, width));
	}
	EXPECT_TRUE(roots[2].isVar());
	const Operation *op = ops.getExpr(sum.index);
	ASSERT_NE(op, nullptr);
	EXPECT_TRUE(op->operands[0].isVar());
	ASSERT_TRUE(op->operands[1].isConst());
	EXPECT_TRUE(areSame(op->operands[1].cnst, width));
	EXPECT_TRUE(checkTypes(ops, roots, variables, *this) == results);
	EXPECT_EQ(evaluate(ops, roots[0], State(1, Value::intOf(4))).val.ival, 12);
	EXPECT_TRUE(is_clean());
}

TEST_F(ArithmeticRegistry, RejectsInvalidOrIncompatibleParameterBindings) {
	Expression sum = Expression::varOf(0) + Expression::varOf(1);
	Value flag = Value::boolOf(true);
	flag.signature = Signature(Signature::BOOL, boolId);
	expectFailure(checkTypes(sum, {numeric(Signature::INTEGER, 8)}, *this, {}, State(1, flag)), true);
	Expression bare = Expression::varOf(0);
	expectFailure(checkTypes(bare, {}, *this, {}, State(0, Value::intOf(8))), false);
	EXPECT_TRUE(bare.top.isVar());
}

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

TEST_F(TermRegistry, ExecutesOnlyEligibleCallsWithBoundArguments) {
	RecordingCaller caller;
	Value input = Value::boolOf(true);
	input.signature = flag;
	State parameters(0, input);
	Expression arg = Expression::varOf(0);
	SignatureTemplate eligible("buffer", {call("foo", {arg}, {Expression::intOf(8)})});
	expectSignature(eligible.evaluate(parameters, *this, caller), "buffer", {input});
	EXPECT_EQ(caller.calls, vector<int>({17}));
	EXPECT_TRUE(eligible.params.front().top.isExpr());

	SignatureTemplate runtime("buffer", {call("foo", {arg}, {Expression::intOf(16)})});
	EXPECT_TRUE(runtime.evaluate(parameters, *this, caller).empty());
	EXPECT_EQ(selections, 2);
	EXPECT_EQ(caller.calls, vector<int>({17}));
	EXPECT_EQ(lookups.size(), 1u);
	EXPECT_FALSE(is_clean());
	flag_errors(-1);
	EXPECT_TRUE(is_clean());
}

TEST_F(ArithmeticRegistry, ChecksBoundExpressionsBeforeLookupAndBoundValidation) {
	Value input = Value::intOf(8);
	input.signature = numeric(Signature::INTEGER, 8);
	State parameters(0, input);
	Expression bad = Expression::varOf(0) + Expression::boolOf(true);
	SignatureTemplate argument("buffer", {bad});
	expectFailure(argument.evaluate(parameters, *this), true);
	EXPECT_TRUE(lookups.empty());

	SignatureTemplate array("buffer", {}, {Expression::varOf(0), bad});
	Signature result = array.evaluate(parameters, *this);
	expectFailure(result, true);
	EXPECT_TRUE(result.bounds.empty());
	EXPECT_EQ(lookups.size(), 1u);
}

TEST_F(TermRegistry, ChecksBoundDefaultsAgainstResolvedTypes) {
	InstanceTemplate declaration("x", SignatureTemplate("Word"), Expression::varOf(0));
	Value value = Value::intOf(4);
	value.signature = word;
	Instance result = declaration.evaluate(State(0, value), *this);
	EXPECT_TRUE(areSame(result.defaultValue, value));
	value.signature = sample(UnsignedInteger);
	EXPECT_TRUE(declaration.evaluate(State(0, value), *this).defaultValue.isUndef());
	EXPECT_FALSE(is_clean());
	flag_errors(-1);
	EXPECT_TRUE(is_clean());
	EXPECT_TRUE(declaration.defaultValue.top.isVar());

	InstanceTemplate target("T", typeSignature(), Expression::varOf(0));
	Value selected = Value::typeOf("Word", word);
	EXPECT_TRUE(areSame(target.evaluate(State(0, selected), *this).defaultValue, selected));
	EXPECT_TRUE(is_clean());
}

TEST_F(TermRegistry, ChecksConstantDeclarationCallsOnACopy) {
	RecordingCaller caller;
	SignatureTemplate declaration("fixed", {call("increment", {Expression::intOf(7)})});
	Signature result = declaration.evaluate({}, *this, caller);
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
	EXPECT_TRUE(declaration.evaluate({}, *this, caller).empty());
	EXPECT_FALSE(is_clean());
	flag_errors(-1);
	ASSERT_TRUE(is_clean());
	EXPECT_EQ(caller.calls, vector<int>({10}));
	SignatureTemplate missingCaller("buffer", {call("ready", {})});
	EXPECT_TRUE(missingCaller.evaluate({}, *this).empty());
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
		EXPECT_TRUE(declaration.evaluate({}, *this).empty());
		EXPECT_FALSE(is_clean());
		flag_errors(-1);
		ASSERT_TRUE(is_clean());
		EXPECT_TRUE(lookups.empty());
	}
	SignatureTemplate valid("fixed", {Expression::intOf(7) + one});
	expectSignature(valid.evaluate({}, *this), "fixed", {Value::intOf(8)});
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
	Type result = declaration.evaluate({}, *this, caller);
	ASSERT_EQ(result.params.size(), 1u);
	expectInteger(result.params[0].defaultValue, 10);
	ASSERT_EQ(result.members.size(), 1u);
	Value eight = Value::intOf(8);
	eight.signature = word;
	expectSignature(result.members[0].type, "buffer", {eight}, {4});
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

struct ContextLookup : ArithmeticType {
	mutable vector<pair<int, string>> names;
	vector<int> selected;

	Signature specializeType(int id, vector<Value> params) {
		selected.push_back(id);
		return Signature(Signature::TYPE, 100 * id + (params.empty() ? 8 : params.front().ival));
	}

	Member resolveMember(int owner, string name) const {
		names.emplace_back(owner, name);
		if (owner == -1) {
			if (name == "bool") return {Signature(Signature::TYPE, 10)};
			if (name == "wire") return {Signature(Signature::TYPE, 11)};
			if (name == "Vector") return {Signature(Signature::TYPE_TEMPLATE, 0)};
			if (name == "Point") return {Signature(Signature::TYPE, 12)};
		}
		if (owner == 20 and name == "Vector") return {Signature(Signature::TYPE_TEMPLATE, 1)};
		if (owner == 30 and name == "Vector") return {Signature(Signature::TYPE_TEMPLATE, 2)};
		if (owner == 20 and name == "Point") return {Signature(Signature::TYPE, 21)};
		if (owner == -2 and name == "bool") return {Signature(Signature::BOOL, 31)};
		if (owner == -2 and name == "wire") return {Signature(Signature::WIRE, 32)};
		error("", "missing name " + name, __FILE__, __LINE__);
		return {};
	}

	Signature resolveType(string, vector<Value>) {
		ADD_FAILURE() << "unexpected legacy name lookup";
		return Signature(Signature::UNKNOWN);
	}
};

TEST_F(ContextLookup, DefersDefaultsUntilUseAndPreservesQualifiedIdentity) {
	Expression scope(Value::typeOf("geometry", 20));
	Expression target = member(scope, "Vector");
	ASSERT_TRUE(checkTypes(target, {}, *this) == Signature(Signature::TYPE_TEMPLATE, 1));
	EXPECT_TRUE(selected.empty());
	Expression bare = construct(target, {});
	Expression explicitWidth = invoke(target, {Expression::intOf(16)});
	ASSERT_TRUE(checkTypes(bare, {}, *this) == Signature(Signature::TYPE, 108));
	ASSERT_TRUE(checkTypes(explicitWidth, {}, *this) == Signature(Signature::TYPE, 116));
	EXPECT_EQ(selected, vector<int>({1, 1}));
	ASSERT_EQ(names.size(), 1u);
	EXPECT_EQ(names.front().first, 20);
	EXPECT_TRUE(is_clean());
}

TEST_F(ContextLookup, QualifiedDeclarationsMatchInvocationsAcrossModules) {
	for (int owner : {20, 30}) {
		Expression scope(Value::typeOf("module", owner));
		Expression target = member(scope, "Vector");
		Expression width = Expression::intOf(16);
		Signature expected(Signature::TYPE, owner == 20 ? 116 : 216);
		SignatureTemplate declaration(target, {width});
		EXPECT_TRUE(declaration.isConst(*this));
		EXPECT_TRUE(declaration.evaluate({}, *this) == expected);
		Expression graph = invoke(target, {width});
		ASSERT_TRUE(checkTypes(graph, {}, *this) == expected);
		graph.tidy(*this);
		EXPECT_TRUE(checkTypes(graph, {}, *this) == expected);
		target.tidy(*this);
		EXPECT_TRUE(SignatureTemplate(target, {width}).evaluate({}, *this) == expected);
	}
	for (const auto &lookup : names) EXPECT_NE(lookup.first, -1);
	EXPECT_TRUE(is_clean());
}

TEST_F(ContextLookup, ReusesDependentDeclarationTargetsAndBounds) {
	Expression target = member(Expression::varOf(0), "Vector");
	Expression size = Expression::varOf(1);
	SignatureTemplate declaration(target, {size}, {size});
	EXPECT_FALSE(SignatureTemplate(target).isConst(*this));
	for (int owner : {20, 30, 20}) {
		int width = owner == 20 ? 4 : 8;
		State bindings(0, Value::typeOf("module", owner));
		Value value = Value::intOf(width);
		value.signature = numeric(Signature::INTEGER, 8, 0, 2, false, 42);
		bindings.push_back(value);
		Signature expected(Signature::TYPE, owner == 20 ? 104 : 208, {width});
		EXPECT_TRUE(declaration.evaluate(bindings, *this) == expected);
	}
	EXPECT_TRUE(declaration.target.top.isExpr());
	EXPECT_TRUE(declaration.params.front().top.isVar());
	EXPECT_TRUE(declaration.bounds.front().top.isVar());
	EXPECT_EQ(selected, vector<int>({1, 2, 1}));
	EXPECT_TRUE(is_clean());
}

TEST_F(ContextLookup, ReusesQualifiedDeclarationsWithDependentDefaults) {
	SignatureTemplate vectorType(member(Expression::varOf(0), "Vector"));
	InstanceTemplate instance("data", vectorType, Expression::varOf(1));
	for (int owner : {20, 30}) {
		int id = owner == 20 ? 108 : 208;
		State bindings(0, Value::typeOf("module", owner));
		Value initial = Value::structOf("Vector", {}, id);
		bindings.push_back(initial);
		Instance result = instance.evaluate(bindings, *this);
		EXPECT_TRUE(result.type == Signature(Signature::TYPE, id));
		EXPECT_TRUE(areSame(result.defaultValue, initial));
	}
	EXPECT_TRUE(instance.defaultValue.top.isVar());
	EXPECT_TRUE(is_clean());
}

TEST_F(ContextLookup, QualifiedDeclarationsApplyDefaultsAndRejectInvalidTargets) {
	Expression scope(Value::typeOf("geometry", 20));
	SignatureTemplate bare(member(scope, "Vector"));
	EXPECT_TRUE(bare.evaluate({}, *this) == Signature(Signature::TYPE, 108));
	SignatureTemplate point(member(scope, "Point"));
	EXPECT_TRUE(point.evaluate({}, *this) == Signature(Signature::TYPE, 21));
	for (Expression target : {member(scope, "Missing"), Expression::intOf(3)}) {
		SignatureTemplate invalid(target, {}, {Expression::intOf(-1)});
		EXPECT_TRUE(invalid.evaluate({}, *this).empty());
		EXPECT_FALSE(is_clean());
		flag_errors(-1);
		ASSERT_TRUE(is_clean());
	}
	EXPECT_EQ(selected, vector<int>({1}));
	EXPECT_TRUE(is_clean());
}

TEST_F(ContextLookup, ResolvesUnqualifiedUsesAndPreservesBounds) {
	Expression bare = construct("Vector", {});
	ASSERT_TRUE(checkTypes(bare, {}, *this) == Signature(Signature::TYPE, 8));
	Expression target(Value::typeOf("Vector", -1, {3}));
	Expression expr = invoke(target, {Expression::intOf(16)});
	Signature expected(Signature::TYPE, 16, {3});
	ASSERT_TRUE(checkTypes(expr, {}, *this) == expected);
	EXPECT_TRUE(SignatureTemplate("Vector", {Expression::intOf(16)}, {Expression::intOf(3)}).evaluate({}, *this) == expected);
	EXPECT_EQ(selected, vector<int>({0, 0, 0}));
	ASSERT_EQ(names.size(), 3u);
	for (const auto &lookup : names) EXPECT_EQ(lookup.first, -1);
	EXPECT_TRUE(is_clean());
}

TEST_F(ContextLookup, NeverRetriesQualifiedConcreteTypesByName) {
	Expression scope(Value::typeOf("geometry", 20));
	Expression target = member(scope, "Point");
	Expression applied = invoke(target, {Expression::intOf(8)});
	EXPECT_TRUE(checkTypes(applied, {}, *this).empty());
	EXPECT_FALSE(is_clean());
	flag_errors(-1);
	ASSERT_TRUE(is_clean());
	ASSERT_EQ(names.size(), 1u);
	EXPECT_EQ(names.front().first, 20);
	EXPECT_TRUE(selected.empty());
}

TEST_F(ContextLookup, ReportsMissingNamesOnce) {
	for (Expression expr : {construct("Missing", {}), invoke(Expression(Value::typeOf("Missing")), {})}) {
		EXPECT_TRUE(checkTypes(expr, {}, *this).empty());
		EXPECT_FALSE(is_clean());
		flag_errors(-1);
		ASSERT_TRUE(is_clean());
	}
	EXPECT_TRUE(selected.empty());
}

TEST_F(ContextLookup, IntrinsicsBypassLocalShadowing) {
	EXPECT_TRUE(boolSignature().evaluate({}, *this) == Signature(Signature::TYPE, 10));
	EXPECT_TRUE(wireSignature().evaluate({}, *this) == Signature(Signature::TYPE, 11));
	Signature point(Signature::TYPE, 12);
	EXPECT_TRUE(arithmetic::equal(point, point, *this) == Signature(Signature::BOOL, 31));
	EXPECT_TRUE(isValid(point, *this) == Signature(Signature::WIRE, 32));
	EXPECT_TRUE(is_clean());
}

TEST_F(ContextLookup, BareAndExplicitEmptyUsesShareDefaults) {
	Expression bare = construct("Vector", {});
	Expression explicitUse = invoke(Expression(Value::typeOf("Vector")), {});
	Signature expected(Signature::TYPE, 8);
	EXPECT_TRUE(checkTypes(bare, {}, *this) == expected);
	EXPECT_TRUE(checkTypes(explicitUse, {}, *this) == expected);
	EXPECT_TRUE(SignatureTemplate("Vector").evaluate({}, *this) == expected);
	EXPECT_EQ(selected, vector<int>({0, 0, 0}));
	EXPECT_TRUE(is_clean());
}

struct HierarchicalRegistry : ArithmeticRegistry {
	enum { DeviceTemplate = 100, BufferTemplate };
	const Signature widthType = numeric(Signature::INTEGER, 8, 0, 2, false, 1);
	TypeTemplate device{"Device"}, buffer{"Buffer"};
	std::map<int, int> devices;
	std::map<pair<int, int>, int> buffers;
	std::map<int, Type> layouts;

	void SetUp() override {
		// UID 1 means N in Device and D in Buffer. Read N again after resolving Buffer.
		Expression n = Expression::varOf(1);
		device.params.emplace_back("N", SignatureTemplate("Width"));
		device.members.emplace_back("buffer", SignatureTemplate("Buffer", {n}));
		device.members.emplace_back("marker", SignatureTemplate("wire", {}, {n}));

		Expression w = Expression::varOf(0);
		buffer.params.emplace_back("W", SignatureTemplate("Width"));
		buffer.params.emplace_back("D", SignatureTemplate("Depth"), w * Expression::intOf(2));
		SignatureTemplate data = fixedSignature(w);
		data.bounds.push_back(Expression::varOf(1));
		buffer.members.emplace_back("data", data);
	}

	Signature resolveType(string name, vector<Value> args) {
		if (name == "Width") return widthType;
		if (name == "Depth") return resolveNumeric(widthType.id, numeric(Signature::INTEGER, 10));
		if (name == "fixed") {
			// This host binds literal widths on a unit-spaced fixed-point grid.
			Value width = args.at(0);
			if (width.signature.empty() or width.signature.isUnconstrained()) {
				bindConstant(width, numeric(Signature::REAL, 16, 0, 2, true, 2), *this);
			} else if (width.signature != widthType) {
				return Signature(Signature::UNKNOWN);
			}
			int w = width.type == Value::REAL ? int(width.rval) : width.ival;
			int offset = args.size() > 1 ? args[1].ival : 0;
			int radix = args.size() > 2 ? args[2].ival : 2;
			return resolveNumeric(2, numeric(Signature::REAL, w, offset, radix, true));
		}
		if (name == "Device") return specializeType(DeviceTemplate, std::move(args));
		if (name == "Buffer") return specializeType(BufferTemplate, std::move(args));
		return BooleanTyping::resolveType(name, args);
	}

	Member resolveMember(int owner, string name) const {
		if (owner == -1 and name == "Device") return {Signature(Signature::TYPE_TEMPLATE, DeviceTemplate)};
		if (owner == -1 and name == "Buffer") return {Signature(Signature::TYPE_TEMPLATE, BufferTemplate)};
		return ArithmeticRegistry::resolveMember(owner, name);
	}

	Signature specializeType(int templateId, vector<Value> args) {
		if (templateId >= 0 and (size_t)templateId < declarations.size()) {
			return ArithmeticType::specializeType(templateId, std::move(args));
		}
		if ((templateId != DeviceTemplate and templateId != BufferTemplate)
				or args.empty() or args.size() > (templateId == DeviceTemplate ? 1u : 2u)) {
			return Signature(Signature::UNKNOWN);
		}
		Value width = args[0];
		if (width.signature.empty() and bindConstant(width, widthType, *this).empty()) return Signature(Signature::UNKNOWN);
		if (width.signature != widthType) return Signature(Signature::UNKNOWN);
		if (templateId == DeviceTemplate) {
			int &id = devices[width.ival];
			if (id == 0) {
				Type layout = device.evaluate(State(1, width), *this);
				id = 1000 + layouts.size();
				layouts.emplace(id, layout);
			}
			return Signature(Signature::TYPE, id);
		}

		State parameters(0, width);
		Instance depth = buffer.params[1].evaluate(parameters, *this);
		Value d = args.size() == 1 ? depth.defaultValue : args[1];
		if (d.signature.empty() and bindConstant(d, depth.type, *this).empty()) return Signature(Signature::UNKNOWN);
		if (d.signature != depth.type) return Signature(Signature::UNKNOWN);
		parameters.push_back(d);
		int &id = buffers[{width.ival, d.ival}];
		if (id == 0) {
			// Reuse the evaluated parameter declaration so its default runs only once.
			Type layout(buffer.name, {buffer.params[0].evaluate(parameters, *this), depth});
			layout.members.push_back(buffer.members[0].evaluate(parameters, *this));
			id = 1000 + layouts.size();
			layouts.emplace(id, layout);
		}
		return Signature(Signature::TYPE, id);
	}
};

TEST_F(HierarchicalRegistry, SpecializesSelectedDeclarationWithDependentDefaults) {
	TypeSet types(*this);
	Value width = Value::intOf(8);
	Signature implicit = types.specializeType(BufferTemplate, {width});
	ASSERT_TRUE(implicit.isConcrete());
	EXPECT_TRUE(types.specializeType(BufferTemplate, {width, Value::intOf(16)}) == implicit);
	EXPECT_TRUE(types.resolveType("Buffer", {width}) == implicit);
	Signature overridden = types.specializeType(BufferTemplate, {width, Value::intOf(32)});
	ASSERT_TRUE(overridden.isConcrete());
	EXPECT_NE(overridden.id, implicit.id);
	EXPECT_EQ(layouts.at(implicit.id).members.at(0).type.bounds, vector<int>({16}));
	EXPECT_EQ(layouts.at(overridden.id).members.at(0).type.bounds, vector<int>({32}));
	EXPECT_EQ(layouts.size(), 2u);
	EXPECT_TRUE(is_clean());
}

TEST_F(HierarchicalRegistry, RejectsInvalidSpecializationBeforeRegistration) {
	TypeSet types(*this);
	Value width = Value::intOf(8);
	EXPECT_TRUE(types.specializeType(BufferTemplate, {}).empty());
	EXPECT_TRUE(types.specializeType(BufferTemplate, {width, width, width}).empty());
	EXPECT_TRUE(types.specializeType(99, {width}).empty());
	EXPECT_TRUE(layouts.empty());
	EXPECT_TRUE(is_clean());
}

TEST_F(HierarchicalRegistry, GraphAndDeclarationShareFixedSpecializations) {
	Signature expected = SignatureTemplate("fixed", {Expression::intOf(8)}).evaluate({}, *this);
	ASSERT_TRUE(expected.isConcrete());
	EXPECT_EQ(expected.kind, Signature::REAL);
	EXPECT_EQ(expected.width, 8);
	EXPECT_EQ(expected.offset, 0);
	EXPECT_EQ(expected.radix, 2);
	EXPECT_TRUE(expected.isSigned);

	for (Expression width : {Expression::intOf(8), Expression::realOf(8.0), Expression::realOf(8.5)}) {
		vector<Expression> args{width, Expression::intOf(0), Expression::intOf(2)};
		while (not args.empty()) {
			SCOPED_TRACE(args.size());
			for (bool graph : {false, true}) {
				SCOPED_TRACE(graph);
				testing::internal::CaptureStdout();
				Signature result(Signature::UNKNOWN);
				if (graph) {
					Expression expr = invoke(Expression(Value::typeOf("fixed")), args);
					result = checkTypes(expr, {}, *this);
					EXPECT_TRUE(expr.top.isConst());
					EXPECT_EQ(expr.top.cnst.type, Value::TYPE);
					EXPECT_EQ(expr.top.cnst.signature.id, expected.id);
				} else {
					result = SignatureTemplate("fixed", args).evaluate({}, *this);
				}
				string messages = testing::internal::GetCapturedStdout();
				int warnings = 0;
				for (size_t pos = messages.find("warning:"); pos != string::npos; pos = messages.find("warning:", pos+1)) ++warnings;
				flag_warnings(-warnings);
				bool lossy = width.top.cnst.type == Value::REAL and width.top.cnst.rval == 8.5;
				EXPECT_EQ(warnings, lossy ? 1 : 0) << messages;
				if (lossy) { EXPECT_NE(messages.find("loses precision"), string::npos) << messages; }
				EXPECT_EQ(result.id, expected.id);
			}
			args.pop_back();
		}
	}
	EXPECT_EQ(specializations.size(), 1u);
	Signature shifted = fixedSignature(8, -1, 2).evaluate({}, *this);
	Signature decimal = fixedSignature(8, 0, 10).evaluate({}, *this);
	EXPECT_NE(shifted.id, expected.id);
	EXPECT_NE(decimal.id, expected.id);
	EXPECT_NE(shifted.id, decimal.id);
	EXPECT_TRUE(is_clean());
}

TEST_F(HierarchicalRegistry, SpecializesNestedDeclarationsInLocalScopes) {
	TypeSet types(*this);
	for (int n : {8, 16, 8}) {
		Signature outer = types.resolveType("Device", {Value::intOf(n)});
		const Type &deviceLayout = layouts.at(outer.id);
		ASSERT_EQ(deviceLayout.members.size(), 2u);
		EXPECT_EQ(deviceLayout.members[1].type.bounds, vector<int>({n}));
		Signature inner = deviceLayout.members[0].type;
		const Type &bufferLayout = layouts.at(inner.id);
		const Value &depth = bufferLayout.params.at(1).defaultValue;
		expectInteger(depth, n * 2);
		EXPECT_EQ(depth.signature.width, 10);
		const Signature &data = bufferLayout.members.at(0).type;
		EXPECT_EQ(data.kind, Signature::REAL);
		EXPECT_EQ(data.width, n);
		EXPECT_EQ(data.bounds, vector<int>({n * 2}));
		EXPECT_TRUE(types.resolveType("Buffer", {Value::intOf(n), Value::intOf(n * 2)}) == inner);
	}
	EXPECT_EQ(layouts.size(), 4u);
	EXPECT_NE(devices.at(8), devices.at(16));
	EXPECT_NE(buffers.at({8, 16}), buffers.at({16, 32}));

	Signature overridden = types.resolveType("Buffer", {Value::intOf(8), Value::intOf(17)});
	EXPECT_NE(overridden.id, buffers.at({8, 16}));
	const Type &layout = layouts.at(overridden.id);
	EXPECT_EQ(layout.members.at(0).type.bounds, vector<int>({17}));
	expectInteger(layout.params.at(1).defaultValue, 16);
	EXPECT_EQ(types.resolveType("Buffer", {Value::intOf(8)}).id, buffers.at({8, 16}));
	EXPECT_EQ(layouts.size(), 5u);

	EXPECT_TRUE(device.members[0].type.params[0].top.isVar());
	EXPECT_TRUE(buffer.members[0].type.params[0].top.isVar());
	EXPECT_TRUE(buffer.members[0].type.bounds[0].top.isVar());
	EXPECT_TRUE(buffer.params[1].defaultValue.top.isExpr());
	EXPECT_TRUE(is_clean());
}

struct NestedBindings : ArithmeticRegistry {
	Signature resolveType(string name, vector<Value> params) {
		// Keep the lookup trace, but give repeated specializations stable IDs.
		Signature result = ArithmeticType::resolveType(name, params);
		if (name == "fixed") {
			result.id = 200 + result.width;
		} else if (name == "chan") {
			result.id = 300 + params.at(0).signature.id;
		}
		return result;
	}
};

TEST_F(NestedBindings, SpecializesNestedInvocationsFromIndependentBindings) {
	Expression width = Expression::varOf(0) + Expression::intOf(1);
	Expression fixed = invoke(Expression(Value::typeOf("fixed")), {width});
	const Expression source = invoke(Expression(Value::typeOf("chan")), {fixed});
	for (int w : {7, 15, 7}) {
		lookups.clear();
		Value parameter = Value::intOf(w);
		parameter.signature = numeric(Signature::INTEGER, 8);
		Expression expr = source;
		Signature result = checkTypes(expr, {}, *this, {}, State(0, parameter));
		ASSERT_TRUE(result.isConcrete());
		ASSERT_EQ(lookups.size(), 2u);
		EXPECT_EQ(lookups[0].name, "fixed");
		ASSERT_EQ(lookups[0].params.size(), 1u);
		const Value &size = lookups[0].params.front();
		expectInteger(size, w + 1);
		EXPECT_EQ(size.signature.kind, Signature::INTEGER);
		EXPECT_EQ(size.signature.width, 9);
		EXPECT_EQ(lookups[1].name, "chan");
		ASSERT_EQ(lookups[1].params.size(), 1u);
		const Value &element = lookups[1].params.front();
		EXPECT_EQ(element.type, Value::TYPE);
		EXPECT_EQ(element.signature.kind, Signature::REAL);
		EXPECT_EQ(element.signature.width, w + 1);
		EXPECT_EQ(element.signature.id, 200 + w + 1);
		ASSERT_TRUE(expr.top.isConst());
		EXPECT_TRUE(areSame(expr.top.cnst, Value::typeOf("chan", 500 + w + 1)));
		EXPECT_TRUE(result == expr.top.cnst.signature);
		EXPECT_EQ(expr.size(), 0u);
	}
	ASSERT_EQ(source.size(), 3u);
	const Operation &outer = *source.getExpr(source.top.index);
	const Operation &inner = *source.getExpr(outer.operands.at(1).index);
	const Operation &sum = *source.getExpr(inner.operands.at(1).index);
	EXPECT_TRUE(outer.signature.empty());
	EXPECT_TRUE(inner.signature.empty());
	EXPECT_TRUE(sum.signature.empty());
	EXPECT_TRUE(sum.operands.at(0) == Operand::varOf(0));
	EXPECT_TRUE(is_clean());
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

TEST_F(ArithmeticType, TidyPreservesMixedNumericArgumentsForChecking) {
	Expression one = Expression::intOf(1);
	Expression real = Expression::realOf(2.5);
	for (Expression width : {one + real, real + one}) {
		Expression expr = invoke(Expression(Value::typeOf("T")), {width});
		expr.tidy(*this);
		ASSERT_TRUE(is_clean());
		ASSERT_TRUE(lookups.empty());
		ASSERT_TRUE(expr.top.isExpr());
		EXPECT_TRUE(arithmetic::checkTypes(expr, {}, *this).empty());
		EXPECT_FALSE(is_clean());
		flag_errors(-1);
		ASSERT_TRUE(is_clean());
		EXPECT_TRUE(lookups.empty());
	}
}

TEST_F(ArithmeticType, TidyFoldsSameKindNumericArguments) {
	Expression expr = invoke(Expression(Value::typeOf("T")), {
		Expression::intOf(1) + Expression::intOf(2),
		Expression::realOf(1.0) + Expression::realOf(2.5)});
	expr.tidy(*this);
	ASSERT_TRUE(expr.top.isConst());
	expectSignature(expr.top.cnst.signature, "T", {Value::intOf(3), Value::realOf(3.5)});
	EXPECT_TRUE(is_clean());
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
	Signature result = missing.evaluate({}, *this);
	EXPECT_TRUE(result.empty());
	EXPECT_FALSE(is_clean());
	flag_errors(-1);
	ASSERT_TRUE(is_clean());
}

TEST_F(ArithmeticType, RequiresSpecializationBeforePassingTypeParameters) {
	Value decl = Value::typeOf("Buffer", Signature(Signature::TYPE_TEMPLATE, 42));
	EXPECT_FALSE(decl.isUnresolvedIdentity());
	EXPECT_TRUE(Value::typeOf("Buffer", 42).isConcreteParameter());
	for (Value param : {decl, Value::arrOf({decl})}) {
		EXPECT_FALSE(param.isConcreteParameter());
		Expression pending = invoke(Expression(Value::typeOf("chan")), {Expression(param)});
		pending.tidy(*this);
		ASSERT_TRUE(pending.top.isExpr());
		EXPECT_EQ(pending.getExpr(pending.top.index)->func, Operation::INVOKE);
		SignatureTemplate channel("chan", {Expression(param)});
		EXPECT_TRUE(channel.evaluate({}, *this).empty());
		flag_errors(-1);
		ASSERT_TRUE(is_clean());
		EXPECT_TRUE(arithmetic::invoke(Value::typeOf("chan"), {param}, *this).isUndef());
		flag_errors(-1);
		ASSERT_TRUE(is_clean());
	}
	EXPECT_TRUE(lookups.empty());
}

TEST_F(ArithmeticType, RejectsTermsAsTypeParameters) {
	Value term = Value::termOf("foo", 42);
	for (Value param : {term, Value::arrOf({term})}) {
		SignatureTemplate declaration("chan", {Expression(param)});
		Signature result = declaration.evaluate({}, *this);
		EXPECT_TRUE(result.empty());
		EXPECT_FALSE(is_clean());
		flag_errors(-1);
		ASSERT_TRUE(is_clean());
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
	Signature channel = chanSignature(fixedInvocation()).evaluate({}, *this);
	expectSignature(channel, "chan", {Value::typeOf("fixed", Signature(Signature::REAL, 0))});
}

TEST_F(ArithmeticType, ChecksSuppliedDefaultsBeforeEvaluation) {
	Expression one = Expression::intOf(1);
	Expression half = Expression::realOf(2.5);
	for (Expression expr : {one + half, half + one}) {
		InstanceTemplate declaration("x", fixedSignature(8), expr);
		EXPECT_TRUE(declaration.evaluate({}, *this).defaultValue.isUndef());
		EXPECT_FALSE(is_clean());
		flag_errors(-1);
		ASSERT_TRUE(is_clean());
	}
}

TEST_F(BooleanTyping, BindsLiteralDefaultsOnCopies) {
	for (Expression literal : {Expression::intOf(8), Expression::realOf(2.5)}) {
		InstanceTemplate declaration("x", fixedSignature(8), literal);
		Instance result = declaration.evaluate({}, *this);
		ASSERT_FALSE(result.defaultValue.isUndef());
		EXPECT_TRUE(result.defaultValue.signature == result.type);
		EXPECT_TRUE(sameData(result.defaultValue, literal.top.cnst.type == Value::REAL ? Value::realOf(2.0) : Value::intOf(8)));
		EXPECT_TRUE(sameData(declaration.defaultValue.top.cnst, literal.top.cnst));
		EXPECT_TRUE(declaration.defaultValue.top.cnst.signature.empty());
	}
	InstanceTemplate flag("flag", boolSignature(), Expression::boolOf(true));
	Instance result = flag.evaluate({}, *this);
	EXPECT_TRUE(result.defaultValue.signature == result.type);
	EXPECT_TRUE(InstanceTemplate("x", fixedSignature(8)).evaluate({}, *this).defaultValue.isUndef());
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
		Instance result = declaration.evaluate({}, *this);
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
	Instance result = declaration.evaluate({}, *this, caller);
	EXPECT_TRUE(result.defaultValue.signature == word);
	EXPECT_TRUE(is_clean());
	InstanceTemplate mismatch("size", ufixedSignature(16), initial);
	EXPECT_TRUE(mismatch.evaluate({}, *this, caller).defaultValue.isUndef());
	EXPECT_FALSE(is_clean());
	flag_errors(-1);
	ASSERT_TRUE(is_clean());
	InstanceTemplate missing("size", SignatureTemplate(""), initial);
	EXPECT_TRUE(missing.evaluate({}, *this, caller).type.empty());
	EXPECT_EQ(caller.calls, vector<int>({7, 7}));
	flag_errors(-1);
	EXPECT_TRUE(is_clean());
}

TEST_F(ArithmeticType, ResolvesConstantInstanceDefault) {
	InstanceTemplate declaration("element", typeSignature(), fixedInvocation());
	Instance instance = declaration.evaluate({}, *this);
	ASSERT_EQ(instance.defaultValue.type, Value::TYPE);
	expectSignature(instance.defaultValue.signature, "fixed", {Value::intOf(8)});
}

TEST_F(ArithmeticType, ResolvesInvocationBeforeCheckingBoundKind) {
	SignatureTemplate declaration("wire", {}, {fixedInvocation()});
	ASSERT_TRUE(is_clean());
	Signature signature = declaration.evaluate({}, *this);
	EXPECT_FALSE(is_clean());
	flag_errors(-1);
	EXPECT_TRUE(is_clean());
	EXPECT_TRUE(signature.empty());
	ASSERT_EQ(lookups.size(), 2u);
	EXPECT_EQ(lookups[1].name, "fixed");
}

TEST_F(ArithmeticRegistry, EvaluatesSignatureParametersAndBoundsSeparately) {
	Value count = Value::intOf(4), width = Value::intOf(8), one = Value::intOf(1);
	count.signature = width.signature = one.signature = numeric(Signature::INTEGER, 8);
	State values(0, count);
	values.push_back(width);

	SignatureTemplate declaration("buffer",
		{Expression::varOf(1) + Expression(one)},
		{Expression::varOf(0), Expression::intOf(2)});
	Signature signature = declaration.evaluate(values, *this);

	Value expected = Value::intOf(9);
	ASSERT_EQ(specializations.size(), 1u);
	expected.signature = specializations.front().second;
	expectSignature(signature, "buffer", {expected}, {4, 2});
}

TEST_F(ArithmeticType, ChecksConstantBoundArithmeticBeforeRangeValidation) {
	Expression one = Expression::intOf(1);
	Expression real = Expression::realOf(2.5);
	for (Expression bound : {one + real, real + one, Expression::varOf(0)}) {
		SignatureTemplate declaration("wire", {}, {one, bound});
		Signature result = declaration.evaluate({}, *this);
		EXPECT_TRUE(result.empty());
		EXPECT_TRUE(result.bounds.empty());
		EXPECT_FALSE(is_clean());
		flag_errors(-1);
		ASSERT_TRUE(is_clean());
	}
	SignatureTemplate valid("wire", {}, {Expression::intOf(7) + one});
	expectSignature(valid.evaluate({}, *this), "wire", {}, {8});
	EXPECT_TRUE(is_clean());
}

TEST_F(TermRegistry, ChecksConstantBoundsOnCopiesAndStopsAtFirstFailure) {
	RecordingCaller caller;
	Expression seven = Expression::intOf(7);
	Expression bound = call("increment", {seven});
	SignatureTemplate valid("wire", {}, {bound});
	expectSignature(valid.evaluate({}, *this, caller), "wire", {}, {8});
	EXPECT_EQ(caller.calls, vector<int>({7}));
	const Expression &original = valid.bounds.front();
	ASSERT_TRUE(original.top.isExpr());
	EXPECT_EQ(original.getExpr(original.top.index)->operands.front().cnst.type, Value::LABEL);

	SignatureTemplate invalid("wire", {}, {seven, call("test", {seven}), bound});
	Signature result = invalid.evaluate({}, *this, caller);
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
	expectSignature(declaration.evaluate({}, *this), "wire", {}, {0, maximum});
	EXPECT_TRUE(is_clean());
}

TEST_F(ArithmeticType, RejectsInvalidArrayBoundsWithoutPartialSignatures) {
	for (const Expression &bound : {Expression::boolOf(true), Expression::realOf(1.5),
			Expression::U(Value::INT), Expression::intOf(-1),
			Expression::intOf(int64_t(std::numeric_limits<int>::max()) + 1)}) {
		SignatureTemplate declaration("wire", {}, {Expression::intOf(4), bound});
		ASSERT_TRUE(is_clean());
		Signature signature = declaration.evaluate({}, *this);
		EXPECT_FALSE(is_clean());
		flag_errors(-1);
		EXPECT_TRUE(signature.empty());
		EXPECT_TRUE(signature.bounds.empty());
	}
}

TEST_F(ArithmeticType, ResolvesConstantSignatureWithMixedArguments) {
	SignatureTemplate declaration("buffer", {Expression::intOf(12), Expression::boolOf(true)},
		{Expression::intOf(3), Expression::intOf(5)});
	Signature signature = declaration.evaluate({}, *this);
	expectSignature(signature, "buffer", {Value::intOf(12), Value::boolOf(true)}, {3, 5});
}

TEST_F(BooleanTyping, EvaluatesTypeParametersAndMembers) {
	Value width = Value::intOf(13);
	// The recording registry assigns ID 0 to the first lookup, ufixed<16>.
	width.signature = numeric(Signature::REAL, 16);
	State values(0, width);

	TypeTemplate declaration("register",
		{InstanceTemplate("width", ufixedSignature(Expression::intOf(16)), Expression::varOf(0))},
		{InstanceTemplate("data", fixedSignature(Expression::varOf(0), Expression::intOf(-2))),
		 InstanceTemplate("ready", boolSignature(), Expression::boolOf(false))});
	Type type = declaration.evaluate(values, *this);

	EXPECT_EQ(type.name, "register");
	ASSERT_EQ(type.params.size(), 1u);
	EXPECT_EQ(type.params[0].name, "width");
	expectFixedSignature(type.params[0].type, "ufixed", 16, 0, 2);
	expectInteger(type.params[0].defaultValue, 13);
	ASSERT_EQ(type.members.size(), 2u);
	EXPECT_EQ(type.members[0].name, "data");
	expectSignature(type.members[0].type, "fixed", {width, Value::intOf(-2), Value::intOf(2)});
	EXPECT_TRUE(type.members[0].defaultValue.isUndef());
	EXPECT_EQ(type.members[1].name, "ready");
	EXPECT_TRUE(type.members[1].type == Signature(Signature::BOOL, boolId));
	ASSERT_EQ(type.members[1].defaultValue.type, Value::BOOL);
	EXPECT_FALSE(type.members[1].defaultValue.bval);
}

TEST_F(ArithmeticType, EvaluatesBuiltinSignatures) {
	expectSignature(typeSignature().evaluate({}, *this), "type");
	expectSignature(wireSignature().evaluate({}, *this), "wire");
	expectSignature(boolSignature().evaluate({}, *this), "bool");

	Value wire = Value::typeOf("wire", 1);
	State values(0, wire);
	expectSignature(chanSignature(Expression::varOf(0)).evaluate(values, *this), "chan", {wire});
	expectSignature(chanSignature(wire).evaluate({}, *this), "chan", {wire});

	expectFixedSignature(ufixedSignature(16).evaluate({}, *this), "ufixed", 16, 0, 2);
	expectFixedSignature(fixedSignature(32, -4, 10).evaluate({}, *this), "fixed", 32, -4, 10);
	expectFixedSignature(fixedSignature(Expression::intOf(32), Expression::intOf(-4),
		Expression::intOf(10)).evaluate({}, *this), "fixed", 32, -4, 10);
}

TEST_F(ArithmeticType, DeclaresBuiltinTypeParameters) {
	for (const TypeTemplate &declaration : {typeType(), wireType(), boolType()}) {
		Type type = declaration.evaluate({}, *this);
		EXPECT_EQ(type.name, declaration.name);
		EXPECT_TRUE(type.params.empty());
		EXPECT_TRUE(type.members.empty());
	}

	Type channel = chanType().evaluate({}, *this);
	EXPECT_EQ(channel.name, "chan");
	ASSERT_EQ(channel.params.size(), 1u);
	EXPECT_EQ(channel.params[0].name, "type");
	expectSignature(channel.params[0].type, "type");
	EXPECT_TRUE(channel.params[0].defaultValue.isUndef());
	EXPECT_TRUE(channel.members.empty());

	for (const TypeTemplate &declaration : {ufixedType(), fixedType()}) {
		SCOPED_TRACE(declaration.name);
		Type type = declaration.evaluate({}, *this);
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
