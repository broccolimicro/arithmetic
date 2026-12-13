#include <gtest/gtest.h>
#include <limits>

#include <arithmetic/template.h>
#include <common/message.h>

using namespace arithmetic;

namespace {

void expectInteger(const Value &value, int64_t expected) {
	ASSERT_EQ(value.type, Value::INT);
	EXPECT_EQ(value.ival, expected);
}

struct ArithmeticType : testing::Test {
	struct Lookup {
		string name;
		vector<Value> params;
	};

	vector<Lookup> lookups;

	int resolveType(string name, vector<Value> params) {
		lookups.push_back({name, params});
		return (int)lookups.size() - 1;
	}

	int resolveTerm(string, vector<Value>) { return -1; }
	int resolveMember(int, string) const { return -1; }
	Signature memberType(int, int) const { return Signature(Signature::UNKNOWN); }
	bool checkTypes(int, vector<Signature>) { return false; }

	void expectSignature(const Signature &signature, string name, vector<Value> params = {}, vector<int> bounds = {}) {
		ASSERT_EQ(signature.kind, Signature::TYPE);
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

TEST_F(ArithmeticType, ReportsNonIntegerArrayBound) {
	SignatureTemplate declaration("wire", {}, {Expression::boolOf(true)});
	ASSERT_TRUE(is_clean());

	Signature signature = declaration.evaluate(State(), *this, Caller());

	const bool reportedError = !is_clean();
	if (reportedError) {
		flag_errors(-1);
	}
	EXPECT_TRUE(reportedError);
	expectSignature(signature, "wire", {}, {-1});
}

TEST_F(ArithmeticType, RejectsNonvalidAndUnrepresentableArrayBounds) {
	for (const Expression &bound : {Expression::U(Value::INT),
		Expression::intOf(int64_t(std::numeric_limits<int>::max()) + 1)}) {
		SignatureTemplate declaration("wire", {}, {bound});
		ASSERT_TRUE(is_clean());
		Signature signature = declaration.evaluate(State(), *this, Caller());
		const bool reportedError = !is_clean();
		if (reportedError) {
			flag_errors(-1);
		}
		EXPECT_TRUE(reportedError);
		EXPECT_EQ(signature.bounds, (std::vector<int>{-1}));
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
