#include <gtest/gtest.h>

#include <arithmetic/algorithm.h>
#include <arithmetic/expression.h>
#include <arithmetic/rewrite.h>
#include <common/mapping.h>
#include <common/text.h>

using namespace arithmetic;
using namespace std;

/*TEST(Unpack, Arrays) {
	


}*/

TEST(Unpack, Structs) {
	Expression a = Expression::varOf(0);
	Expression b = Expression::varOf(1);
	Expression c = Expression::varOf(2);
	Expression d = Expression::varOf(3);

	auto rules = RuleSet({
		(isValid(construct("test", {a, b}))) > a,
		(~construct("test", {a, b})) > (~a),
		(construct("test", {a, b}) & construct("test", {c, d})) > (a&c),
		(construct("test", {a, b}) | construct("test", {c, d})) > (a|c),

		(isTrue(construct("test", {a, b}))) > (a&isTrue(b)),
		(!construct("test", {a, b})) > construct("test", {a, !b}),
		(construct("test", {a, b}) && construct("test", {c, d})) > construct("test", {a&c, b&&d}),
		(construct("test", {a, b}) || construct("test", {c, d})) > construct("test", {((a&isTrue(b))|(c&isTrue(d))), (isValid(a)&&b)||(isValid(c)&&d)}),

		(construct("test", {a, b}) + construct("test", {c, d})) > construct("test", {a&c, b+d}),
		(construct("test", {a, b}) - construct("test", {c, d})) > construct("test", {a&c, b-d}),
		(construct("test", {a, b}) * construct("test", {c, d})) > construct("test", {a&c, b*d}),
		(construct("test", {a, b}) / construct("test", {c, d})) > construct("test", {a&c, b/d}),
		
		(construct("test", {a, b}) == construct("test", {c, d})) > construct("test", {a&c, b==d}),
		(construct("test", {a, b}) != construct("test", {c, d})) > construct("test", {a&c, b!=d}),
		(construct("test", {a, b}) < construct("test", {c, d})) > construct("test", {a&c, b<d}),
		(construct("test", {a, b}) > construct("test", {c, d})) > construct("test", {a&c, b>d}),
		(construct("test", {a, b}) <= construct("test", {c, d})) > construct("test", {a&c, b<=d}),
		(construct("test", {a, b}) >= construct("test", {c, d})) > construct("test", {a&c, b>=d}),
	});

	Expression x = construct("test", {Expression::varOf(0), Expression::varOf(1)});
	Expression y = construct("test", {Expression::varOf(2), Expression::varOf(3)});
	Expression z = construct("test", {Expression::varOf(4), Expression::varOf(5)});
	Expression w = construct("test", {Expression::varOf(6), Expression::varOf(7)});

	Expression dut = isTrue(x==y||z==w);
	dut.minimize(rules);
	dut.minimize();
	Expression left = a & c & isTrue(b == d);
	Expression right = Expression::varOf(4) & Expression::varOf(6)
		& isTrue(Expression::varOf(5) == Expression::varOf(7));
	Expression expected = left | right;
	expected.tidy();
	EXPECT_TRUE(areSame(dut, expected)) << dut;
	for (int mask = 0; mask < 256; ++mask) {
		State state;
		bool valid[4], data[4];
		for (int i = 0; i < 4; ++i) {
			valid[i] = mask & (1 << (2*i));
			data[i] = mask & (1 << (2*i+1));
			state.push_back(valid[i] ? Value::vdd() : Value::gnd());
			state.push_back(Value::boolOf(data[i]));
		}
		bool first = valid[0] and valid[1] and data[0] == data[1];
		bool second = valid[2] and valid[3] and data[2] == data[3];
		EXPECT_TRUE(sameData(evaluate(dut, dut.top, state).val,
			first or second ? Value::vdd() : Value::gnd())) << mask;
	}
}

