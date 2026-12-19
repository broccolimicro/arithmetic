#pragma once

#include <common/mapping.h>
#include <common/net.h>

#include "state.h"

namespace arithmetic {

class ConstOperationSet;

struct Operand {
	// Used by "type"
	enum Type {
		UNDEF  = -1,
		CONST  = 0,
		VAR    = 1,
		EXPR   = 2,
	};

	Operand(Value v = Value());
	Operand(bool bval);
	Operand(int64_t ival);
	Operand(int ival);
	Operand(double rval);
	Operand(string sval);
	~Operand();

	Type type;

	// Constant payload. Only VAR caches the checked signature here.
	Value cnst;

	// used for VAR and EXPR
	size_t index;

	bool isUndef() const;
	bool isConst() const;
	bool isExpr() const;
	bool isVar() const;

	ValRef get(const State &values=State(), const vector<ValRef> &expressions=vector<ValRef>()) const;
	Value getConst(vector<Value> expressions=vector<Value>()) const;
	// EXPR requires the containing graph. Constants and variables can be read directly.
	Signature signature(ConstOperationSet operations) const;
	Signature signature() const;
	// Only variables cache signatures. Binding a constant changes its identity.
	void cacheSignature(const Signature &signature);
	Signature getSignature(const vector<Signature> &variables={}, const vector<Signature> &expressions={}) const;
	void set(State &values, vector<ValRef> &expressions, ValRef v) const;

	// Undefined
	static Operand undef();

	// Constants
	static Operand X(Value::ValType type=Value::WIRE);
	static Operand U(Value::ValType type=Value::WIRE);
	static Operand gnd(Value::ValType type=Value::WIRE);
	static Operand vdd();
	static Operand boolOf(bool bval);
	static Operand intOf(int64_t ival);
	static Operand realOf(double rval);
	static Operand arrOf(vector<Value> arr);
	static Operand structOf(string type, vector<Value> arr);
	static Operand stringOf(string sval);
	static Operand labelOf(string tag);

	static Operand exprOf(size_t index);
	Operand &offsetExpr(int off);

	static Operand varOf(size_t index);
	Operand &renumberVars(const Mapping<size_t> &m);
	Operand &renumberVars(const Mapping<int> &m);
	Operand &renumberExprs(const Mapping<size_t> &m);
	Operand &renumberExprs(const Mapping<int> &m);

	std::string to_string(bool debug=false, ucs::ConstNetlist nets=ucs::ConstNetlist()) const;
};

ostream &operator<<(ostream &os, Operand o);

bool operator==(Operand o0, Operand o1);
bool operator!=(Operand o0, Operand o1);
bool operator<(Operand o0, Operand o1); // does not differentiate constants

}
