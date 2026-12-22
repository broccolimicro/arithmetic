#include "value.h"

#include "expression.h"
#include "numeric.h"

#include <common/message.h>
#include <algorithm>
#include <cmath>
#include <functional>
#include <sstream>

namespace arithmetic
{

uint64_t lowBitMask(size_t width) {
	return width == std::numeric_limits<uint64_t>::digits ? std::numeric_limits<uint64_t>::max() : (uint64_t(1) << width) - 1;
}

Slice::Slice() {
	this->start = 0;
	this->length = std::numeric_limits<size_t>::max();
}

Slice::~Slice() {
}

bool Slice::isSlice() const {
	return length != std::numeric_limits<size_t>::max();
}

bool Slice::index(size_t index) {
	if (index >= length) {
		printf("error: index %zu out of bounds for array of size %zu\n", index, length);
		return false;
	}
	idx.push_back(start + index);
	memb.push_back(false);
	start = 0;
	length = std::numeric_limits<size_t>::max();
	return true;
}

bool Slice::member(size_t index) {
	if (isSlice()) {
		printf("error: member operator not defined for arrays\n");
		return false;
	}
	idx.push_back(index);
	memb.push_back(true);
	return true;
}

bool Slice::slice(size_t start, size_t length) {
	if (length == std::numeric_limits<size_t>::max() or start > this->length or length > this->length - start) {
		printf("error: slice [%zu:%zu] out of bounds for array of size %zu\n", start, length, this->length);
		return false;
	}
	this->start += start;
	this->length = length;
	return true;
}

std::string Slice::to_string() const {
	std::string result;
	for (size_t i = 0; i < idx.size(); i++) {
		if (memb[i]) {
			result += ".m" + ::to_string(idx[i]);
		} else {
			result += "[" + ::to_string(idx[i]) + "]";
		}
	}
	if (isSlice()) {
		result += "[" + ::to_string(start) + ":" + ::to_string(length) + "]";
	}
	return result;
}

ostream &operator<<(ostream &os, Slice slice) {
	os << slice.to_string();
	return os;
}

Reference::Reference(size_t uid) {
	this->uid = uid;
}

Reference::~Reference() {
}

bool Reference::isDirect() const {
	return uid != std::numeric_limits<size_t>::max();
}

bool Reference::isUndef() const {
	return not isDirect() and members.empty();
}

bool Reference::isWritable() const {
	return isDirect() or (not members.empty() and all_of(members.begin(), members.end(),
		[](const Reference &member) { return member.isWritable(); }));
}

// The checker compares signatures. Here the evaluated addresses and payload
// shape must agree before even the first leaf reaches the pending state.
bool Reference::canUnpack(const Value &rhs) const {
	if (isUndef() or rhs.isUndef()) return false;
	if (isDirect()) {
		return not slice.isSlice() or (rhs.type == Value::ARRAY and rhs.arr.size() == slice.length);
	}
	if (rhs.type != Value::STRUCT or not rhs.sval.empty() or rhs.arr.size() != members.size()) {
		return false;
	}
	for (size_t i = 0; i < members.size(); ++i) {
		if (not members[i].canUnpack(rhs.arr[i])) return false;
	}
	return true;
}

std::string Reference::to_string(ucs::ConstNetlist nets) const {
	if (not members.empty()) {
		string result = "{";
		for (size_t i = 0; i < members.size(); ++i) {
			if (i != 0) result += ", ";
			result += members[i].to_string(nets);
		}
		return result + "}";
	}
	if (isUndef()) {
		return "undef";
	} else if (nets.empty()) {
		return "v" + ::to_string(uid) + slice.to_string();
	}
	return nets.netAt(uid) + slice.to_string();
}

ostream &operator<<(ostream &os, Reference ref) {
	os << ref.to_string();
	return os;
}

Value::Value() {
	type = ValType::UNDEF;
	state = StateType::UNSTABLE;
}

Value::Value(bool bval) {
	this->type = ValType::BOOL;
	this->state = StateType::VALID;
	this->bval = bval;
}

Value::Value(int64_t ival) {
	this->type = ValType::INT;
	this->state = StateType::VALID;
	this->ival = ival;
}

Value::Value(int ival) {
	this->type = ValType::INT;
	this->state = StateType::VALID;
	this->ival = (int64_t)ival;
}

Value::Value(double rval) {
	this->type = ValType::REAL;
	this->state = StateType::VALID;
	this->rval = rval;
}

Value::Value(string sval) {
	this->type = ValType::STRING;
	this->state = StateType::VALID;
	this->sval = sval;
}

Value::~Value() {
}

bool Value::isUndef() const {
	return type == ValType::UNDEF;
}

bool Value::isValid() const {
	return state == StateType::VALID
		and type != ValType::LABEL
		and type != ValType::TYPE
		and type != ValType::TERM;
}

bool Value::isNeutral() const {
	return state == StateType::NEUTRAL
		and type != ValType::LABEL
		and type != ValType::TYPE
		and type != ValType::TERM;

}

bool Value::isUnstable() const {
	return state == StateType::UNSTABLE
		and type != ValType::LABEL
		and type != ValType::TYPE
		and type != ValType::TERM;
}

bool Value::isUnknown() const {
	return state == StateType::UNKNOWN
		and type != ValType::LABEL
		and type != ValType::TYPE
		and type != ValType::TERM;
}

bool Value::isTrue() const {
	if (type == WIRE) {
		return isValid();
	} else if (type == ValType::LABEL
		or type == ValType::TYPE
		or type == ValType::TERM) {
		error("", "true() operator not supported for typenames", __FILE__, __LINE__);
		return false;
	}
	Value v = arithmetic::boolOf(*this);
	return v.isValid() and v.bval;
}

const char *Value::ctypeName() const {
	if (type == ValType::UNDEF) {
		return "undef";
	} else if (type == ValType::WIRE) {
		return "wire";
	} else if (type == ValType::STRING) {
		return "string";
	} else if (type == ValType::BOOL) {
		return "bool";
	} else if (type == ValType::INT) {
		return "int";
	} else if (type == ValType::REAL) {
		return "real";
	} else if (type == ValType::ARRAY) {
		return "array";
	} else if (type == ValType::STRUCT) {
		return "struct";
	} else if (type == ValType::TYPE) {
		return "type";
	} else if (type == ValType::TERM) {
		return "term";
	}
	return "??";
}

string Value::typeName() const {
	return string(ctypeName());
}

Value Value::undef() {
	return Value();
}

Value Value::X(Value::ValType type) {
	Value v;
	v.state = StateType::UNSTABLE;
	v.type = type;
	if (type == BOOL) {
		v.bval = false;
	} else if (type == INT) {
		v.ival = 0;
	} else if (type == REAL) {
		v.rval = 0.0;
	}
	return v;
}

Value Value::U(Value::ValType type) {
	Value v;
	v.state = StateType::UNKNOWN;
	v.type = type;
	if (type == BOOL) {
		v.bval = false;
	} else if (type == INT) {
		v.ival = 0;
	} else if (type == REAL) {
		v.rval = 0.0;
	}
	return v;
}

Value Value::gnd(Value::ValType type) {
	Value v;
	v.state = StateType::NEUTRAL;
	v.type = type;
	if (type == BOOL) {
		v.bval = false;
	} else if (type == INT) {
		v.ival = 0;
	} else if (type == REAL) {
		v.rval = 0.0;
	}
	return v;
}

Value Value::vdd() {
	Value v;
	v.state = StateType::VALID;
	v.type = ValType::WIRE;
	return v;
}

Value Value::stringOf(string sval) {
	Value v;
	v.state = StateType::VALID;
	v.type = ValType::STRING;
	v.sval = sval;
	return v;
}

Value Value::boolOf(bool bval) {
	Value v;
	v.state = StateType::VALID;
	v.type = ValType::BOOL;
	v.bval = bval;
	return v;
}

Value Value::intOf(int64_t ival) {
	Value v;
	v.state = StateType::VALID;
	v.type = ValType::INT;
	v.ival = ival;
	return v;
}

Value Value::realOf(double rval) {
	Value v;
	v.state = StateType::VALID;
	v.type = ValType::REAL;
	v.rval = rval;
	return v;
}

Value Value::arrOf(vector<Value> arr) {
	Value v;
	v.state = StateType::VALID;
	v.type = ValType::ARRAY;
	v.arr = arr;
	return v;
}

Value Value::structOf(std::string type, vector<Value> arr, int id) {
	Value v;
	v.state = StateType::VALID;
	v.type = ValType::STRUCT;
	v.sval = type;
	v.signature = Signature(Signature::TYPE, id);
	v.arr = arr;
	return v;
}

Value Value::labelOf(std::string tag, int index) {
	Value v;
	v.state = StateType::UNKNOWN;
	v.type = ValType::LABEL;
	v.sval = tag;
	v.memberIndex = index;
	return v;
}

Value Value::typeOf(std::string name, int id, vector<int> bounds) {
	return typeOf(name, Signature(Signature::TYPE, id, std::move(bounds)));
}

Value Value::typeOf(std::string name, Signature signature) {
	Value v;
	v.state = StateType::UNKNOWN;
	v.type = ValType::TYPE;
	v.signature = signature;
	v.sval = name;
	return v;
}

Value Value::overload(int id) {
	Value v;
	v.state = StateType::UNKNOWN;
	v.type = ValType::TERM;
	v.signature = Signature(Signature::OVERLOAD, id);
	return v;
}

Value Value::termOf(std::string name, int id, vector<int> bounds) {
	Value v;
	v.state = StateType::UNKNOWN;
	v.type = ValType::TERM;
	v.signature = Signature(Signature::TERM, id, std::move(bounds));
	v.sval = name;
	return v;
}

// Unstable is a subset of neutral and valid which are
// both subsets of unknown. 
//
//      unstable   .
//      /     \    .
//     v       v   .
//  neutral  valid .
//      \     /    .
//       v   v     .
//      unknown    .
bool Value::isSubsetOf(Value v) const {
	if (isUnstable() or v.isUnknown() or (isNeutral() and v.isNeutral())
		or (isValid() and type != ARRAY and type != STRUCT and sameData(*this, v))) {
		return true;
	}

	if (((type == ARRAY and v.type == ARRAY)
			or (type == STRUCT and v.type == STRUCT))
		and arr.size() == v.arr.size()) {
		for (int i = 0; i < (int)arr.size(); i++) {
			if (not arr[i].isSubsetOf(v.arr[i])) {
				return false;
			}
		}
		return true;
	}

	return false;
}

void Value::set(Slice slice, Value v, bool define) {
	//cout << "Value::set(): " << slice << " " << v << " " << define << endl;
	Value *dst = this;
	int i = 0;
	for (; i < (int)slice.idx.size() and dst->type != Value::INT; i++) {
		if (define and dst->isUndef()) {
			*dst = Value::U(slice.memb[i] ? Value::STRUCT : Value::ARRAY);
		}

		if (slice.memb[i] and dst->type != Value::STRUCT) {
			printf("internal:%s:%d: member operator expected struct type\n", __FILE__, __LINE__);
			return;
		} else if (not slice.memb[i] and dst->type != Value::ARRAY) {
			printf("internal:%s:%d: index operator expected array or int type\n", __FILE__, __LINE__);
			return;
		} else if (slice.idx[i] >= dst->arr.size()) {
			if (define) {
				dst->arr.resize(slice.idx[i]+1);
				dst = &dst->arr[slice.idx[i]];
			} else {
				printf("error: index %zu out of bounds for array of size %zu\n", slice.idx[i], dst->arr.size());
				return;
			}
		} else {
			dst = &dst->arr[slice.idx[i]];
		}
	}

	Slice accum;
	for (; i < (int)slice.idx.size() and dst->type == Value::INT; i++) {
		if (slice.memb[i] or slice.idx[i] >= std::numeric_limits<uint64_t>::digits or not accum.slice(slice.idx[i], 1)) {
			return;
		}
	}

	if (slice.isSlice() and not accum.slice(slice.start, slice.length)) {
		return;
	}

	if (accum.isSlice()) {
		if (define and dst->isUndef()) {
			dst->type = v.type;
		}

		if (dst->type == Value::ARRAY) {
			if (v.type != Value::ARRAY or v.arr.size() != slice.length) {
				printf("error: array slice assignment requires an array of matching length\n");
				return;
			}
			if (slice.start + slice.length > dst->arr.size()) {
				if (define) {
					dst->arr.resize(slice.start + slice.length);
				} else {
					printf("error: slice [%zu:%zu] out of bounds for array of size %zu\n", slice.start, slice.length, dst->arr.size());
					return;
				}
			}
			for (size_t j = 0; j < slice.length; j++) {
				dst->arr[slice.start + j] = v.arr[j];
			}
		} else if (dst->type == Value::INT) {
			if (v.type != Value::INT) {
				printf("error: cannot assign a non-integer value to an integer bitslice\n");
				return;
			}
			if (accum.start + accum.length > std::numeric_limits<uint64_t>::digits) {
				printf("error: integer bitslice exceeds %d bits\n", std::numeric_limits<uint64_t>::digits);
				return;
			}
			if (accum.length == 0) {
				return;
			}
			if (accum.start == 0 and accum.length == std::numeric_limits<uint64_t>::digits) {
				*dst = v;
				return;
			}
			if (not v.isValid()) {
				dst->state = v.state;
				return;
			}
			if (not dst->isValid()) {
				return;
			}
			uint64_t mask = lowBitMask(accum.length) << accum.start;
			dst->ival = (uint64_t(dst->ival) & ~mask) | ((uint64_t(v.ival) << accum.start) & mask);
		} else {
			printf("internal:%s:%d: slice operator expected array or integer type\n", __FILE__, __LINE__);
		}
		return;
	// TODO(edward.bingham) we should really do typechecking here
	} else {// if (dst->type == v.type or (dst->isUndef() and define)) {
		*dst = v;
	/*} else {
		printf("error:%s:%d: type mismatch between %s:%s and %s:%s\n", __FILE__, __LINE__, dst->ctypeName(), ::to_string(*dst).c_str(), v.ctypeName(), ::to_string(v).c_str());
		throw std::runtime_error("here");*/
	}

	//cout << "Value::set(): done " << *this << " " << *dst << endl;
}

Value Value::get(Slice slice) const {
	Value curr = *this;
	for (int i = 0; i < (int)slice.idx.size(); i++) {
		if (curr.isUndef()) {
			return Value::undef();
		} else if (slice.memb[i] and curr.type != Value::STRUCT) {
			printf("internal:%s:%d: member operator expected struct type\n", __FILE__, __LINE__);
			return Value::X();
		} else if (not slice.memb[i] and curr.type != Value::ARRAY and curr.type != Value::INT) {
			printf("internal:%s:%d: index operator expected array or int type\n", __FILE__, __LINE__);
			return Value::X();
		} else if (curr.type == Value::INT) {
			if (slice.idx[i] >= std::numeric_limits<uint64_t>::digits) {
				return Value::undef();
			}
			if (curr.isValid()) {
				curr.ival = (curr.ival >> slice.idx[i]) & 1;
			}
		} else if (slice.idx[i] >= curr.arr.size()) {
			if (not curr.isUnknown()) {
				printf("error: index %zu out of bounds for array of size %zu\n", slice.idx[i], curr.arr.size());
			}
			return Value::undef();
		} else {
			Value item = curr.arr[slice.idx[i]];
			curr = item;
		}
	}

	if (slice.isSlice()) {
		if (curr.isUndef()) {
			return Value::undef();
		} else if (curr.type == Value::ARRAY) {
			if (slice.start > curr.arr.size() or slice.length > curr.arr.size() - slice.start) {
				if (not curr.isUnknown()) {
					printf("error: slice [%zu:%zu] out of bounds for array of size %zu\n", slice.start, slice.length, curr.arr.size());
				}
				return Value::undef();
			}
			auto first = curr.arr.begin() + slice.start;
			curr.arr = vector<Value>(first, first + slice.length);
		} else if (curr.type == Value::INT) {
			if (slice.start > std::numeric_limits<uint64_t>::digits or
					slice.length > std::numeric_limits<uint64_t>::digits - slice.start) {
				return Value::undef();
			}
			if (curr.isValid()) {
				curr.ival = slice.length == 0 ? 0 : (curr.ival >> slice.start) & lowBitMask(slice.length);
			}
		} else {
			printf("internal:%s:%d: expected array or integer type\n", __FILE__, __LINE__);
			return Value::X();
		}
	}

	return curr;
}

std::string Value::to_string(bool debug) const {
	if (isUndef()) {
		return "?";
	} else if (isUnstable()) {
		return "X";
	} else if (isNeutral()) {
		if (debug) {
			return "w:gnd";
		}
		return "gnd";
	} else if (type == Value::WIRE and isValid()) {
		if (debug) {
			return "w:vdd";
		}
		return "vdd";
	} else if (isUnknown()) {
		std::string result = "U";
		if (type == Value::ARRAY) {
			result += "[";
			for (auto i = arr.begin(); i != arr.end(); i++) {
				if (i != arr.begin()) {
					result += ", ";
				}
				result += i->to_string();
			}
			result += "]";
		}
		return result;
	} else if (type == Value::STRING) {
		return "\"" + sval + "\"";
	} else if (type == Value::BOOL) {
		if (debug) {
			if (not bval) {
				return "b:false";
			} else if (bval) {
				return "b:true";
			}
		}
		if (not bval) {
			return "false";
		} else if (bval) {
			return "true";
		}
	} else if (type == Value::INT) {
		if (debug) {
			return "i:" + ::to_string(ival);
		}
		return ::to_string(ival);
	} else if (type == Value::REAL) {
		if (debug) {
			return "r:" + ::to_string(rval);
		}
		return ::to_string(rval);
	} else if (type == Value::ARRAY) {
		std::string result = "[";
		for (auto i = arr.begin(); i != arr.end(); i++) {
			if (i != arr.begin()) {
				result += ", ";
			}
			result += i->to_string();
		}
		result += "]";
		return result;
	} else if (type == Value::STRUCT) {
		std::string result = sval + "{";
		for (auto i = arr.begin(); i != arr.end(); i++) {
			if (i != arr.begin()) {
				result += ", ";
			}
			result += i->to_string();
		}
		result += "}";
		return result;
	} else if (type == Value::LABEL) {
		if (debug) {
			return "l:" + sval;
		}
		return sval;
	} else if (type == Value::TERM and signature.kind == Signature::OVERLOAD) {
		return "overload:" + ::to_string(signature.id);
	} else if (type == Value::TYPE or type == Value::TERM) {
		string result = (debug or sval.empty()) ? (type == Value::TYPE ? "t:" : "f:") + ::to_string(signature.id) : sval;
		for (int bound : signature.bounds) {
			result += "[" + ::to_string(bound) + "]";
		}
		return result;
	}
	return "cerror(" + ::to_string(type) + ")";
}

ValRef::ValRef(Value val, Reference ref) {
	this->val = val;
	this->ref = ref;
}

ValRef::~ValRef() {
}

std::string ValRef::to_string(ucs::ConstNetlist nets) const {
	return val.to_string() + ":" + ref.to_string(nets);
}

ostream &operator<<(ostream &os, ValRef lval) {
	os << lval.to_string();
	return os;
}

bool Value::isUnresolvedIdentity() const {
	return (type == TYPE or type == TERM or (type == STRUCT and not sval.empty())) and signature.empty();
}

bool Value::hasUnresolvedIdentity() const {
	if (type == STRUCT and (signature.empty() or signature.kind == Signature::ANONYMOUS)) {
		return true;
	}
	if (type == ARRAY or type == STRUCT) {
		return any_of(arr.begin(), arr.end(), std::mem_fn(&Value::hasUnresolvedIdentity));
	}
	return isUnresolvedIdentity();
}

bool Value::isConcreteParameter() const {
	if (type == TYPE) {
		return signature.isConcrete();
	}
	if (type == TERM) {
		return signature.kind == Signature::TERM and not signature.empty();
	}
	if (not isValid() or isUndef() or isUnresolvedIdentity()) {
		return false;
	}
	return all_of(arr.begin(), arr.end(), std::mem_fn(&Value::isConcreteParameter));
}

bool Value::containsTerm() const {
	return type == TERM or any_of(arr.begin(), arr.end(), std::mem_fn(&Value::containsTerm));
}

static bool checkIdentities(const Value &a, const Value &b) {
	if (not a.isUnresolvedIdentity() and not b.isUnresolvedIdentity()) {
		return true;
	}
	const Value &v = a.isUnresolvedIdentity() ? a : b;
	string kind = v.type == Value::STRUCT ? "structure" : (v.type == Value::TYPE ? "type" : "term");
	internal("", "comparison involving unresolved " + kind
		+ " '" + v.sval + "'", __FILE__, __LINE__);
	return false;
}

static bool sameValue(const Value &v0, const Value &v1, bool typed) {
	if (typed) {
		if (not checkIdentities(v0, v1) or v0.signature.empty() != v1.signature.empty()) {
			return false;
		}
		if (not v0.signature.empty() and v0.signature != v1.signature) {
			return false;
		}
		if (v0.type == Value::TYPE or v0.type == Value::TERM or v1.type == Value::TYPE or v1.type == Value::TERM) {
			return v0.type == v1.type;
		}
	}
	if (v0.type == Value::STRUCT or v1.type == Value::STRUCT) {
		if (v0.type != v1.type or (typed and (v0.signature.empty() or v0.signature.kind == Signature::ANONYMOUS)) or v0.state != v1.state) {
			return false;
		}
	} else if ((v0.type == Value::LABEL and v1.type == Value::LABEL and v0.sval == v1.sval)
		or (v0.type != Value::LABEL
			and (v0.state == v1.state and (not v0.isValid()
		or (v0.type == Value::WIRE and v1.type == Value::WIRE)
		or (v0.type == Value::BOOL and v1.type == Value::BOOL and v0.bval == v1.bval)
		or (v0.type == Value::INT and v1.type == Value::INT and v0.ival == v1.ival)
		or (v0.type == Value::REAL and v1.type == Value::REAL and v0.rval == v1.rval)
		or (v0.type == Value::STRING and v1.type == Value::STRING and v0.sval == v1.sval)
		)))) {
		return true;
	}

	if (((v0.type == Value::ARRAY and v1.type == Value::ARRAY)
			or (v0.type == Value::STRUCT and v1.type == Value::STRUCT))
		and v0.arr.size() == v1.arr.size()) {
		for (int i = 0; i < (int)v0.arr.size(); i++) {
			if (not sameValue(v0.arr[i], v1.arr[i], typed)) {
				return false;
			}
		}
		return true;
	}

	return false;
}

bool areSame(Value v0, Value v1) {
	return sameValue(v0, v1, true);
}

bool sameData(const Value &v0, const Value &v1) {
	return sameValue(v0, v1, false);
}

static int compareValues(const Value &v0, const Value &v1, bool typed) {
	if (typed and not checkIdentities(v0, v1)) {
		return 0;
	}
	if (v0.type != v1.type) {
		return v0.type < v1.type ? -1 : 1;
	}
	if (typed) {
		if (v0.type == Value::STRUCT) {
			bool a = v0.signature.empty() or v0.signature.kind == Signature::ANONYMOUS;
			bool b = v1.signature.empty() or v1.signature.kind == Signature::ANONYMOUS;
			if (a or b) return a == b ? 0 : (a ? -1 : 1);
		}
		if (v0.signature.empty() != v1.signature.empty()) {
			return v0.signature.empty() ? -1 : 1;
		}
		if (not v0.signature.empty() and v0.signature != v1.signature) {
			return v0.signature < v1.signature ? -1 : 1;
		}
		if (v0.type == Value::TYPE or v0.type == Value::TERM) {
			return 0;
		}
	}

	if (v0.state < v1.state) {
		return -1;
	} else if (v0.state > v1.state) {
		return 1;
	}

	if (v0.isValid() and v1.isValid()) {
		if ((v0.type == Value::BOOL and v1.type == Value::BOOL and v0.bval < v1.bval)
			or (v0.type == Value::INT and v1.type == Value::INT and v0.ival < v1.ival)
			or (v0.type == Value::REAL and v1.type == Value::REAL and v0.rval < v1.rval)
			or (v0.type == Value::STRING and v1.type == Value::STRING and v0.sval < v1.sval)
			or (v0.type == Value::LABEL and v1.type == Value::LABEL and v0.sval < v1.sval)
		) {
			return -1;
		} else if ((v0.type == Value::BOOL and v1.type == Value::BOOL and v0.bval > v1.bval)
			or (v0.type == Value::INT and v1.type == Value::INT and v0.ival > v1.ival)
			or (v0.type == Value::REAL and v1.type == Value::REAL and v0.rval > v1.rval)
			or (v0.type == Value::STRING and v1.type == Value::STRING and v0.sval > v1.sval)
			or (v0.type == Value::LABEL and v1.type == Value::LABEL and v0.sval > v1.sval)
		) {
			return 1;
		}
	}

	if ((v0.type == Value::ARRAY and v1.type == Value::ARRAY)
			or (v0.type == Value::STRUCT and v1.type == Value::STRUCT)) {
		if (v0.arr.size() < v1.arr.size()) {
			return -1;
		} else if (v0.arr.size() > v1.arr.size()) {
			return 1;
		}

		for (int i = 0; i < (int)v0.arr.size(); i++) {
			int ord = compareValues(v0.arr[i], v1.arr[i], typed);
			if (ord != 0) {
				return ord;
			}
		}
	}

	return 0;
}

int order(Value v0, Value v1) {
	return compareValues(v0, v1, true);
}

int orderData(const Value &v0, const Value &v1) {
	return compareValues(v0, v1, false);
}

ostream &operator<<(ostream &os, Value v) {
	os << v.to_string();
	return os;
}

Value::operator bool() const {
	return isTrue();
}

/*Type Value::typeOf() const {
	if (type == Value::WIRE
		or type == Value::STRING) {
		return Type(0.0, 0.0, 0.0);
	} else if (type == Value::BOOL) {
		return Type((double)bval, 0.0, 0.0);
	} else if (type == Value::INT) {
		return Type((double)ival, 0.0, 0.0);
	} else if (type == Value::REAL) {
		return Type(rval, 0.0, 0.0);
	}
	// TODO(edward.bingham) figure out how to handle arrays and structures
	printf("error: not yet implemented\n");
	return Type();
}*/

Value isTrue(Value v) {
	v = boolOf(v);
	if (v.isUnstable()) {
		return Value::X();
	} else if (v.isUnknown()) {
		return Value::U();
	} else if (v.isNeutral()) {
		return Value::gnd();
	}
	return v.bval ? Value::vdd() : Value::gnd();
}

Value isValid(Value v) {
	return wireOf(v);
}

// Wire NOT
Value operator~(Value v) {
	v = wireOf(v);
	if (v.isValid()) {
		return Value::gnd();
	} else if (v.isNeutral()) {
		return Value::vdd();
	}
	return v;
}

// Boolean NOT
Value operator!(Value v) {
	v = boolOf(v);
	v.bval = not v.bval;
	return v;
}

Value operator-(Value v) {
	if (v.type == Value::WIRE or ((v.type == Value::INT or v.type == Value::REAL) and not v.isValid())) {
		return v;
	} else if (v.type == Value::INT) {
		if (v.ival == std::numeric_limits<int64_t>::min()) {
			error("", "integer negation overflow", __FILE__, __LINE__);
			return Value::X(Value::INT);
		}
		v.ival = -v.ival;
		return v;
	} else if (v.type == Value::REAL) {
		v.rval = -v.rval;
		return v;
	}
	printf("error: 'operator-' not defined for '%s'\n", v.ctypeName());
	return Value::X(v.type);
}

// Inverse
Value inv(Value v) {
	if (v.isValid() and ((v.type == Value::INT and v.ival == 0)
			or (v.type == Value::REAL and v.rval == 0.0))) {
		error("", "attempted to divide by zero", __FILE__, __LINE__);
		return Value::X(Value::REAL);
	}
	const Signature &input = v.signature;
	if (not v.isValid() or input.kind != Signature::REAL or not input.isConcrete()
			or not input.hasNumericEncoding() or (v.type != Value::REAL and v.type != Value::INT)) {
		v = realOf(v);
		if (v.isValid()) {
			v.rval = 1.0/v.rval;
		}
		return v;
	}

	long double number = v.type == Value::INT ? (long double)v.ival : v.rval;
	if (not std::isfinite(number)) {
		return Value::realOf(1.0/number);
	}
	Signature output = inv(input);
	if (output.empty()) {
		return Value::X(Value::REAL);
	}

	// For x = index * r^i, the reciprocal in output steps is r^(-i-o) / index.
	// Recover the integer index first so decimal inputs such as 0.1 stay exact.
	long double radix = input.radix;
	long double spacing = std::pow(radix, output.offset);
	long double index = std::round(number / std::pow(radix, input.offset));
	long double scale = std::pow(radix, -(long double)input.offset - output.offset);
	if (index != 0 and std::isfinite(index) and std::isfinite(scale)) {
		return Value::realOf(std::floor(scale / index) * spacing);
	}
	// Very wide encodings can overflow the step counts even for small values.
	long double units = (1 / number) / spacing;
	return Value::realOf(std::isfinite(units) ? std::floor(units) * spacing : 1 / number);
}

// Boolean OR
Value operator||(Value v0, Value v1) {
	v0 = boolOf(v0);
	v1 = boolOf(v1);
	if (v0.isUnstable() or v1.isUnstable()) {
		return Value::X(Value::BOOL);
	} else if (v0.isNeutral() or v1.isNeutral()) {
		return Value::gnd(Value::BOOL);
	} else if (v0.isUnknown() or v1.isUnknown()) {
		return Value::U(Value::BOOL);
	} else if (v0.isValid() and v1.isValid()) {
		return Value::boolOf(v0.bval or v1.bval);
	}
	printf("error: 'operator||' not defined for '%s' and '%s'\n", v0.ctypeName(), v1.ctypeName());
	return Value::X();
}

Value operator&&(Value v0, Value v1) {
	v0 = boolOf(v0);
	v1 = boolOf(v1);
	if (v0.isUnstable() or v1.isUnstable()) {
		return Value::X(Value::BOOL);
	} else if (v0.isNeutral() or v1.isNeutral()) {
		return Value::gnd(Value::BOOL);
	} else if (v0.isUnknown() or v1.isUnknown()) {
		return Value::U(Value::BOOL);
	} else if (v0.isValid() and v1.isValid()) {
		return Value::boolOf(v0.bval and v1.bval);
	}
	printf("error: 'operator&&' not defined for '%s' and '%s'\n", v0.ctypeName(), v1.ctypeName());
	return Value::X();
}

Value operator^(Value v0, Value v1) {
	v0 = wireOf(v0);
	v1 = wireOf(v1);
	if (v0.isUnstable() or v1.isUnstable()) {
		return Value::X();
	} else if (v0.isUnknown() or v1.isUnknown()) {
		return Value::U();
	} else if ((v0.isValid() and v1.isNeutral())
		or (v0.isNeutral() and v1.isValid())) {
		return Value::vdd();
	} else if ((v0.isValid() and v1.isValid())
		or (v0.isNeutral() and v1.isNeutral())) {
		return Value::gnd();
	}
	return Value::X();
}

Value digit(Value data, Value position) {
	if (data.isUnstable() or position.isUnstable()) return Value::X(Value::INT);
	if (data.isNeutral() or position.isNeutral()) return Value::gnd(Value::INT);
	if (data.isUnknown() or position.isUnknown()) return Value::U(Value::INT);
	const Signature &sig = data.signature;
	if (not data.isValid() or not position.isValid() or position.type != Value::INT
			or not sig.hasNumericEncoding() or position.ival < 0 or position.ival >= sig.width) {
		return Value::X(Value::INT);
	}

	// Floor division and a nonnegative remainder read radix-complement digits.
	int64_t result;
	if (data.type == Value::INT) {
		// Whole payloads have zero fractional digits. Keep large integers exact.
		int64_t exponent = int64_t(sig.offset) + position.ival;
		if (exponent < 0) return Value::intOf(0);
		int64_t units = data.ival;
		while (exponent > 0 and units != 0 and units != -1) {
			units = units / sig.radix - (units % sig.radix < 0);
			--exponent;
		}
		result = units % sig.radix;
	} else if (data.type == Value::REAL) {
		// Recover the stored step count before dropping lower digits.
		long double units = std::round(data.rval / std::pow((long double)sig.radix, sig.offset));
		if (not std::isfinite(units)) return Value::X(Value::INT);
		while (position.ival > 0 and units != 0 and units != -1) {
			units = std::floor(units / sig.radix);
			--position.ival;
		}
		result = std::fmod(units, sig.radix);
	} else {
		return Value::X(Value::INT);
	}
	return Value::intOf(result < 0 ? result + sig.radix : result);
}

static Value shift(Value value, const Value &count, bool left) {
	if (value.isUnstable() or count.isUnstable()) {
		return Value::X(value.type);
	} else if (value.isNeutral() or count.isNeutral()) {
		return Value::gnd(value.type);
	} else if (value.isUnknown() or count.isUnknown()) {
		return Value::U(value.type);
	}
	if (not value.isValid() or not count.isValid() or count.type != Value::INT or count.ival < 0
			or (value.type != Value::INT and value.type != Value::REAL)) {
		return Value::X(value.type);
	}

	const Signature &sig = value.signature;
	if (not sig.isConcrete()) {
		// Preserve the unchecked integer evaluator for callers without an encoding.
		if (value.type != Value::INT or count.ival >= std::numeric_limits<uint64_t>::digits) {
			return Value::X(value.type);
		}
		return left ? Value::intOf(uint64_t(value.ival) << count.ival) : Value::intOf(value.ival >> count.ival);
	}
	if (not sig.hasNumericEncoding()) {
		return Value::X(value.type);
	}

	// Shift whole stored digits. A decimal payload can lie just below its grid point.
	long double number = value.type == Value::INT ? (long double)value.ival : value.rval;
	long double spacing = std::pow((long double)sig.radix, sig.offset);
	long double units = std::round(number / spacing);
	if (count.ival >= sig.width) {
		units = not left and sig.isSigned and number < 0 ? -1 : 0;
	} else if (left) {
		// Drop the outgoing digits before scaling to avoid a wider intermediate.
		long double span = std::pow((long double)sig.radix, sig.width - count.ival);
		units = std::fmod(units, span);
		if (sig.isSigned and units >= span / 2) {
			units -= span;
		} else if (sig.isSigned and units < -span / 2) {
			units += span;
		}
		units *= std::pow((long double)sig.radix, count.ival);
	} else {
		units = std::floor(units / std::pow((long double)sig.radix, count.ival));
	}
	long double result = units * spacing;
	if (result >= -0x1p63L and result < 0x1p63L and result == std::floor(result)
			and value.type == Value::INT) {
		return Value::intOf((int64_t)result);
	}
	return Value::realOf((double)result);
}

Value operator<<(Value v0, Value v1) {
	return shift(v0, v1, true);
}

Value operator>>(Value v0, Value v1) {
	return shift(v0, v1, false);
}

static void alignArithmeticOperands(Value &v0, Value &v1) {
	// A concrete fixed-point operand can carry either numeric payload.
	if (v0.type == Value::INT and v1.type == Value::REAL) {
		v0 = realOf(v0);
	}
	if (v0.type == Value::WIRE
		or v0.type == Value::BOOL
		or v0.type == Value::INT
		or v0.type == Value::REAL) {
		v1 = cast(v0.type, v1);
	}
}

Value operator+(Value v0, Value v1) {
	alignArithmeticOperands(v0, v1);
	if (v0.isUnstable() or v1.isUnstable()) {
		return Value::X(v0.type);
	} else if (v0.type == Value::ARRAY and v1.type == Value::ARRAY) {
		// concatination
		v0.arr.insert(v0.arr.end(), v1.arr.begin(), v1.arr.end());
		return v0;
	} else if (v0.isNeutral() or v1.isNeutral()) {
		return Value::gnd(v0.type);
	} else if (v0.isUnknown() or v1.isUnknown()) {
		return Value::U(v0.type);
	} else if (v0.isValid() and v1.isValid()) {
		if (v0.type == Value::STRING and v1.type == Value::STRING) {
			return Value::stringOf(v0.sval + v1.sval);
		} else if (v0.type == Value::INT and v1.type == Value::INT) {
			if ((v1.ival > 0 and v0.ival > std::numeric_limits<int64_t>::max()-v1.ival)
				or (v1.ival < 0 and v0.ival < std::numeric_limits<int64_t>::min()-v1.ival)) {
				error("", "integer addition overflow", __FILE__, __LINE__);
				return Value::X(Value::INT);
			}
			return Value::intOf(v0.ival + v1.ival);
		} else if (v0.type == Value::REAL and v1.type == Value::REAL) {
			return Value::realOf(v0.rval + v1.rval);
		}
	}
	printf("error: 'operator+' not defined for '%s' and '%s'\n", v0.ctypeName(), v1.ctypeName());
	return Value::X(v0.type);
}

Value operator-(Value v0, Value v1) {
	alignArithmeticOperands(v0, v1);
	if (v0.isUnstable() or v1.isUnstable()) {
		return Value::X(v0.type);
	} else if (v0.isNeutral() or v1.isNeutral()) {
		return Value::gnd(v0.type);
	} else if (v0.isUnknown() or v1.isUnknown()) {
		return Value::U(v0.type);
	} else if (v0.isValid() and v1.isValid()) {
		if (v0.type == Value::INT and v1.type == Value::INT) {
			if ((v1.ival > 0 and v0.ival < std::numeric_limits<int64_t>::min()+v1.ival)
				or (v1.ival < 0 and v0.ival > std::numeric_limits<int64_t>::max()+v1.ival)) {
				error("", "integer subtraction overflow", __FILE__, __LINE__);
				return Value::X(Value::INT);
			}
			return Value::intOf(v0.ival - v1.ival);
		} else if (v0.type == Value::REAL and v1.type == Value::REAL) {
			return Value::realOf(v0.rval - v1.rval);
		}
	}
	printf("error: 'operator-' not defined for '%s' and '%s'\n", v0.ctypeName(), v1.ctypeName());
	return Value::X(v0.type);
}

Value operator*(Value v0, Value v1) {
	alignArithmeticOperands(v0, v1);
	if (v0.isUnstable() or v1.isUnstable()) {
		return Value::X(v0.type);
	} else if (v0.isNeutral() or v1.isNeutral()) {
		return Value::gnd(v0.type);
	} else if (v0.isUnknown() or v1.isUnknown()) {
		return Value::U(v0.type);
	} else if (v0.isValid() and v1.isValid()) {
		if (v0.type == Value::INT and v1.type == Value::INT) {
			if ((v0.ival > 0 and (v1.ival > std::numeric_limits<int64_t>::max()/v0.ival or v1.ival < std::numeric_limits<int64_t>::min()/v0.ival))
				or (v0.ival < 0 and ((v1.ival > 0 and v0.ival < std::numeric_limits<int64_t>::min()/v1.ival)
					or (v1.ival < 0 and v0.ival < std::numeric_limits<int64_t>::max()/v1.ival)))) {
				error("", "integer multiplication overflow", __FILE__, __LINE__);
				return Value::X(Value::INT);
			}
			return Value::intOf(v0.ival * v1.ival);
		} else if (v0.type == Value::REAL and v1.type == Value::REAL) {
			return Value::realOf(v0.rval * v1.rval);
		}
	}
	printf("error: 'operator*' not defined for '%s' and '%s'\n", v0.ctypeName(), v1.ctypeName());
	return Value::X(v0.type);
}

static Value fixedQuotient(const Value &a, const Value &b, const Signature &result) {
	long double x = a.type == Value::INT ? (long double)a.ival : a.rval;
	long double y = b.type == Value::INT ? (long double)b.ival : b.rval;
	if (y == 0) {
		error("", "attempted to divide by zero", __FILE__, __LINE__);
		return Value::X(Value::REAL);
	}

	// Use the same exact literal step count as inference. Reconstructing
	// it from a double can change which way the quotient rounds.
	int radix = a.signature.isConcrete() ? a.signature.radix : b.signature.radix;
	auto steps = [radix](const Value &value, long double payload, int &offset, long double &count) {
		if (value.signature.isConcrete()) {
			offset = value.signature.offset;
			count = std::round(payload / std::pow((long double)radix, offset));
		} else if (value.type == Value::REAL) {
			Range range = Range::decimal(value.rval).inRadix(radix);
			if (not range.known()) return false;
			offset = range.offset;
			count = range.lower;
		} else {
			offset = 0;
			count = value.ival;
		}
		return true;
	};
	int i, j;
	long double numerator, denominator;
	if (not steps(a, x, i, numerator) or not steps(b, y, j, denominator)) return Value::X(Value::REAL);
	// A selected branch can be coarser than the grid inferred across all branches.
	int offset = result.hasNumericEncoding() ? result.offset : std::min(i, j);
	long double spacing = std::pow((long double)radix, offset);
	int64_t shift = int64_t(i) - j - offset;
	if (shift >= 0) {
		numerator *= std::pow((long double)radix, shift);
	} else {
		denominator *= std::pow((long double)radix, -shift);
	}
	long double units = numerator / denominator;
	if (not std::isfinite(numerator) or not std::isfinite(denominator) or not std::isfinite(units)) {
		units = (x / y) / spacing;
	}
	return Value::realOf(std::isfinite(units) ? std::floor(units) * spacing : x / y);
}

Value operator/(Value v0, Value v1) {
	return divide(v0, v1, Signature(Signature::UNKNOWN));
}

Value divide(Value v0, Value v1, const Signature &result) {
	bool fixed = (v0.signature.hasNumericEncoding() and v0.signature.kind == Signature::REAL)
		or (v1.signature.hasNumericEncoding() and v1.signature.kind == Signature::REAL);
	if (fixed and v0.isValid() and v1.isValid()) {
		return fixedQuotient(v0, v1, result);
	}
	if (fixed) {
		v0 = realOf(v0);
		v1 = realOf(v1);
	} else if (v0.type == Value::WIRE
		or v0.type == Value::BOOL
		or v0.type == Value::INT
		or v0.type == Value::REAL) {
		v1 = cast(v0.type, v1);
	}
	if (v0.isUnstable() or v1.isUnstable()) {
		return Value::X(v0.type);
	} else if (v0.isNeutral() or v1.isNeutral()) {
		return Value::gnd(v0.type);
	} else if (v0.isUnknown() or v1.isUnknown()) {
		return Value::U(v0.type);
	} else if (v0.isValid() and v1.isValid()) {
		if (v0.type == Value::INT and v1.type == Value::INT) {
			if (v1.ival == 0) {
				error("", "attempted to divide by 0", __FILE__, __LINE__);
				return Value::X(Value::INT);
			}
			if (v1.ival == -1 and v0.ival == std::numeric_limits<int64_t>::min()) {
				error("", "integer division overflow", __FILE__, __LINE__);
				return Value::X(Value::INT);
			}
			return Value::intOf(v0.ival / v1.ival);
		} else if (v0.type == Value::REAL and v1.type == Value::REAL) {
			if (v1.rval == 0.0) {
				error("", "attempted to divide by 0.0", __FILE__, __LINE__);
				return Value::X(Value::REAL);
			}
			return Value::realOf(v0.rval / v1.rval);
		}
	}
	printf("error: 'operator/' not defined for '%s' and '%s'\n", v0.ctypeName(), v1.ctypeName());
	return Value::X(v0.type);
}

Value operator%(Value v0, Value v1) {
	if (v0.type == Value::WIRE
		or v0.type == Value::BOOL
		or v0.type == Value::INT
		or v0.type == Value::REAL) {
		v1 = cast(v0.type, v1);
	}
	if (v0.isUnstable() or v1.isUnstable()) {
		return Value::X(v0.type);
	} else if (v0.isNeutral() or v1.isNeutral()) {
		return Value::gnd(v0.type);
	} else if (v0.isUnknown() or v1.isUnknown()) {
		return Value::U(v0.type);
	} else if (v0.isValid() and v1.isValid()) {
		if (v0.type == Value::INT and v1.type == Value::INT) {
			if (v1.ival == 0) {
				error("", "attempted to mod by 0", __FILE__, __LINE__);
				return Value::X(Value::INT);
			}
			if (v1.ival == -1) {
				return Value::intOf(0);
			}
			return Value::intOf(v0.ival % v1.ival);
		}
	}
	printf("error: 'operator%%' not defined for '%s' and '%s'\n", v0.ctypeName(), v1.ctypeName());
	return Value::X(v0.type);
}

// Return the sign of integer - real without rounding the integer to double.
// Only convert the integral part after checking the exact int64_t boundaries.
static double compareIntegerReal(int64_t integer, double real) {
	if (std::isnan(real)) return real;
	if (real >= 0x1p63) return -1;
	if (real < -0x1p63) return 1;
	double whole;
	double fraction = std::modf(real, &whole);
	int64_t other = static_cast<int64_t>(whole);
	if (integer == other) return -fraction;
	return integer < other ? -1 : 1;
}

Value operator==(Value v0, Value v1) {
	if ((v0.type == Value::TYPE or v0.type == Value::TERM or v1.type == Value::TYPE or v1.type == Value::TERM)
			and not checkIdentities(v0, v1)) {
		return Value::X(Value::BOOL);
	}
	if (v0.isUnstable() or v1.isUnstable()) {
		return Value::X(Value::BOOL);
	} else if (v0.isNeutral() or v1.isNeutral()) {
		return Value::gnd(Value::BOOL);
	} else if (v0.isUnknown() or v1.isUnknown()) {
		return Value::U(Value::BOOL);
	} else if (v0.isValid() and v1.isValid()) {
		if (v0.type == Value::WIRE and v1.type == Value::WIRE) {
			return Value::boolOf(true);
		} else if (v0.type == Value::BOOL and v1.type == Value::BOOL) {
			return Value::boolOf(v0.bval == v1.bval);
		} else if (v0.type == v1.type and (v0.type == Value::ARRAY or v0.type == Value::STRUCT)) {
			if (v0.arr.size() != v1.arr.size() or
					(v0.type == Value::STRUCT and (v0.sval.empty() or v1.sval.empty()))) {
				return Value::boolOf(false);
			}
			// A payload mismatch cannot mask a later non-valid member.
			Value result = Value::boolOf(true);
			for (size_t i = 0; i < v0.arr.size(); ++i) {
				Value member = v0.arr[i] == v1.arr[i];
				if (member.isUnstable()) {
					return member;
				}
				if (member.isNeutral() or (result.isValid() and (member.isUnknown() or not member.bval))) {
					result = member;
				}
			}
			return result;
		} else if (v0.type == Value::STRING and v1.type == Value::STRING) {
			return Value::boolOf(v0.sval == v1.sval);
		} else if (v0.type == Value::INT and v1.type == Value::INT) {
			return Value::boolOf(v0.ival == v1.ival);
		} else if (v0.type == Value::REAL and v1.type == Value::REAL) {
			return Value::boolOf(v0.rval == v1.rval);
		} else if (v0.type == Value::INT and v1.type == Value::REAL) {
			return Value::boolOf(compareIntegerReal(v0.ival, v1.rval) == 0);
		} else if (v0.type == Value::REAL and v1.type == Value::INT) {
			return Value::boolOf(compareIntegerReal(v1.ival, v0.rval) == 0);
		}
	}
	printf("error: 'operator==' not defined for '%s' and '%s'\n", v0.ctypeName(), v1.ctypeName());
	return Value::X(Value::BOOL);
}

Value operator!=(Value v0, Value v1) {
	Value result = v0 == v1;
	if (result.isValid()) {
		result.bval = not result.bval;
	}
	return result;
}

template<class Compare>
static Value compareValues(const Value &v0, const Value &v1, Compare compare, const char *op) {
	if (v0.isUnstable() or v1.isUnstable()) {
		return Value::X(Value::BOOL);
	} else if (v0.isNeutral() or v1.isNeutral()) {
		return Value::gnd(Value::BOOL);
	} else if (v0.isUnknown() or v1.isUnknown()) {
		return Value::U(Value::BOOL);
	} else if (v0.isValid() and v1.isValid()) {
		if (v0.type == Value::STRING and v1.type == Value::STRING) {
			return Value::boolOf(compare(v0.sval, v1.sval));
		} else if (v0.type == Value::INT and v1.type == Value::INT) {
			return Value::boolOf(compare(v0.ival, v1.ival));
		} else if (v0.type == Value::REAL and v1.type == Value::REAL) {
			return Value::boolOf(compare(v0.rval, v1.rval));
		} else if (v0.type == Value::INT and v1.type == Value::REAL) {
			return Value::boolOf(compare(compareIntegerReal(v0.ival, v1.rval), 0.0));
		} else if (v0.type == Value::REAL and v1.type == Value::INT) {
			return Value::boolOf(compare(0.0, compareIntegerReal(v1.ival, v0.rval)));
		}
	}
	printf("error: 'operator%s' not defined for '%s' and '%s'\n", op, v0.ctypeName(), v1.ctypeName());
	return Value::X(Value::BOOL);
}

Value operator<(Value v0, Value v1) {
	return compareValues(v0, v1, std::less<>(), "<");
}

Value operator>(Value v0, Value v1) {
	return compareValues(v0, v1, std::greater<>(), ">");
}

Value operator<=(Value v0, Value v1) {
	return compareValues(v0, v1, std::less_equal<>(), "<=");
}

Value operator>=(Value v0, Value v1) {
	return compareValues(v0, v1, std::greater_equal<>(), ">=");
}

Value operator&(Value v0, Value v1) {
	v0 = wireOf(v0);
	v1 = wireOf(v1);
	if (v0.isNeutral() or v1.isNeutral()) {
		return Value::gnd();
	} else if (v0.isUnstable() or v1.isUnstable()) {
		return Value::X();
	} else if (v0.isValid() and v1.isValid()) {
		return Value::vdd();
	} else if (v0.isUnknown() or v1.isUnknown()) {
		return Value::U();
	}
	return Value::X();
}

Value operator|(Value v0, Value v1) {
	v0 = wireOf(v0);
	v1 = wireOf(v1);
	if (v0.isValid() or v1.isValid()) {
		return Value::vdd();
	} else if (v0.isUnstable() or v1.isUnstable()) {
		return Value::X();
	} else if (v0.isUnknown() or v1.isUnknown()) {
		return Value::U();
	} else if (v0.isNeutral() and v1.isNeutral()) {
		return Value::gnd();
	}
	return Value::X();
}

Value stringOf(Value v) {
	stringstream os;
	os << v;
	return Value::stringOf(os.str());
}

Value sync(Value data, Value dependency) {
	data.state = (data & dependency).state;
	return data;
}

Value wireOf(Value v) {
	if (v.type == Value::WIRE) {
		return v;
	} else if (v.isUnstable()) {
		return Value::X();
	} else if (v.isUnknown()) {
		return Value::U();
	} else if (v.isNeutral()) {
		return Value::gnd();
	} else if (v.isValid()) {
		return Value::vdd();
	}
	printf("error: 'cast<wire>' not defined for '%s'\n", v.ctypeName());
	return Value::X(Value::WIRE);
}

Value boolOf(Value v) {
	if (v.type == Value::BOOL) {
		return v;
	} else if (v.isUnstable()) {
		return Value::X(Value::BOOL);
	} else if (v.isUnknown()) {
		return Value::U(Value::BOOL);
	} else if (v.isNeutral()) {
		return Value::gnd(Value::BOOL);
	} else if (v.type == Value::INT) {
		return Value::boolOf((bool)v.ival);
	} else if (v.type == Value::REAL) {
		return Value::boolOf((bool)v.rval);
	} else if (v.type == Value::WIRE) {
		return Value::boolOf(true);
	}
	printf("error: 'cast<bool>' not defined for '%s'\n", v.ctypeName());
	return Value::X(Value::BOOL);
}

Value realOf(Value v) {
	if (v.type == Value::REAL) {
		return v;
	} else if (v.isUnstable()) {
		return Value::X(Value::REAL);
	} else if (v.isUnknown()) {
		return Value::U(Value::REAL);
	} else if (v.isNeutral()) {
		return Value::gnd(Value::REAL);
	} else if (v.type == Value::WIRE) {
		return Value::realOf(0.0);
	} else if (v.type == Value::INT) {
		return Value::realOf((double)v.ival);
	} else if (v.type == Value::BOOL) {
		return Value::realOf((double)v.bval);
	}
	printf("error: cast to 'real' not defined for '%s'\n", v.ctypeName());
	return Value::X();
}

Value intOf(Value v) {
	if (v.type == Value::INT) {
		return v;
	} else if (v.isUnstable()) {
		return Value::X(Value::INT);
	} else if (v.isUnknown()) {
		return Value::U(Value::INT);
	} else if (v.isNeutral()) {
		return Value::gnd(Value::INT);
	} else if (v.type == Value::WIRE) {
		return Value::intOf(0);
	} else if (v.type == Value::REAL) {
		return Value::intOf((int64_t)v.rval);
	} else if (v.type == Value::BOOL) {
		return Value::intOf((int64_t)v.bval);
	}
	printf("error: cast to 'int' not defined for '%s'\n", v.ctypeName());
	return Value::X(Value::INT);
}

// TODO(edward.bingham) look up type string with type system
Value cast(string type, Value v) {
	if (type == "wire") {
		return wireOf(v);
	} else if (type == "bool") {
		return boolOf(v);
	} else if (type == "int") {
		return intOf(v);
	} else if (type == "real") {
		return realOf(v);
	}
	printf("error: cast to '%s' not defined for '%s'\n", type.c_str(), v.ctypeName());
	return Value::X();
}

Value cast(Value::ValType type, Value v) {
	if (v.type == type) {
		return v;
	} else if (type == Value::WIRE) {
		return wireOf(v);
	} else if (type == Value::BOOL) {
		return boolOf(v);
	} else if (type == Value::INT) {
		return intOf(v);
	} else if (type == Value::REAL) {
		return realOf(v);
	}
 	printf("error: cast not defined for '%s'\n", v.ctypeName());
	return Value::X(type);
}

Value index(Value v, Value i) {
	if (i.isUnstable()) {
		return Value::X();
	} else if (i.isNeutral()) {
		return Value::gnd();
	} else if (i.isUnknown()) {
		return Value::U();
	} else if (v.type == Value::ARRAY and i.type == Value::INT) {
		if (i.ival >= 0 and i.ival < (int)v.arr.size()) {
			return v.arr[i.ival];
		}
		printf("error: index %ld out of bounds for array of size %zu\n", (long)i.ival, v.arr.size());
		return Value::X();
	} else if (v.type == Value::INT and i.type == Value::INT) {
		if (i.ival < 0 or uint64_t(i.ival) >= std::numeric_limits<uint64_t>::digits) {
			return Value::X(Value::INT);
		}
		if (v.isValid()) {
			v.ival = (v.ival >> i.ival) & 1;
		}
		return v;
	}
	printf("error: 'operator[]' not defined for '%s' and '%s'\n", v.ctypeName(), i.ctypeName());
	return Value::X();
}

ValRef index(ValRef v, Value i) {
	if (i.isUnstable()) {
		return Value::X();
	} else if (i.isNeutral()) {
		return Value::gnd();
	} else if (i.isUnknown()) {
		return Value::U();
	} else if (v.val.type == Value::ARRAY and i.type == Value::INT) {
		if (i.ival >= 0 and i.ival < (int)v.val.arr.size()) {
			Value item = v.val.arr[i.ival];
			v.val = item;
			if (v.ref.isDirect()) {
				v.ref.slice.index((size_t)i.ival);
			}
			return v;
		}
		printf("error: index %ld out of bounds for array of size %zu\n", (long)i.ival, v.val.arr.size());
		return Value::X();
	}  else if (v.val.type == Value::INT and i.type == Value::INT) {
		v.val = index(v.val, i);
		if (i.ival < 0 or uint64_t(i.ival) >= std::numeric_limits<uint64_t>::digits) {
			return v.val;
		}
		if (v.ref.isDirect()) {
			v.ref.slice.index((size_t)i.ival);
		}
		return v;
	}
	printf("error: 'operator[]' not defined for '%s' and '%s'\n", v.val.ctypeName(), i.ctypeName());
	return Value::X();
}

Value index(Value v, Value start, Value length) {
	return index(ValRef(v), start, length).val;
}

ValRef index(ValRef v, Value start, Value length) {
	if (start.isUnstable() or length.isUnstable()) {
		return Value::X(Value::ARRAY);
	} else if (start.isNeutral() or length.isNeutral()) {
		return Value::gnd(Value::ARRAY);
	} else if (start.isUnknown() or length.isUnknown()) {
		return Value::U(Value::ARRAY);
	}
	if ((v.val.type != Value::ARRAY and v.val.type != Value::INT) or start.type != Value::INT or length.type != Value::INT) {
		printf("error: 'operator[]' not defined for '%s', '%s', and '%s'\n", v.val.ctypeName(), start.ctypeName(), length.ctypeName());
		return Value::X(Value::ARRAY);
	}
	size_t size = v.val.type == Value::ARRAY ? v.val.arr.size() : std::numeric_limits<uint64_t>::digits;
	if (start.ival < 0 or length.ival < 0 or uint64_t(start.ival) > size or uint64_t(length.ival) > size - start.ival) {
		printf("error: slice [%ld:%ld] out of bounds for size %zu\n", (long)start.ival, (long)length.ival, size);
		return Value::X(v.val.type);
	}
	if (v.val.type == Value::ARRAY) {
		auto first = v.val.arr.begin() + start.ival;
		v.val.arr = vector<Value>(first, first + length.ival);
	} else if (v.val.isValid()) {
		v.val.ival = length.ival == 0 ? 0 : (v.val.ival >> start.ival) & lowBitMask(length.ival);
	}
	if (v.ref.isDirect() and not v.ref.slice.slice(start.ival, length.ival)) {
		return Value::X(v.val.type);
	}
	return v;
}

Value member(Value v0, Value v1) {
	return member(ValRef(std::move(v0)), std::move(v1)).val;
}

ValRef member(ValRef v0, Value v1) {
	if (v0.val.type != Value::STRUCT or (v1.type != Value::LABEL and v1.type != Value::INT)) {
		printf("error: 'operator.' not defined for '%s' and '%s'\n", v0.val.ctypeName(), v1.ctypeName());
		return Value::X();
	}

	int64_t index = v1.type == Value::INT ? v1.ival : v1.memberIndex;
	if (v1.type == Value::INT and (not v1.isValid() or not v0.val.sval.empty())) {
		printf("internal: invalid positional member selection\n");
		return Value::X();
	}
	if (index < 0 or (size_t)index >= v0.val.arr.size()) {
		printf("internal: unresolved or out-of-bounds member for structure '%s'\n", v0.val.sval.c_str());
		return Value::X();
	}

	if (v0.ref.isDirect()) {
		v0.ref.slice.member((size_t)index);
	} else if (not v0.ref.members.empty()) {
		if (v0.ref.members.size() != v0.val.arr.size()) {
			internal("", "anonymous reference layout does not match its value", __FILE__, __LINE__);
			return Value::undef();
		}
		Reference selected = v0.ref.members[index];
		v0.ref = selected;
	}
	Value item = v0.val.arr[index];
	v0.val = item;
	return v0;
}

Value intersect(Value v0, Value v1) {
	if (v0.isUndef()) {
		return v1;
	} else if (v1.isUndef()) {
		return v0;
	} else if (v0.isUnstable() or v1.isUnstable()) {
		return Value::X();
	} else if ((v0.type == Value::ARRAY and v1.type == Value::ARRAY)
		or (v0.type == Value::STRUCT and v1.type == Value::STRUCT and v0.sval == v1.sval)) {
		if (v0.arr.size() < v1.arr.size()) {
			v0.arr.resize(v1.arr.size());
		}
		for (size_t i = 0; i < v1.arr.size(); i++) {
			v0.arr[i] = intersect(v0.arr[i], v1.arr[i]);
		}
		return v0;
	} else if (v0.isUnknown()) {
		return v1;
	} else if (v1.isUnknown()
		or (v0.state == v1.state and v0.state != Value::VALID) // TODO(edward.bingham) remove this to re-enable type checking
		or (v0.type == Value::WIRE and v1.type == Value::WIRE and v0.state == v1.state)
		or (v0.type == Value::BOOL and v1.type == Value::BOOL and v0.state == v1.state and (v0.state != Value::VALID or v0.bval == v1.bval))
		or (v0.type == Value::INT and v1.type == Value::INT and v0.state == v1.state and (v0.state != Value::VALID or v0.ival == v1.ival))
		or (v0.type == Value::REAL and v1.type == Value::REAL and v0.state == v1.state and (v0.state != Value::VALID or v0.rval == v1.rval))
		or (v0.type == Value::STRING and v1.type == Value::STRING and sameData(v0, v1))) {
		return v0;
	}
	return Value::X();
}

Value unionOf(Value v0, Value v1) {
	if (v0.isUnstable()) {
		return v1;
	} else if (v1.isUnstable()) {
		return v0;
	} else if (v0.type == v1.type and (v0.type == Value::WIRE or v0.type == Value::BOOL
		or v0.type == Value::INT or v0.type == Value::REAL or v0.type == Value::STRING)) {
		return sameData(v0, v1) ? v0 : Value::U(v0.type);
	} else if (((v0.type == Value::ARRAY and v1.type == Value::ARRAY)
		or (v0.type == Value::STRUCT and v1.type == Value::STRUCT and v0.sval == v1.sval))
		and v0.arr.size() == v1.arr.size()) {
		for (int i = 0; i < (int)v0.arr.size(); i++) {
			v0.arr[i] = unionOf(v0.arr[i], v1.arr[i]);
		}
		return v0;
	}
	return Value::U();
}

void localAssign(Value &s0, Value s1, bool stable) {
	if ((s0.type == Value::ARRAY and s1.isUnknown() and s1.type == Value::ARRAY)
		or (s0.type == Value::STRUCT and s1.isUnknown() and s1.type == Value::STRUCT)) {
		for (size_t i = 0; i < s0.arr.size() and i < s1.arr.size(); i++) {
			localAssign(s0.arr[i], s1.arr[i], stable);
		}
		// TODO(edward.bingham) bounds checking
		return;
	}

	if (not s1.isUndef() and not s1.isUnknown() and not sameData(s0, s1)) {
		s0 = stable ? s1 : Value::X();
	}
}

void remoteAssign(Value &s0, Value s1, bool stable) {
	if ((s0.type == Value::ARRAY and s1.isUnknown() and s1.type == Value::ARRAY)
		or (s0.type == Value::STRUCT and s1.isUnknown() and s1.type == Value::STRUCT)) {
		for (size_t i = 0; i < s0.arr.size() and i < s1.arr.size(); i++) {
			remoteAssign(s0.arr[i], s1.arr[i], stable);
		}
		// TODO(edward.bingham) bounds checking
		return;
	}

	if (not s1.isUndef()
		and not s1.isUnknown()
		and not sameData(s0, s1)) {
		s0 = stable and not s1.isUnstable() ? Value::U() : Value::X();
	}
}

bool vacuousAssign(Value v0, Value v1, bool stable) {
	if (v1.isUndef()) {
		return true;
	}

	if (v1.isUnknown()) {
		// U scalars carry no drive, but U containers can hold sparse writes.
		if (v1.type == Value::ARRAY or v1.type == Value::STRUCT) {
			for (size_t i = 0; i < v1.arr.size(); ++i) {
				bool present = v0.type == v1.type and i < v0.arr.size();
				if (not vacuousAssign(present ? v0.arr[i] : Value::undef(), v1.arr[i], stable)) {
					return false;
				}
			}
		}
		return true;
	}
	return stable and not v0.isUndef() and sameData(v0, v1);
}

}
