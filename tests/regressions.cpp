#include "type_fixtures.h"

#include <arithmetic/check.h>
#include <arithmetic/evaluate.h>

namespace arithmetic_test {

// R14
TEST_F(ArithmeticRegistry, MinimizedSumPreservesShiftTruncation) {
	Expression x = Expression::varOf(0);
	Expression input = (x + x) << Expression::intOf(1);
	Signature word = numeric(Signature::INTEGER, 4, 0, 2, false, 17);
	State state(0, Value::intOf(8));
	ASSERT_EQ(checkTypes(input, {word}, *this).width, 5);
	expectInteger(evaluate(input, input.top, state).val, 0);

	Expression output = input.minimized();
	EXPECT_EQ(checkTypes(output, {word}, *this).width, 5);
	expectInteger(evaluate(output, output.top, state).val, 0);
}

// R15
TEST_F(ArithmeticRegistry, MinimizedFixedPointIdentitiesPreserveEncodingAndValue) {
	Expression x = Expression::varOf(0);
	Signature fixed = numeric(Signature::REAL, 4, 1, 2, false, 14);
	State state(0, Value::intOf(2));
	for (Expression input : {x / x, x + (-x), x * Expression::intOf(0)}) {
		SCOPED_TRACE(input.to_string());
		Signature before = checkTypes(input, {fixed}, *this);
		ASSERT_TRUE(before.isConcrete());
		ASSERT_EQ(before.kind, Signature::REAL);
		Value expected = evaluate(input, input.top, state).val;
		Expression output = input.minimized();
		Signature after = checkTypes(output, {fixed}, *this);
		EXPECT_TRUE(after.isConcrete());
		EXPECT_EQ(after.kind, before.kind);
		EXPECT_TRUE(sameData(evaluate(output, output.top, state).val, expected));
	}
}

// T14
TEST_F(ArithmeticRegistry, RejectsAnonymousTupleAsScalarCastSource) {
	Signature wire(Signature::WIRE, wireId);
	Expression tuple = construct({Expression::varOf(0), Expression::varOf(1)});
	Expression input = cast("bool", tuple);
	EXPECT_TRUE(checkTypes(input, {wire, wire}, *this).empty());
	EXPECT_FALSE(is_clean());
	if (not is_clean()) {
		flag_errors(-1);
	}
	EXPECT_TRUE(is_clean());
}

}
