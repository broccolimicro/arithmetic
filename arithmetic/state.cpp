#include "state.h"

#include "expression.h"

#include <common/message.h>
#include <sstream>

namespace arithmetic
{

State::State() {
}

State::State(int uid, Value v) {
	set(uid, v);
}

State::~State() {
}

size_t State::size() const {
	return values.size();
}

void State::extendX(int num) {
	values.resize(values.size()+num, Value::X());
}

void State::extendN(int num) {
	values.resize(values.size()+num, false);
}

void State::extendU(int num) {
	values.resize(values.size()+num, Value::U());
}

void State::trunk(int size) {
	values.resize(size);
}

void State::clear() {
	values.clear();
}

void State::push_back(Value v) {
	values.push_back(v);
}

Value State::get(Reference lhs) const {
	if (not lhs.isDirect()) {
		printf("error:%s:%d: variable not defined\n", __FILE__, __LINE__);
		return Value::X();
	} else if (lhs.uid >= values.size()) {
		printf("error:%s:%d: variable not defined 'v%zu'\n", __FILE__, __LINE__, lhs.uid);
		return Value::U();
	}
	return values[lhs.uid].get(lhs.slice);
}

void State::set(Reference lhs, Value rhs, bool define) {
	if (not lhs.isDirect()) {
		printf("error:%s:%d: variable not defined\n", __FILE__, __LINE__);
		return;
	}
	if (lhs.uid >= values.size()) {
		values.resize(lhs.uid+1);
	}
	values[lhs.uid].set(lhs.slice, rhs, define);
}

void State::setUndef(Reference lhs) {
	if (not lhs.isDirect()) {
		printf("error:%s:%d: variable not defined\n", __FILE__, __LINE__);
		return;
	}
	if (lhs.uid >= values.size()) {
		values.resize(lhs.uid+1);
	}
	Value rhs = Value::undef();
	values[lhs.uid].set(lhs.slice, rhs, false);
}

void State::setU(Reference lhs, bool define) {
	if (not lhs.isDirect()) {
		printf("error:%s:%d: variable not defined\n", __FILE__, __LINE__);
		return;
	}
	if (lhs.uid >= values.size()) {
		values.resize(lhs.uid+1);
	}
	Value rhs = Value::U(values[lhs.uid].type);
	values[lhs.uid].set(lhs.slice, rhs, define);
}

void State::setX(Reference lhs, bool define) {
	if (not lhs.isDirect()) {
		printf("error:%s:%d: variable not defined\n", __FILE__, __LINE__);
		return;
	}
	if (lhs.uid >= values.size()) {
		values.resize(lhs.uid+1);
	}
	Value rhs = Value::X(values[lhs.uid].type);
	values[lhs.uid].set(lhs.slice, rhs, define);
}

// The checker compares signatures. Here the evaluated addresses and payload
// shape must agree before even the first leaf reaches the pending state.
static bool canUnpack(const Reference &lhs, const Value &rhs) {
	if (lhs.isUndef() or rhs.isUndef()) return false;
	if (lhs.isDirect()) {
		return not lhs.slice.isSlice() or (rhs.type == Value::ARRAY and rhs.arr.size() == lhs.slice.length);
	}
	if (rhs.type != Value::STRUCT or not rhs.sval.empty() or rhs.arr.size() != lhs.members.size()) {
		return false;
	}
	for (size_t i = 0; i < lhs.members.size(); ++i) {
		if (not canUnpack(lhs.members[i], rhs.arr[i])) return false;
	}
	return true;
}

void State::svIntersect(Reference lhs, Value rhs) {
	if (not lhs.isDirect() and not canUnpack(lhs, rhs)) {
		error("", "cannot unpack assignment into the evaluated destinations", __FILE__, __LINE__);
		return;
	}
	accumulate(lhs, rhs);
}

void State::accumulate(const Reference &lhs, const Value &rhs) {
	if (not lhs.isDirect()) {
		for (size_t i = 0; i < lhs.members.size(); ++i) {
			accumulate(lhs.members[i], rhs.arr[i]);
		}
		return;
	}
	if (lhs.uid >= values.size()) {
		values.resize(lhs.uid+1);
	}
	Value &slot = values[lhs.uid];
	if (lhs.slice.isSlice() and rhs.type == Value::ARRAY and rhs.arr.size() == lhs.slice.length) {
		// A prior write may end inside this slice. Intersect a sparse patch
		// with the containing array so the overlapping prefix survives.
		Slice parent = lhs.slice;
		parent.start = 0;
		parent.length = std::numeric_limits<size_t>::max();
		Value patch = Value::U(Value::ARRAY);
		patch.arr.resize(lhs.slice.start);
		patch.arr.insert(patch.arr.end(), rhs.arr.begin(), rhs.arr.end());
		slot.set(parent, intersect(slot.get(parent), patch), true);
		return;
	}
	slot.set(lhs.slice, intersect(slot.get(lhs.slice), rhs), true);
}

bool State::isSubsetOf(const State &s) const {
	int m0 = (int)min(values.size(), s.values.size());
	for (int i = 0; i < m0; i++) {
		if (!values[i].isSubsetOf(s.values[i])) {
			return false;
		}
	}
	for (int i = m0; i < (int)s.values.size(); i++) {
		if (not s.values[i].isUndef() and not s.values[i].isUnknown()) {
			return false;
		}
	}
	return true;
}

State &State::operator&=(State s) {
	values.reserve(max(values.size(), s.values.size()));
	
	int m0 = (int)min(values.size(), s.values.size());
	for (int i = 0; i < m0; i++) {
		values[i] = intersect(values[i], s.values[i]);
	}
	for (int i = m0; i < (int)s.values.size(); i++) {
		values.push_back(s.values[i]);
	}

	return *this;
}

State &State::operator|=(State s) {
	if (s.values.size() < values.size()) {
		values.resize(s.values.size());
	}	
	for (int i = 0; i < (int)values.size(); i++) {
		values[i] = unionOf(values[i], s.values[i]);
	}
	return *this;
}

State &State::operator=(State s) {
	values = s.values;
	return *this;
}

Value State::operator[](Reference lhs) const {
	return get(lhs);
}

State State::remote(vector<vector<int> > groups)
{
	State result = *this;
	for (int i = 0; i < (int)result.values.size(); i++) {
		Value v = result.values[i];
		if (v.isUnstable()) {
			continue;
		}

		for (auto j = groups.begin(); j != groups.end(); j++) {
			if (find(j->begin(), j->end(), i) == j->end()) {
				continue;
			}

			for (auto k = j->begin(); k != j->end(); k++) {
				if (*k != i) {
					result.svIntersect(*k, v);
				}
			}
		}
	}

	return result;
}

bool State::isTautology() const {
	for (auto v = values.begin(); v != values.end(); v++) {
		if (not v->isUndef() and not v->isUnknown()) {
			return false;
		}
	}
	return true;
}

State State::mask() const {
	State result;
	result.values.reserve(values.size());
	for (auto v = values.begin(); v != values.end(); v++) {
		if (v->isUnstable()) {
			result.values.push_back(Value::X());
		} else {
			result.values.push_back(Value::U());
		}
	}
	return result;
}

State State::mask(const State &m) const {
	State result;
	result.values.reserve(values.size());
	int m0 = min(values.size(), m.values.size());
	for (int i = 0; i < m0; i++) {
		if (m.values[i].isUnstable()) {
			result.values.push_back(Value::U());
		} else {
			result.values.push_back(values[i]);
		}
	}
	result.values.insert(result.values.end(), values.begin()+m0, values.end());
	return result;
}

State State::combineMask(const State &m) const {
	State result;
	int m0 = min(values.size(), m.values.size());
	result.values.reserve(m0);
	for (int i = 0; i < m0; i++) {
		result.values.push_back(
			m.values[i].isUnstable() or
			values[i].isUnstable() ? 
				Value::U() : Value::X());
	}
	return result;
}

void State::apply(vector<int> uidMap) {
	if (uidMap.empty()) {
		return;
	}

	State result;
	for (int i = 0; i < (int)values.size() and i < (int)uidMap.size(); i++) {
		if (uidMap[i] >= 0) {
			if (uidMap[i] >= (int)result.values.size()) {
				result.values.resize(uidMap[i]+1, Value());
			}
			result.values[uidMap[i]] = values[i];
		}
	}
	values = result.values;
}

ostream &operator<<(ostream &os, const State &s) {
	os << "{";
	for (int i = 0; i < (int)s.values.size(); i++) {
		if (i != 0) {
			os << " ";
		}
		os << s.values[i];
	}
	os << "}";
	return os;
}

bool operator==(State s0, State s1) {
	int m0 = (int)min(s0.values.size(), s1.values.size());
	for (int i = 0; i < m0; i++) {
		if (not sameData(s0.values[i], s1.values[i])) {
			return false;
		}
	}
	for (int i = m0; i < (int)s0.values.size(); i++) {
		if (not s0.values[i].isUndef() and not s0.values[i].isUnknown()) {
			return false;
		}
	}
	for (int i = m0; i < (int)s1.values.size(); i++) {
		if (not s1.values[i].isUndef() and not s1.values[i].isUnknown()) {
			return false;
		}
	}
	return true;
}

bool operator!=(State s0, State s1) {
	int m0 = (int)min(s0.values.size(), s1.values.size());
	for (int i = 0; i < m0; i++) {
		if (not sameData(s0.values[i], s1.values[i])) {
			return true;
		}
	}
	for (int i = m0; i < (int)s0.values.size(); i++) {
		if (not s0.values[i].isUndef() and not s0.values[i].isUnknown()) {
			return true;
		}
	}
	for (int i = m0; i < (int)s1.values.size(); i++) {
		if (not s1.values[i].isUndef() and not s1.values[i].isUnknown()) {
			return true;
		}
	}
	return false;
}

bool operator<(State s0, State s1) {
	size_t m0 = max(s0.values.size(), s1.values.size());
	for (size_t i = 0; i < m0; i++) {
		int ord = orderData(i < s0.values.size() ? s0.values[i] : Value::U(),
		                i < s1.values.size() ? s1.values[i] : Value::U());
		if (ord != 0) {
			return ord < 0;
		}
	}
	return false;
}

bool operator>(State s0, State s1) {
	size_t m0 = max(s0.values.size(), s1.values.size());
	for (size_t i = 0; i < m0; i++) {
		int ord = orderData(i < s0.values.size() ? s0.values[i] : Value::U(),
		                i < s1.values.size() ? s1.values[i] : Value::U());
		if (ord != 0) {
			return ord > 0;
		}
	}
	return false;
}

bool operator<=(State s0, State s1) {
	size_t m0 = max(s0.values.size(), s1.values.size());
	for (size_t i = 0; i < m0; i++) {
		int ord = orderData(i < s0.values.size() ? s0.values[i] : Value::U(),
		                i < s1.values.size() ? s1.values[i] : Value::U());
		if (ord != 0) {
			return ord < 0;
		}
	}
	return true;
}

bool operator>=(State s0, State s1) {
	size_t m0 = max(s0.values.size(), s1.values.size());
	for (size_t i = 0; i < m0; i++) {
		int ord = orderData(i < s0.values.size() ? s0.values[i] : Value::U(),
		                i < s1.values.size() ? s1.values[i] : Value::U());
		if (ord != 0) {
			return ord > 0;
		}
	}
	return true;
}

State operator&(State s0, State s1) {
	State result;
	result.values.reserve(max(s0.values.size(), s1.values.size()));
	
	int m0 = (int)min(s0.values.size(), s1.values.size());
	for (int i = 0; i < m0; i++) {
		result.values.push_back(intersect(s0.values[i], s1.values[i]));
	}
	for (int i = m0; i < (int)s0.values.size(); i++) {
		result.values.push_back(s0.values[i]);
	}
	for (int i = m0; i < (int)s1.values.size(); i++) {
		result.values.push_back(s1.values[i]);
	}

	return result;
}

State operator|(State s0, State s1) {
	int m0 = (int)min(s0.values.size(), s1.values.size());
	
	State result;
	result.values.reserve(m0);
	for (int i = 0; i < m0; i++) {
		result.values.push_back(unionOf(s0.values[i], s1.values[i]));
	}
	return result;
}

State localAssign(State s0, State s1, bool stable) {
	if (s0.values.size() < s1.values.size()) {
		s0.values.resize(s1.values.size(), Value::U());
	}

	for (int i = 0; i < (int)s0.values.size() and i < (int)s1.values.size(); i++) {
		localAssign(s0.values[i], s1.values[i], stable);
	}
	return s0;
}

State remoteAssign(State s0, State s1, bool stable)
{
	if (s0.values.size() < s1.values.size()) {
		s0.values.resize(s1.values.size(), Value::U());
	}

	for (int i = 0; i < (int)s0.values.size() and i < (int)s1.values.size(); i++) {
		remoteAssign(s0.values[i], s1.values[i], stable);
	}
	return s0;
}

bool vacuousAssign(const State &s0, const State &s1, bool stable) {
	for (int i = 0; i < (int)s0.values.size() and i < (int)s1.values.size(); i++) {
		if (not vacuousAssign(s0.values[i], s1.values[i], stable)) {
			return false;
		}
	}
	return true;
}

bool areInterfering(const State &s0, const State &s1) {
	int m0 = min(s0.values.size(), s1.values.size());
	for (int i = 0; i < m0; i++) {
		if (not s0.values[i].isUndef() and not s1.values[i].isUndef()
			and not s0.values[i].isUnknown() and not s1.values[i].isUnknown()
			and not sameData(s0.values[i], s1.values[i])) {
			return true;
		}
	}
	return false;
}

State interfere(State s0, const State &s1) {
	int m0 = min(s0.values.size(), s1.values.size());
	for (int i = 0; i < m0; i++) {
		if (not s0.values[i].isUndef() and not s1.values[i].isUndef()
			and not s0.values[i].isUnknown() and not s1.values[i].isUnknown()
			and not sameData(s0.values[i], s1.values[i])) {
			s0.values[i] = Value::X();
		}
	}
	return s0;
}

Region::Region() {
}

Region::Region(std::initializer_list<State> states) : states(states) {
}

Region::~Region() {
}

Region Region::remote(vector<vector<int> > groups) {
	Region result;
	for (auto s = states.begin(); s != states.end(); s++) {
		result.states.push_back(s->remote(groups));
	}
	return result;
}

bool Region::isTautology() const {
	for (auto s = states.begin(); s != states.end(); s++) {
		if (s->isTautology()) {
			return true;
		}
	}
	return false;
}

State &Region::operator[](int idx) {
	return states[idx];
}

State Region::operator[](int idx) const {
	return states[idx];
}

void Region::apply(vector<int> uidMap) {
	if (uidMap.empty()) {
		return;
	}

	for (int i = 0; i < (int)states.size(); i++) {
		states[i].apply(uidMap);
	}
}

Region localAssign(State s0, Region s1, bool stable) {
	Region result;
	for (auto i = s1.states.begin(); i != s1.states.end(); i++) {
		result.states.push_back(localAssign(s0, *i, stable));
	}
	return result;
}

bool vacuousAssign(const State &s0, const Region &r1, bool stable) {
	for (auto s1 = r1.states.begin(); s1 != r1.states.end(); s1++) {
		if (vacuousAssign(s0, *s1, stable)) {
			return true;
		}
	}
	return false;
}

ostream &operator<<(ostream &os, const Region &r) {
	os << "[";
	for (int i = 0; i < (int)r.states.size(); i++) {
		if (i != 0) {
			os << " ";
		}
		os << r.states[i];
	}
	os << "]";
	return os;
}

}
