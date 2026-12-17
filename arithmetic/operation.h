#pragma once

#include <common/standard.h>
#include <common/mapping.h>
#include <common/index_vector.h>
#include <common/net.h>

#include "state.h"
#include "type.h"

namespace arithmetic {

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

	// Constant payload. VAR and EXPR cache only the checked signature here.
	Value cnst;

	// used for VAR and EXPR
	size_t index;

	bool isUndef() const;
	bool isConst() const;
	bool isExpr() const;
	bool isVar() const;

	ValRef get(State values=State(), vector<ValRef> expressions=vector<ValRef>()) const;
	Value getConst(vector<Value> expressions=vector<Value>()) const;
	Signature signature() const;
	// Only references cache signatures. Binding a constant changes its identity.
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
	Operand &applyVars(const Mapping<size_t> &m);
	Operand &applyVars(const Mapping<int> &m);
	Operand &applyExprs(const Mapping<size_t> &m);
	Operand &applyExprs(const Mapping<int> &m);

	std::string to_string(bool debug=false, ucs::ConstNetlist nets=ucs::ConstNetlist()) const;
};

ostream &operator<<(ostream &os, Operand o);

bool operator==(Operand o0, Operand o1);
bool operator!=(Operand o0, Operand o1);
bool operator<(Operand o0, Operand o1); // does not differentiate constants

struct Operator {
	Operator();
	Operator(string prefix, string trigger, string infix, string postfix, uint8_t flags=0);
	~Operator();

	enum Flags {
		COMMUTATIVE = 1,
		REFLEXIVE = 2,
		STRUCTURED = 4,
	};

	string prefix;
	string trigger;
	string infix;
	string postfix;

	bool commutative;
	bool reflexive;
	bool structured;

	bool is(string prefix, string trigger, string infix, string postfix) const;

	string to_string() const;
};

ostream &operator<<(ostream &os, const Operator &o);

bool operator==(Operator o0, Operator o1);
bool operator!=(Operator o0, Operator o1);

struct Operation {
	enum OpType : int {
		UNDEF = -1,

		// Wire operations
		VALIDITY,
		WIRE_NOT,
		WIRE_OR,
		WIRE_AND,
		WIRE_XOR,

		// Boolean operations
		TRUTHINESS,
		BOOLEAN_NOT,
		BOOLEAN_OR,
		BOOLEAN_AND,
		BOOLEAN_XOR,

		EQUAL,
		NOT_EQUAL,
		LESS,
		GREATER,
		LESS_EQUAL,
		GREATER_EQUAL,
		NEGATIVE,
		TERNARY,

		// Field operations
		IDENTITY,
		NEGATION,
		INVERSE,
		ADD,
		MULTIPLY,

		// Integer operations
		SHIFT_LEFT,
		SHIFT_RIGHT,
		SUBTRACT,
		INTDIV,
		INTMOD,

		// Type operations
		CALL,
		MEMBER_CALL,
		CAST,

		// Group operations
		LEGACY_ARRAY, // Raw grouping retained for existing graphs and Flow.
		ARRAY [[deprecated("Use arithmetic::array(elementType, elements) or Operation::TYPED_ARRAY with the element type first")]] = LEGACY_ARRAY,
		INDEX,

		STRUCT,
		MEMBER,

		INVOKE,
		TYPED_ARRAY, // Operand zero declares the element type. ARRAY groups raw values.
	};

	Operation();
	Operation(int func, vector<Operand> args, size_t exprIndex=std::numeric_limits<size_t>::max());
	Operation(Operand arg, size_t exprIndex=std::numeric_limits<size_t>::max());
	~Operation();

	static Operation undef(size_t exprIndex=std::numeric_limits<size_t>::max());

	static index_vector<Operator> operators;
	static void set(OpType, Operator op);
	static void loadOperators();

	OpType func;
	// CALL, MEMBER_CALL and CAST store template parameters immediately after the target.
	size_t numParams = 0;
	vector<Operand> operands;

	// The expression index to map this operation to
	size_t exprIndex;

	//static pair<Type, double> funcCost(int func, vector<Type> args);

	void set(int func, vector<Operand> args);
	bool isCommutative() const;
	bool isReflexive() const;
	bool isStructured() const;
	bool isCall() const;
	// Cast layout only. Resolution validates the target and constructor IDs.
	bool isConstructor() const;
	bool isIntrinsicCast() const;
	// First runtime operand, including a member receiver. Zero for other operations.
	size_t argumentOffset() const;
	// Selected call or constructor term, or -1 without a diagnostic.
	int termId() const;
	// For INVOKE, check operand readiness independently of registry availability.
	bool canFoldInvocation() const;
	bool hasUnresolvedIdentity() const;
	bool isUndef() const;

	static Signature getSignature(int func, vector<Signature> args, TypeSet types=TypeSet());
	Signature getSignature(const vector<Signature> &variables, const vector<Signature> &expressions, TypeSet types=TypeSet()) const;

	static ValRef evaluate(int func, vector<ValRef> args, TypeSet types=TypeSet(), Caller caller=Caller());
	ValRef evaluate(State values, vector<ValRef> expressions, TypeSet types=TypeSet(), Caller caller=Caller()) const;
	static Value evaluateConstExpr(int func, vector<Value> args, TypeSet types=TypeSet(), CallerConstExpr caller=CallerConstExpr());
	Value evaluateConstExpr(vector<Value> expressions, TypeSet types=TypeSet(), CallerConstExpr caller=CallerConstExpr()) const;

	void propagate(State &result, const State &global, vector<ValRef> &expressions, const vector<ValRef> gexpressions, Value v) const;
	Operation &applyVars(const Mapping<size_t> &m);
	Operation &applyVars(const Mapping<int> &m);
	Operation &applyExprs(const Mapping<size_t> &m);
	Operation &applyExprs(const Mapping<int> &m);
	Operation &apply(const Mapping<Operand> &m);
	Operation extract(vector<size_t> idx, size_t exprIndex=0);
	Operation &offsetExpr(int off);

	Operand op() const;

	void tidy();

	string format(const vector<string> &args) const;
	std::string to_string(bool debug=false, ucs::ConstNetlist nets=ucs::ConstNetlist()) const;
};

bool operator==(Operation o0, Operation o1);
bool operator!=(Operation o0, Operation o1);

ostream &operator<<(ostream &os, Operation o);

}
