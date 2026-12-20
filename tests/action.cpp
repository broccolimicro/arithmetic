#include <gtest/gtest.h>

#include <arithmetic/action.h>

using namespace arithmetic;

TEST(Action, ObservesSourceAndUsesLocalDestination) {
	Expression buffer = Expression::varOf(0), index = Expression::varOf(1);
	Expression data = Expression::varOf(2), gate = Expression::varOf(3);
	State local, global, observations, writes;
	local.values = {Value::arrOf({1, 2}), Value::intOf(0), Value::U(Value::INT), Value::U()};
	global.values = {local.values[0], Value::intOf(1), Value::intOf(7), Value::vdd()};
	observations.extendU(4);
	Action(buffer(index), sync(data, gate)).evaluate(writes, local, global, &observations);

	State next = localAssign(local, writes, true);
	EXPECT_TRUE(sameData(next.get(0), Value::arrOf({7, 2})));
	EXPECT_TRUE(observations.get(1).isUnknown());
	EXPECT_TRUE(sameData(observations.get(2), Value::intOf(7)));
	EXPECT_TRUE(observations.get(3).isValid());
	EXPECT_TRUE(local.get(2).isUnknown());
}

TEST(Parallel, ObservationsNeverFeedSiblingActions) {
	Expression gate = Expression::varOf(0), x = Expression::varOf(1), y = Expression::varOf(2);
	Action observe(x, ~gate), read(y, gate);
	State local(0, Value::U()), global(0, Value::gnd());
	for (Parallel group : {observe & read, read & observe}) {
		State observations(0, Value::U());
		State writes = group.evaluate(local, global, &observations);
		EXPECT_TRUE(writes.get(1).isValid());
		EXPECT_TRUE(writes.get(2).isUnknown());
		EXPECT_TRUE(observations.get(0).isNeutral());
		EXPECT_TRUE(local.get(0).isUnknown());
		EXPECT_EQ(writes, group.evaluate(local, global, nullptr));
	}
}

TEST(Choice, ObservationsFollowAlternativeOrder) {
	Expression a = Expression::varOf(0), b = Expression::varOf(1);
	Expression x = Expression::varOf(2), y = Expression::varOf(3);
	State local, global;
	local.values = {Value::U(), Value::U()};
	global.values = {Value::vdd(), Value::vdd()};
	Choice choice({Parallel(x, a), Parallel(y, b), Action(x, a) & Action(y, b), Parallel()});
	Region observations;
	Region writes = choice.evaluate(local, global, &observations);
	ASSERT_EQ(writes.states.size(), 4u);
	ASSERT_EQ(observations.states.size(), 4u);
	EXPECT_EQ(observations[0], State(0, Value::vdd()));
	EXPECT_TRUE(observations[1].get(0).isUnknown());
	EXPECT_TRUE(observations[1].get(1).isValid());
	EXPECT_EQ(observations[2], global);
	EXPECT_EQ(observations[3], local);
	EXPECT_TRUE(writes[0].get(2).isValid());
	EXPECT_TRUE(writes[1].get(3).isValid());
	EXPECT_EQ(writes[3].size(), 0u);

	Choice().evaluate(local, global, &observations);
	EXPECT_TRUE(observations.states.empty());
}

// W06
TEST(Parallel, ValidToDifferentValidDataRequiresASpacer) {
	Expression x = Expression::varOf(0);
	State current(0, Value::intOf(1));
	Parallel change(x, Expression::intOf(2));
	State writes = change.evaluate(current);
	EXPECT_FALSE(vacuousAssign(current, writes, true));
	EXPECT_TRUE(localAssign(current, writes, true).get(0).isUnstable());
	EXPECT_TRUE(vacuousAssign(current, Parallel(x, Expression::intOf(1)).evaluate(current), true));

	State spacer = localAssign(current, State(0, Value::gnd(Value::INT)), true);
	EXPECT_TRUE(spacer.get(0).isNeutral());
	EXPECT_EQ(localAssign(spacer, writes, true), writes);
}
