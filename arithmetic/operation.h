#pragma once

#include <common/standard.h>
#include <common/index_vector.h>

#include "operand.h"
#include "type.h"

namespace arithmetic {

struct Operator {
	Operator();
	Operator(string prefix, string trigger, string infix, string postfix, uint8_t flags=0);
	~Operator();

	enum Flags {
		COMMUTATIVE = 1,
		REFLEXIVE = 2,
		STRUCTURED = 4,
		ASSOCIATIVE = 8,
		PRESERVES_REFERENCE = 16,
	};

	string prefix;
	string trigger;
	string infix;
	string postfix;

	bool commutative;
	bool associative;
	bool reflexive;
	bool preservesReference;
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
		CAST,

		// Group operations
		ARRAY, // Operand zero declares the element type.
		INDEX,

		STRUCT,
		MEMBER,

		INVOKE,
		SYNC,
		DIGIT,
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
	// CALL and CAST store template parameters immediately after the target.
	size_t numParams = 0;
	// Result type. Empty until checked.
	Signature signature{Signature::UNKNOWN};
	vector<Operand> operands;

	// The expression index to map this operation to
	size_t exprIndex;

	//static pair<Type, double> funcCost(int func, vector<Type> args);

	void set(int func, vector<Operand> args);
	// Compare operator, arity and result identity before comparing operands.
	bool sameOperator(const Operation &other) const;
	bool isCommutative() const;
	bool isAssociative() const;
	bool isWireGate() const;
	bool isReflexive() const;
	// Forward or refine the first operand’s storage location.
	bool preservesReference() const;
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
	// Local cleanup defers incompatible constants to the checker.
	bool canFoldConstant(const Operand &arg) const;
	bool hasUnresolvedIdentity() const;
	bool isUndef() const;

	static Signature getSignature(int func, vector<Signature> args, TypeSet types=TypeSet());
	Signature getSignature(const vector<Signature> &variables, const vector<Signature> &expressions, TypeSet types=TypeSet()) const;

	// Check a remapped copy against the original edges. Only commit staged
	// (operand index, target signature) casts after the whole operation succeeds.
	Signature checkOperands(ConstOperationSet operations, const Operation &original, const vector<Signature> &variables,
		const vector<Signature> &expressions, TypeSet types, vector<pair<size_t, Signature>> &casts, const vector<Range> &ranges={},
		bool *canFoldTerm=nullptr);
	void cacheInputs(const vector<Signature> &variables);

	static ValRef evaluate(int func, vector<ValRef> args, TypeSet types=TypeSet(), Caller caller=Caller(), const Signature &output=Signature(Signature::UNKNOWN));
	ValRef evaluate(const State &values, const vector<ValRef> &expressions, TypeSet types=TypeSet(), Caller caller=Caller()) const;
	static Value evaluateConstExpr(int func, vector<Value> args, TypeSet types=TypeSet(), CallerConstExpr caller=CallerConstExpr(), const Signature &output=Signature(Signature::UNKNOWN));
	Value evaluateConstExpr(vector<Value> expressions, TypeSet types=TypeSet(), CallerConstExpr caller=CallerConstExpr()) const;

	void propagate(State &result, vector<bool> &participating, const State &encoding, const State &global,
		const vector<ValRef> &expressions, const vector<ValRef> &gexpressions) const;
	Operation &renumberVars(const Mapping<size_t> &m);
	Operation &renumberVars(const Mapping<int> &m);
	Operation &renumberExprs(const Mapping<size_t> &m);
	Operation &renumberExprs(const Mapping<int> &m);
	Operation &remapOperands(const Mapping<Operand> &m);
	Operation extract(vector<size_t> idx, size_t exprIndex=0);
	Operation &offsetExpr(int off);

	Operand op() const;

	void tidy();

	string format(const vector<string> &args) const;
	std::string to_string(bool debug=false, ucs::ConstNetlist nets=ucs::ConstNetlist()) const;

private:
	Signature inferSignature(vector<Signature> args, TypeSet types, const NumericContext *context=nullptr) const;
	Signature resolveNumeric(Signature encoding, const vector<Signature> &args, TypeSet types) const;
	Signature resolveCall(ConstOperationSet operations, const Operation &original, const vector<Signature> &variables,
		const vector<Signature> &expressions, TypeSet types, TermSignature &term);
};

bool operator==(Operation o0, Operation o1);
bool operator!=(Operation o0, Operation o1);

ostream &operator<<(ostream &os, Operation o);

}
