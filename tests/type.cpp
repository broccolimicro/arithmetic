#include <gtest/gtest.h>

#include <arithmetic/type.h>
#include <common/message.h>

using namespace arithmetic;

namespace {

void expectInteger(const Value &value, int64_t expected) {
	ASSERT_EQ(value.type, Value::INT);
	EXPECT_EQ(value.ival, expected);
}

void expectFixedSignature(const Signature &signature, const char *name, int width, int offset, int radix) {
	EXPECT_EQ(signature.name, name);
	EXPECT_TRUE(signature.bounds.empty());
	ASSERT_EQ(signature.params.size(), 3u);
	expectInteger(signature.params[0], width);
	expectInteger(signature.params[1], offset);
	expectInteger(signature.params[2], radix);
}

}

TEST(ArithmeticType, EvaluatesSignatureParametersAndBoundsSeparately) {
	State values;
	values.push_back(Value::intOf(4));
	values.push_back(Value::intOf(8));

	SignatureTemplate declaration("buffer",
		{Expression::varOf(1) + Expression::intOf(1)},
		{Expression::varOf(0), Expression::intOf(2)});
	Signature signature = declaration.evaluate(values, TypeSet(), Caller());

	EXPECT_EQ(signature.name, "buffer");
	EXPECT_EQ(signature.bounds, (std::vector<int>{4, 2}));
	ASSERT_EQ(signature.params.size(), 1u);
	expectInteger(signature.params[0], 9);
}

TEST(ArithmeticType, ReportsNonIntegerArrayBound) {
	SignatureTemplate declaration("wire", {}, {Expression::boolOf(true)});
	ASSERT_TRUE(is_clean());

	Signature signature = declaration.evaluate(State(), TypeSet(), Caller());

	const bool reportedError = !is_clean();
	if (reportedError) {
		flag_errors(-1);
	}
	EXPECT_TRUE(reportedError);
	EXPECT_TRUE(signature.params.empty());
}

TEST(ArithmeticType, RejectsNonvalidAndUnrepresentableArrayBounds) {
	for (const Expression &bound : {Expression::U(Value::INT),
		Expression::intOf(int64_t(std::numeric_limits<int>::max()) + 1)}) {
		SignatureTemplate declaration("wire", {}, {bound});
		ASSERT_TRUE(is_clean());
		Signature signature = declaration.evaluate(State(), TypeSet(), Caller());
		const bool reportedError = !is_clean();
		if (reportedError) {
			flag_errors(-1);
		}
		EXPECT_TRUE(reportedError);
		EXPECT_EQ(signature.bounds, (std::vector<int>{-1}));
	}
}

TEST(ArithmeticType, ConvertsConcreteSignatureToTemplate) {
	Signature original("buffer", {Value::intOf(12), Value::boolOf(true)}, {3, 5});

	Signature signature = SignatureTemplate(original).evaluate(State(), TypeSet(), Caller());

	EXPECT_EQ(signature.name, original.name);
	EXPECT_EQ(signature.bounds, original.bounds);
	ASSERT_EQ(signature.params.size(), 2u);
	expectInteger(signature.params[0], 12);
	ASSERT_EQ(signature.params[1].type, Value::BOOL);
	EXPECT_TRUE(signature.params[1].bval);
}

TEST(ArithmeticType, EvaluatesTypeParametersAndMembers) {
	State values;
	values.push_back(Value::intOf(13));

	TypeTemplate declaration("register",
		{InstanceTemplate("width", ufixedTemplate(Expression::intOf(16)), Expression::varOf(0))},
		{InstanceTemplate("data", fixedTemplate(Expression::varOf(0), Expression::intOf(-2))),
		 InstanceTemplate("ready", boolTemplate(), Expression::boolOf(false))});
	Type type = declaration.evaluate(values, TypeSet(), Caller());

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
	EXPECT_EQ(type.members[1].type.name, "bool");
	ASSERT_EQ(type.members[1].defaultValue.type, Value::BOOL);
	EXPECT_FALSE(type.members[1].defaultValue.bval);
}

TEST(ArithmeticType, EvaluatesBuiltinSignatures) {
	EXPECT_EQ(typeTemplate().evaluate(State(), TypeSet(), Caller()).name, typeSig().name);
	EXPECT_EQ(wireTemplate().evaluate(State(), TypeSet(), Caller()).name, wireSig().name);
	EXPECT_EQ(boolTemplate().evaluate(State(), TypeSet(), Caller()).name, boolSig().name);

	State values;
	values.push_back(Value::labelOf("wire"));
	Signature channel = chanTemplate(Expression::varOf(0)).evaluate(values, TypeSet(), Caller());
	Signature expected = chanSig(Value::labelOf("wire"));
	EXPECT_EQ(channel.name, expected.name);
	EXPECT_TRUE(channel.bounds.empty());
	ASSERT_EQ(channel.params.size(), 1u);
	EXPECT_EQ(channel.params[0].type, expected.params[0].type);
	EXPECT_EQ(channel.params[0].sval, expected.params[0].sval);

	expectFixedSignature(ufixedSig(16), "ufixed", 16, 0, 2);
	expectFixedSignature(fixedSig(32, -4, 10), "fixed", 32, -4, 10);
	expectFixedSignature(fixedTemplate(Expression::intOf(32), Expression::intOf(-4),
		Expression::intOf(10)).evaluate(State(), TypeSet(), Caller()), "fixed", 32, -4, 10);
}

TEST(ArithmeticType, DeclaresBuiltinTypeParameters) {
	for (const TypeTemplate &declaration : {typeType(), wireType(), boolType()}) {
		Type type = declaration.evaluate(State(), TypeSet(), Caller());
		EXPECT_EQ(type.name, declaration.name);
		EXPECT_TRUE(type.params.empty());
		EXPECT_TRUE(type.members.empty());
	}

	Type channel = chanType().evaluate(State(), TypeSet(), Caller());
	EXPECT_EQ(channel.name, "chan");
	ASSERT_EQ(channel.params.size(), 1u);
	EXPECT_EQ(channel.params[0].name, "type");
	EXPECT_EQ(channel.params[0].type.name, "type");
	EXPECT_TRUE(channel.params[0].defaultValue.isUndef());
	EXPECT_TRUE(channel.members.empty());

	for (const TypeTemplate &declaration : {ufixedType(), fixedType()}) {
		SCOPED_TRACE(declaration.name);
		Type type = declaration.evaluate(State(), TypeSet(), Caller());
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
