#pragma once

#include <common/standard.h>
#include <common/interface.h>
#include <common/net.h>

#include "signature.h"

namespace arithmetic
{

struct Slice {
	Slice();
	~Slice();

	vector<size_t> idx;
	vector<bool> memb;
	size_t start;
	size_t length; // SIZE_MAX means no slice. Zero selects an empty range.

	bool isSlice() const;

	bool index(size_t index);
	bool member(size_t index);
	bool slice(size_t start, size_t length);

	std::string to_string() const;
};

ostream &operator<<(ostream &os, Slice slice);

struct Value;

struct Reference {
	Reference(size_t uid=std::numeric_limits<size_t>::max());
	~Reference();

	size_t uid;
	Slice slice;
	vector<Reference> members;

	bool isDirect() const;
	bool isUndef() const;
	bool isWritable() const;
	bool canUnpack(const Value &rhs) const;

	std::string to_string(ucs::ConstNetlist nets=ucs::ConstNetlist()) const;
};

ostream &operator<<(ostream &os, Reference ref);

// This structure represents a delay insensitive encoded integer
// value with a single neutral state. This is purposefully limited
// for now to keep the CHP language and simulator simple to
// implement.
struct Value {
	enum ValType : int32_t {
		UNDEF = -1,
		WIRE = 0,
		STRING = 1,
		BOOL = 2,
		// INT and REAL are both considered "VALID"
		INT = 3,
		REAL = 4,
		// ARRAY and STRUCT have separate validities for each value
		ARRAY = 5,
		// By default, all operators on STRUCTs behave like operators on ARRAYs
		// arr stores all of the members
		// sval stores the name of the structure type for lookup
		STRUCT = 6,
		// Used for member dereferences
		LABEL  = 7,
		// Before types and terms have been resolved, they are stored in the
		// expression with a string. Once they are resolved, they are assigned an index.
		TYPE   = 8,
		TERM   = 9,
	};

	enum StateType : int8_t {
		// At least one signal in this value is unstable or the encoding is in an
		// illegal state.
		UNSTABLE = 0,
		// neutral state in a delay insensitive encoding.
		NEUTRAL  = 1,
		// dataless valid (vdd)
		VALID    = 2,
		// The value is not currently known. Also used for arrays and structures for implicitly/partially defined arrays or structures
		UNKNOWN  = 3
	};

	Value();
	Value(bool bval);
	Value(int64_t ival);
	Value(int ival);
	Value(double rval);
	Value(string sval);
	~Value();

	ValType type;

	// used for WIRE, BOOL, INT, REAL
	StateType state;

	union {
		// used for BOOL
		bool bval;
		// used for INT
		int64_t ival;
		// used for REAL
		double rval;
		// LABEL only. Negative until resolved against the receiver's layout.
		int memberIndex;
	};
	// Compile-time identity or constant binding. Runtime data may carry stale metadata.
	Signature signature{Signature::UNKNOWN};
	// used for STRING, LABEL, STRUCT, TYPE, TERM
	string sval;

	// used for ARRAY, STRUCT
	vector<Value> arr;

	bool isUndef() const;
	bool isValid() const;
	bool isUnresolvedIdentity() const;
	// Recursive duplicate check also excludes anonymous structures.
	bool hasUnresolvedIdentity() const;
	bool isConcreteParameter() const;
	bool containsTerm() const;
	bool isNeutral() const;
	bool isUnstable() const;
	bool isUnknown() const;
	bool isTrue() const;
	const char *ctypeName() const;
	string typeName() const;

	static Value undef();
	static Value X(ValType type=WIRE);
	static Value U(ValType type=WIRE);
	static Value gnd(ValType type=WIRE);
	static Value vdd();
	static Value stringOf(string sval);
	static Value boolOf(bool valid);
	static Value intOf(int64_t ival);
	static Value realOf(double rval);
	static Value arrOf(vector<Value> arr);
	static Value structOf(std::string name, vector<Value> arr, int id=-1);
	static Value labelOf(std::string tag, int index=-1);
	static Value typeOf(std::string name, Signature signature);
	static Value typeOf(std::string name, int id=-1, vector<int> bounds={});
	static Value overload(int id);
	static Value termOf(std::string name, int id=-1, vector<int> bounds={});

	bool isSubsetOf(Value v) const;

	operator bool() const;

	//Type typeOf() const;

	void set(Slice slice, Value v, bool define=false);
	Value get(Slice slice) const;

	std::string to_string(bool debug=false) const;

private:
	static Value signal(ValType type, StateType state);
};

struct ValRef {
	ValRef(Value val=Value(), Reference ref=Reference());
	~ValRef();

	Value val;
	Reference ref;

	std::string to_string(ucs::ConstNetlist nets=ucs::ConstNetlist()) const;
};

ostream &operator<<(ostream &os, ValRef lval);

// The selected ID identifies the implementation. Member receivers are argument zero.
_INTERFACE_ARG(Caller,
	(ValRef, evaluateCall, (int termId, vector<ValRef> args), (termId, args)));

_INTERFACE_ARG(CallerConstExpr,
	(Value, evaluateCallConstExpr, (int termId, vector<Value> args), (termId, args)));

bool areSame(Value v0, Value v1);
int order(Value v0, Value v1);
// Simulation compares payloads and signal states independently of compiler metadata.
bool sameData(const Value &v0, const Value &v1);
int orderData(const Value &v0, const Value &v1);

ostream &operator<<(ostream &os, Value v);

Value isTrue(Value v); // return a wire which is "valid" when the value is "true" and "neutral" otherwise
Value isValid(Value v);

// wire NOT using neutral as false and any valid value as true
Value operator~(Value v);
// boolean NOT
Value operator!(Value v);
Value operator-(Value v);
Value inv(Value v);
// boolean AND, OR, and XOR
Value operator||(Value v0, Value v1);
Value operator&&(Value v0, Value v1);
Value operator^(Value v0, Value v1);
Value operator<<(Value v0, Value v1);
Value operator>>(Value v0, Value v1);
Value operator+(Value v0, Value v1);
Value operator-(Value v0, Value v1);
Value operator*(Value v0, Value v1);
Value divide(Value v0, Value v1, const Signature &result);
Value operator/(Value v0, Value v1);
Value operator%(Value v0, Value v1);

// boolean equality operators return neutral as false and a 0-bit
// valid (representing the Value 0) as true.
Value operator==(Value v0, Value v1);
Value operator!=(Value v0, Value v1);
Value operator<(Value v0, Value v1);
Value operator>(Value v0, Value v1);
Value operator<=(Value v0, Value v1);
Value operator>=(Value v0, Value v1);

// wire AND and OR using neutral as false and any valid value as true.
Value operator&(Value v0, Value v1);
Value operator|(Value v0, Value v1);

// typecast operators
Value stringOf(Value v);
Value digit(Value data, Value position);
Value sync(Value data, Value dependency);
Value wireOf(Value v); // compute validity
Value boolOf(Value v); // compute truthiness
Value realOf(Value v);
Value intOf(Value v);

Value cast(string type, Value v);
Value cast(Value::ValType type, Value v);

Value index(Value v, Value i);
ValRef index(ValRef v, Value i);
Value index(Value v, Value start, Value length);
ValRef index(ValRef v, Value start, Value length);

Value member(Value v0, Value v1);
ValRef member(ValRef v0, Value v1);

// set operators of the lattice documented in Value::isSubsetOf()
Value intersect(Value v0, Value v1);
Value unionOf(Value v0, Value v1);

void localAssign(Value &s0, Value s1, bool stable);
void remoteAssign(Value &s0, Value s1, bool stable);
bool vacuousAssign(Value v0, Value v1, bool stable);

}
