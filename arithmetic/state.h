#pragma once

#include <common/standard.h>

#include "value.h"

namespace arithmetic
{

// States operate outside of the delay-insensitive value space.
// They're used by the simulator to track the value of each variable.
struct State
{
	State();
	State(int uid, Value v);
	~State();

	// Value of the variable in the same position at chp::graph.vars
	vector<Value> values;

	size_t size() const;
	void extendX(int num);
	void extendN(int num);
	void extendU(int num);
	void trunk(int size);
	void clear();
	void push_back(Value v);

	Value get(Reference lhs) const;
	void set(Reference lhs, Value rhs, bool define=false);
	void setUndef(Reference lhs);  //TODO(steven.kneiser): verify
	void setU(Reference lhs, bool define=false);  //TODO: name more explicitly?
	void setX(Reference lhs, bool define=false);
	void svIntersect(Reference lhs, Value rhs);

	bool isSubsetOf(const State &s) const;

	State &operator&=(State s);
	State &operator|=(State s);
	State &operator=(State s);

	Value operator[](Reference lhs) const;

	State remote(vector<vector<int> > groups);

	bool isTautology() const;

	State mask() const;
	State mask(const State &m) const;
	State combineMask(const State &m) const;

	void apply(vector<int> uidMap);

private:
	Value *writableSlot(const Reference &lhs);
	void accumulate(const Reference &lhs, const Value &rhs);
};

ostream &operator<<(ostream &os, const State &s);

bool operator==(State s0, State s1);
bool operator!=(State s0, State s1);
bool operator<(State s0, State s1);
bool operator>(State s0, State s1);
bool operator<=(State s0, State s1);
bool operator>=(State s0, State s1);

// Set operators intersect and union
State operator&(State s0, State s1);
State operator|(State s0, State s1);

State localAssign(State s0, State s1, bool stable);
State remoteAssign(State s0, State s1, bool stable);
bool vacuousAssign(const State &encoding, const State &assignment, bool stable);

bool areInterfering(const State &s0, const State &s1);
State interfere(State s0, const State &s1);

struct Region {
	Region();
	Region(std::initializer_list<State> states);
	~Region();

	vector<State> states;

	Region remote(vector<vector<int> > groups);
	
	bool isTautology() const;

	State &operator[](int idx);
	State operator[](int idx) const;

	void apply(vector<int> uidMap);
};

ostream &operator<<(ostream &os, const Region &r);

Region localAssign(State s0, Region s1, bool stable);
bool vacuousAssign(const State &encoding, const Region &assignment, bool stable);

}
