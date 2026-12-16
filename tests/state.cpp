#include <gtest/gtest.h>

#include <arithmetic/state.h>

using namespace arithmetic;

TEST(State, EqualityWithTrailingSlots) {
	for (State prefix : {State(), State(0, Value::vdd())}) {
		for (Value tail : {Value::U(), Value::undef(), Value::vdd()}) {
			State longer = prefix;
			longer.push_back(tail);
			bool equal = tail.isUnknown() or tail.isUndef();
			EXPECT_EQ(prefix == longer, equal);
			EXPECT_EQ(longer == prefix, equal);
			EXPECT_EQ(prefix != longer, not equal);
			EXPECT_EQ(longer != prefix, not equal);
		}
	}
}
