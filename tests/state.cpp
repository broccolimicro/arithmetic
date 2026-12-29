#include <algorithm>
#include <gtest/gtest.h>

#include <arithmetic/state.h>

using namespace arithmetic;

TEST(State, DirectSettersRejectMissingAndGroupedDestinations) {
	State state(0, Value::intOf(7));
	Reference group;
	group.members = {Reference(0), Reference(3)};
	for (Reference ref : {Reference(), group}) {
		state.set(ref, Value::intOf(9), true);
		state.setUndef(ref);
		state.setU(ref, true);
		state.setX(ref, true);
		ASSERT_EQ(state.size(), 1u);
		ASSERT_EQ(state[0].type, Value::INT);
		ASSERT_TRUE(state[0].isValid());
		EXPECT_EQ(state[0].ival, 7);
	}
}

TEST(State, OnlyWritesGrowDirectSlots) {
	State state;
	EXPECT_TRUE(state.get(4).isUnknown());
	EXPECT_TRUE(state[4].isUnknown());
	EXPECT_EQ(state.size(), 0u);

	state.set(1, Value::realOf(1.5));
	ASSERT_EQ(state.size(), 2u);
	EXPECT_TRUE(state[0].isUndef());
	state.setU(1);
	EXPECT_EQ(state[1].type, Value::REAL);
	EXPECT_TRUE(state[1].isUnknown());
	state.setX(1);
	EXPECT_EQ(state[1].type, Value::REAL);
	EXPECT_TRUE(state[1].isUnstable());

	state.setUndef(2);
	ASSERT_EQ(state.size(), 3u);
	EXPECT_TRUE(state[2].isUndef());
	state.setU(3);
	ASSERT_EQ(state.size(), 4u);
	EXPECT_TRUE(state[3].isUndef());
	EXPECT_TRUE(state[3].isUnknown());
	state.setX(4);
	ASSERT_EQ(state.size(), 5u);
	EXPECT_TRUE(state[4].isUndef());
	EXPECT_TRUE(state[4].isUnstable());
}

TEST(State, DirectSettersRespectSelectionAndDefine) {
	State state(0, Value::arrOf({Value::intOf(7)}));
	Reference tail(0);
	ASSERT_TRUE(tail.slice.slice(1, 1));
	Value patch = Value::arrOf({Value::intOf(8)});
	state.set(tail, patch);
	EXPECT_EQ(state[0].arr.size(), 1u);
	state.set(tail, patch, true);
	ASSERT_EQ(state[0].arr.size(), 2u);
	EXPECT_EQ(state[0].arr[1].ival, 8);

	Reference element(0);
	ASSERT_TRUE(element.slice.index(1));
	state.setUndef(element);
	EXPECT_TRUE(state[element].isUndef());
	for (bool unknown : {true, false}) {
		Reference next(0);
		size_t end = state[0].arr.size();
		ASSERT_TRUE(next.slice.index(end));
		if (unknown) {
			state.setU(next);
			EXPECT_EQ(state[0].arr.size(), end);
			state.setU(next, true);
		} else {
			state.setX(next);
			EXPECT_EQ(state[0].arr.size(), end);
			state.setX(next, true);
		}
		ASSERT_EQ(state[0].arr.size(), end + 1);
		EXPECT_EQ(state[next].type, Value::ARRAY);
		EXPECT_EQ(state[next].state, unknown ? Value::UNKNOWN : Value::UNSTABLE);
	}
	EXPECT_EQ(state[0].arr[0].ival, 7);
}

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

TEST(State, UnstableLocalWritePreservesUnchangedSlots) {
	State current(0, Value::vdd());
	current.push_back(Value::gnd());
	State writes(0, Value::vdd());
	writes.push_back(Value::vdd());

	EXPECT_FALSE(vacuousAssign(current, current, false));
	EXPECT_TRUE(localAssign(current, current, false) == current);
	EXPECT_FALSE(vacuousAssign(current, writes, false));
	State next = localAssign(current, writes, false);
	EXPECT_TRUE(next.get(0).isValid());
	EXPECT_TRUE(next.get(1).isUnstable());
}

TEST(State, StableDriveRecoversUnstableSlot) {
	for (Value drive : {Value::vdd(), Value::gnd(), Value::intOf(7), Value::gnd(Value::INT)}) {
		State current(0, Value::X(drive.type));
		State writes(0, drive);
		EXPECT_FALSE(vacuousAssign(current, writes, true));
		State next = localAssign(current, writes, true);
		EXPECT_TRUE(next == writes);
		EXPECT_TRUE(vacuousAssign(next, writes, true));
		EXPECT_TRUE(localAssign(current, writes, false).get(0).isUnstable());
	}
}

TEST(State, PartialArrayWriteChecksEachDrivenElement) {
	State current(0, Value::arrOf({7, 8, 9}));
	Value patch = Value::U(Value::ARRAY);
	patch.arr = {7, Value::gnd(Value::INT), Value::undef()};
	State writes(0, patch);
	EXPECT_FALSE(vacuousAssign(current, writes, false));
	State next = localAssign(current, writes, false);
	EXPECT_TRUE(sameData(next.get(0), Value::arrOf({7, Value::X(), 9})));

	EXPECT_FALSE(vacuousAssign(next, writes, true));
	State recovered = localAssign(next, writes, true);
	EXPECT_TRUE(sameData(recovered.get(0), Value::arrOf({7, Value::gnd(Value::INT), 9})));
	EXPECT_TRUE(vacuousAssign(recovered, writes, true));
}

TEST(State, StableRecoveryUpdatesGlobalAndLocalEnds) {
	State global(0, Value::X());
	global.push_back(Value::X());
	global.push_back(Value::X());
	State local = global;
	Region localAction{State(0, Value::vdd())};
	State drive(0, Value::vdd());
	drive.push_back(Value::vdd());
	drive.push_back(Value::vdd());
	Region remoteAction{drive};

	EXPECT_FALSE(vacuousAssign(global, remoteAction, true));
	global = localAssign(global, remoteAction[0], true);
	local = remoteAssign(localAssign(local, localAction[0], true), global, true);
	EXPECT_TRUE(global == drive);
	EXPECT_TRUE(local.get(0).isValid());
	EXPECT_TRUE(local.get(1).isUnknown());
	EXPECT_TRUE(local.get(2).isUnknown());
	EXPECT_TRUE(vacuousAssign(global, remoteAction, true));
}

TEST(State, RemoteInstabilityOverridesOrdinaryUncertainty) {
	for (Value end : {Value::vdd(), Value::gnd(), Value::U(), Value::X()}) {
		remoteAssign(end, Value::X(), true);
		EXPECT_TRUE(end.isUnstable());
	}

	Value end = Value::vdd();
	remoteAssign(end, Value::vdd(), true);
	EXPECT_TRUE(end.isValid());
	remoteAssign(end, Value::gnd(), true);
	EXPECT_TRUE(end.isUnknown());
}

TEST(State, InterferenceReachesAllThreeEndsInOneUpdate) {
	vector<vector<int>> groups{{0, 1, 2}};
	State previous = State(1, Value::gnd()).remote(groups);
	State drive(0, Value::vdd());
	State local(0, Value::U());
	local.push_back(Value::gnd());
	local.push_back(Value::vdd());

	State remote = drive.remote(groups);
	ASSERT_TRUE(areInterfering(remote, previous));
	State global = localAssign(previous, interfere(remote, previous), true);
	local = remoteAssign(localAssign(local, interfere(drive, previous), true), global, true);
	for (int i = 0; i < 3; i++) {
		EXPECT_TRUE(global.get(i).isUnstable()) << i;
		EXPECT_TRUE(local.get(i).isUnstable()) << i;
	}
}

// S05
TEST(State, RemoteBroadcastsIntersectionToEveryEnd) {
	vector<Value> levels = {Value::gnd(), Value::vdd(), Value::U(), Value::X()};
	for (Value a : levels) for (Value b : levels) for (Value c : levels) {
		State input;
		input.values = {a, b, c};
		SCOPED_TRACE(testing::PrintToString(input));
		Value meet = intersect(intersect(a, b), c);
		State expected;
		expected.values = {meet, meet, meet};
		vector<int> group = {0, 1, 2};
		do {
			EXPECT_EQ(input.remote({group}), expected);
		} while (std::next_permutation(group.begin(), group.end()));
	}
}

TEST(State, RemoteCombinesSparsePatchesBeforeBroadcast) {
	State input(1, Value::vdd());
	Reference first(0), second(3);
	first.slice.index(0);
	second.slice.index(1);
	input.svIntersect(first, 7);
	input.svIntersect(second, 8);

	State result = input.remote({{3, 2, 0, 5}, {6, 7}});
	ASSERT_EQ(result.size(), 6u);
	EXPECT_TRUE(result.get(1).isValid());
	EXPECT_TRUE(result.get(4).isUndef());
	for (int uid : {0, 2, 3, 5}) {
		Value patch = result.get(uid);
		EXPECT_TRUE(patch.isUnknown());
		ASSERT_EQ(patch.arr.size(), 2u);
		EXPECT_TRUE(sameData(patch.arr[0], Value::intOf(7)));
		EXPECT_TRUE(sameData(patch.arr[1], Value::intOf(8)));
	}
	EXPECT_EQ(input.size(), 4u);
}

// S06
TEST(State, ConflictingPartialArrayWritesInterfere) {
	Reference element(0);
	element.slice.index(0);
	State first, second;
	first.svIntersect(element, 1);
	second.svIntersect(element, 2);
	EXPECT_FALSE(areInterfering(first, first));
	EXPECT_TRUE(areInterfering(first, second));
	EXPECT_TRUE(areInterfering(second, first));
	EXPECT_TRUE(interfere(first, second).get(element).isUnstable());
	EXPECT_TRUE(interfere(second, first).get(element).isUnstable());
}

TEST(State, PartialWritesOnlyInterfereAtSharedElements) {
	Reference left(0), right(0);
	ASSERT_TRUE(left.slice.slice(1, 3));
	ASSERT_TRUE(right.slice.slice(2, 3));
	State a, b;
	a.svIntersect(left, Value::arrOf({1, 2, 3}));
	b.svIntersect(right, Value::arrOf({2, 3, 4}));
	EXPECT_FALSE(areInterfering(a, b));
	EXPECT_FALSE(areInterfering(b, a));

	State other;
	other.svIntersect(right, Value::arrOf({8, 9, 4}));
	EXPECT_TRUE(areInterfering(a, other));
	Value result = interfere(a, other).get(0);
	ASSERT_TRUE(result.isUnknown());
	ASSERT_EQ(result.arr.size(), 4u);
	EXPECT_TRUE(result.arr[0].isUndef());
	EXPECT_TRUE(sameData(result.arr[1], Value::intOf(1)));
	for (size_t index : {2u, 3u}) {
		EXPECT_EQ(result.arr[index].type, Value::WIRE);
		EXPECT_TRUE(result.arr[index].isUnstable());
	}
}

TEST(State, PartialWriteInterferesWithMatchingMemberOfWholeWrite) {
	Reference member(0);
	ASSERT_TRUE(member.slice.member(0));
	ASSERT_TRUE(member.slice.index(1));
	State whole(0, Value::structOf("Pair", {Value::arrOf({1, 2}), 3}));
	State patch;
	patch.svIntersect(member, 7);

	EXPECT_TRUE(areInterfering(whole, patch));
	EXPECT_TRUE(areInterfering(patch, whole));
	EXPECT_TRUE(interfere(patch, whole).get(member).isUnstable());
	Value result = interfere(whole, patch).get(0);
	ASSERT_EQ(result.type, Value::STRUCT);
	ASSERT_EQ(result.arr.size(), 2u);
	ASSERT_EQ(result.arr[0].arr.size(), 2u);
	EXPECT_TRUE(sameData(result.arr[0].arr[0], Value::intOf(1)));
	EXPECT_EQ(result.arr[0].arr[1].type, Value::WIRE);
	EXPECT_TRUE(result.arr[0].arr[1].isUnstable());
	EXPECT_TRUE(sameData(result.arr[1], Value::intOf(3)));
	EXPECT_TRUE(sameData(whole.get(member), Value::intOf(2)));
}

// S07
TEST(State, SparseEqualityIsTransitiveAndAgreesWithOrdering) {
	State absent, hole, unknown;
	hole.push_back(Value::undef());
	unknown.push_back(Value::U());
	ASSERT_EQ(hole, absent);
	ASSERT_EQ(absent, unknown);
	EXPECT_EQ(hole, unknown);
	EXPECT_FALSE(hole < absent);
	EXPECT_FALSE(absent < hole);
}

// S08
TEST(State, RepeatedUnstableDrivesAreNeverVacuous) {
	for (Value level : {Value::vdd(), Value::gnd(), Value::X()}) {
		SCOPED_TRACE(testing::PrintToString(level));
		State drive(0, level);
		EXPECT_FALSE(vacuousAssign(level, level, false));
		EXPECT_FALSE(vacuousAssign(drive, drive, false));
		EXPECT_FALSE(vacuousAssign(drive, Region{drive}, false));
		EXPECT_FALSE(vacuousAssign(State(), drive, false));
	}
}

TEST(State, VacuityChecksOnlyDrivenLeavesIncludingMissingDestinations) {
	State current(0, Value::arrOf({7}));
	State writes;
	Reference first(0), second(0);
	first.slice.index(0);
	second.slice.index(1);
	writes.svIntersect(first, 7);
	EXPECT_TRUE(vacuousAssign(current, writes, true));
	EXPECT_FALSE(vacuousAssign(current, writes, false));

	writes.svIntersect(second, 8);
	EXPECT_FALSE(vacuousAssign(current, writes, true));
	EXPECT_FALSE(vacuousAssign(State(), writes, false));

	State sparse(3, Value::U());
	EXPECT_TRUE(vacuousAssign(current, sparse, false));
	sparse.set(3, Value::vdd());
	EXPECT_FALSE(vacuousAssign(current, sparse, true));
	EXPECT_FALSE(vacuousAssign(current, sparse, false));
}

// V01
TEST(Value, StringIntersectionIsIdempotent) {
	Value s = Value::stringOf("s");
	EXPECT_TRUE(sameData(intersect(s, s), s));
	EXPECT_TRUE(intersect(s, Value::stringOf("other")).isUnstable());
	EXPECT_TRUE(intersect(s, Value::gnd(Value::STRING)).isUnstable());
}
