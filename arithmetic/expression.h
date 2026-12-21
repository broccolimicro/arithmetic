#pragma once

#include <common/standard.h>

#include "state.h"

#include "operation_set.h"
#include "rewrite.h"

namespace arithmetic {

// The Expression is a tree of operations stored in an array.
// 0. a+b
// 1. operations[0]*3
// 2. x*y
// 3. operations[1]+operations[2]
struct Expression {
	Expression(Operand top = Operand::undef());
	Expression(int func, vector<Operand> args);
	Expression(int func, vector<Expression> args);
	Expression(const State &state);
	Expression(const Region &region);
	~Expression();

	SimpleOperationSet sub;
	Operand top;

	static Expression undef();
	static Expression X(Value::ValType type=Value::WIRE);
	static Expression U(Value::ValType type=Value::WIRE);
	static Expression gnd(Value::ValType type=Value::WIRE);
	static Expression vdd();
	static Expression boolOf(bool bval);
	static Expression intOf(int64_t ival);
	static Expression realOf(double rval);
	static Expression arrOf(vector<Value> arr);
	static Expression structOf(string type, vector<Value> arr);
	static Expression stringOf(string sval);
	static Expression varOf(size_t index);
	static Expression labelOf(string tag);

	vector<Operand> exprIndex() const;
	const Operation *getExpr(size_t index) const;
	bool setExpr(Operation o);
	Operand pushExpr(Operation o);
	bool eraseExpr(size_t index);
	Mapping<size_t> appendExpr(ConstOperationSet expr);

	void clear();
	// For typed expressions run checkTypes first. See docs/rewriting.md.
	void tidy(TypeSet types=TypeSet(), bool requireConcrete=false);
	Expression &minimize(RuleSet rules=RuleSet(), Minimizer minimizer=nullptr);
	Expression minimized(RuleSet rules=RuleSet(), Minimizer minimizer=nullptr) const;
	size_t size() const;

	Operand append(Expression arg);
	vector<Operand> append(vector<Expression> arg);
	Expression &push(int func, vector<Operand> args, size_t numParams=0);

	bool isUndef() const;
	bool isNull() const;
	bool isConstant(TypeSet types=TypeSet()) const;
	bool isValid() const;
	bool isNeutral() const;
	bool isWire() const;

	bool isMember() const;
	Expression popMember();

	Expression &renumberVars(const Mapping<size_t> &m);
	Expression &renumberVars(const Mapping<int> &m);

	string to_string(bool debug=false, ucs::ConstNetlist symbols=ucs::ConstNetlist()) const;

	Expression operator()(Expression idx) const;
	Expression operator()(Expression start, Expression length) const;
	Expression operator()(Operand idx) const;
	Expression operator()(Operand start, Operand length) const;
	Expression operator()(Operand start, Expression length) const;
	Expression operator()(Expression start, Operand length) const;

	Expression &substitute(const Mapping<Operand> &m);
	Expression &substitute(std::vector<size_t> from, std::vector<Expression> to);
	Expression &substituteConst(Expression to);
};

bool areSame(Expression e0, Expression e1);

ostream &operator<<(ostream &os, Expression e);

Expression operator~(Expression e);
Expression operator-(Expression e);
Expression ident(Expression e);
Expression digit(Expression data, Expression position);
Expression sync(Expression data, Expression dependency);
Expression isValid(Expression e);
Expression isTrue(Expression e);
Expression isNegative(Expression e);
Expression operator!(Expression e);
Expression inv(Expression e);
Expression operator|(Expression e0, Expression e1);
Expression operator&(Expression e0, Expression e1);
Expression operator^(Expression e0, Expression e1);
Expression booleanXor(Expression e0, Expression e1);
Expression operator==(Expression e0, Expression e1);
Expression operator!=(Expression e0, Expression e1);
Expression operator<(Expression e0, Expression e1);
Expression operator>(Expression e0, Expression e1);
Expression operator<=(Expression e0, Expression e1);
Expression operator>=(Expression e0, Expression e1);
Expression operator<<(Expression e0, Expression e1);
Expression operator>>(Expression e0, Expression e1);
Expression operator+(Expression e0, Expression e1);
Expression operator-(Expression e0, Expression e1);
Expression operator*(Expression e0, Expression e1);
Expression operator/(Expression e0, Expression e1);
Expression operator%(Expression e0, Expression e1);
Expression operator&&(Expression e0, Expression e1);
Expression operator||(Expression e0, Expression e1);

Expression operator|(Expression e0, Operand e1);
Expression operator&(Expression e0, Operand e1);
Expression operator^(Expression e0, Operand e1);
Expression booleanXor(Expression e0, Operand e1);
Expression operator==(Expression e0, Operand e1);
Expression operator!=(Expression e0, Operand e1);
Expression operator<(Expression e0, Operand e1);
Expression operator>(Expression e0, Operand e1);
Expression operator<=(Expression e0, Operand e1);
Expression operator>=(Expression e0, Operand e1);
Expression operator<<(Expression e0, Operand e1);
Expression operator>>(Expression e0, Operand e1);
Expression operator+(Expression e0, Operand e1);
Expression operator-(Expression e0, Operand e1);
Expression operator*(Expression e0, Operand e1);
Expression operator/(Expression e0, Operand e1);
Expression operator%(Expression e0, Operand e1);
Expression operator&&(Expression e0, Operand e1);
Expression operator||(Expression e0, Operand e1);

Expression operator|(Operand e0, Expression e1);
Expression operator&(Operand e0, Expression e1);
Expression operator^(Operand e0, Expression e1);
Expression booleanXor(Operand e0, Expression e1);
Expression operator==(Operand e0, Expression e1);
Expression operator!=(Operand e0, Expression e1);
Expression operator<(Operand e0, Expression e1);
Expression operator>(Operand e0, Expression e1);
Expression operator<=(Operand e0, Expression e1);
Expression operator>=(Operand e0, Expression e1);
Expression operator<<(Operand e0, Expression e1);
Expression operator>>(Operand e0, Expression e1);
Expression operator+(Operand e0, Expression e1);
Expression operator-(Operand e0, Expression e1);
Expression operator*(Operand e0, Expression e1);
Expression operator/(Operand e0, Expression e1);
Expression operator%(Operand e0, Expression e1);
Expression operator&&(Operand e0, Expression e1);
Expression operator||(Operand e0, Expression e1);

// Used to create elastic rewrite rules for commutative operators
Expression booleanOr(Expression e0);
Expression booleanAnd(Expression e0);
Expression booleanXor(Expression e0);
Expression wireOr(Expression e0);
Expression wireAnd(Expression e0);
Expression wireXor(Expression e0);
Expression add(Expression e0);
Expression mult(Expression e0);

Expression array(Expression elementType, vector<Expression> elements);
Expression array(vector<Expression> args); // Parser form, element type first.
Expression booleanOr(vector<Expression> e0);
Expression booleanAnd(vector<Expression> e0);
Expression booleanXor(vector<Expression> e0);
Expression wireOr(vector<Expression> e0);
Expression wireAnd(vector<Expression> e0);
Expression wireXor(vector<Expression> e0);
Expression add(vector<Expression> e0);
Expression mult(vector<Expression> e0);

Expression memberCall(Expression recv, string funcName, vector<Expression> args, vector<Expression> params={});
Expression memberCall(string funcName, vector<Expression> args, vector<Expression> params={});
Expression call(Expression target, vector<Expression> args, vector<Expression> params={});
Expression call(string funcName, vector<Expression> args, vector<Expression> params={});
Expression invoke(Expression target, vector<Expression> params);
Expression cast(string typeName, Expression source, vector<Expression> params={});
Expression construct(vector<Expression> args);
Expression construct(string typeName, vector<Expression> args);
Expression construct(Expression type, vector<Expression> args);
Expression member(Expression e0, string memberName);
Expression member(Expression e0, int64_t position);

int passesGuard(const State &encoding, const State &global, const Expression &guard, State *total);
Expression weakestGuard(const Expression &guard, const Expression &exclude);
vector<int> passesConstraint(const Region &r0, const Expression &mutex);

}
