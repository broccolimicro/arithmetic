#include "expression.h"
#include "state.h"
#include "rewrite.h"
#include "template.h"

#include <sstream>
#include <array>
#include <common/standard.h>
#include <common/text.h>

namespace arithmetic
{

index_vector<Operator> Operation::operators;

Operand::Operand(Value v) {
	Operation::loadOperators();
	type = CONST;
	cnst = v;
}

Operand::Operand(bool bval) {
	Operation::loadOperators();
	type = CONST;
	cnst = Value::boolOf(bval);
}

Operand::Operand(int64_t ival) {
	Operation::loadOperators();
	type = CONST;
	cnst = Value::intOf(ival);
}

Operand::Operand(int ival) {
	Operation::loadOperators();
	type = CONST;
	cnst = Value::intOf(ival);
}

Operand::Operand(double rval) {
	Operation::loadOperators();
	type = CONST;
	cnst = Value::realOf(rval);
}

Operand::Operand(string sval) {
	Operation::loadOperators();
	type = CONST;
	cnst = Value::stringOf(sval);
}

Operand::~Operand() {
}

bool Operand::isUndef() const {
	return type < 0;
}

bool Operand::isConst() const {
	return type == CONST;
}

bool Operand::isExpr() const {
	return type == EXPR;
}

bool Operand::isVar() const {
	return type == VAR;
}

ValRef Operand::get(State values, vector<ValRef> expressions) const {
	switch (type)
	{
	case CONST:
		return cnst;
	case VAR:
		if (index < values.size()) {
			return ValRef(values[index], index);
		} else {
			return ValRef(Value::undef(), index);
		}
	case EXPR:
		if (index < expressions.size()) {
			return expressions[index];
		} else {
			printf("error: expression not defined %d/%d\n", (int)index, (int)expressions.size());
		}
		return Value::X();
	default:
	return Value::X();
	}
}

Value Operand::getConst(vector<Value> expressions) const {
	switch (type)
	{
	case CONST:
		return cnst;
	case VAR:
		printf("error: variable found in constexpr %d\n", (int)index);
		return Value::X();
	case EXPR:
		if (index < expressions.size()) {
			return expressions[index];
		} else {
			printf("error: expression not defined %d/%d\n", (int)index, (int)expressions.size());
		}
		return Value::X();
	default:
	return Value::X();
	}
}

Signature Operand::signature() const {
	// Unbound literals keep their implicit kind so checking preserves constant identity.
	if (isConst() and cnst.signature.empty() and (cnst.type == Value::INT or cnst.type == Value::REAL
			or cnst.type == Value::BOOL or cnst.type == Value::WIRE)) {
		return scalarLiteral(cnst);
	}
	return cnst.signature;
}

Signature Operand::getSignature(const vector<Signature> &variables, const vector<Signature> &expressions) const {
	switch (type) {
	case CONST:
		if (cnst.type == Value::STRUCT and (cnst.sval.empty() or cnst.signature.empty())) {
			internal("", "expected a resolved named structure", __FILE__, __LINE__);
			return Signature(Signature::UNKNOWN);
		}
		if (cnst.isUnresolvedIdentity()) {
			internal("", "unresolved identifier '" + cnst.sval + "'", __FILE__, __LINE__);
			return Signature(Signature::UNKNOWN);
		}
		if (not cnst.signature.empty()) {
			return cnst.signature;
		}
		return scalarLiteral(cnst);
	case VAR:
		if (index >= variables.size()) {
			internal("", "missing variable UID " + std::to_string(index), __FILE__, __LINE__);
		} else if (variables[index].empty() or variables[index].isUnconstrained()) {
			internal("", "expected a resolved signature for variable UID " + std::to_string(index), __FILE__, __LINE__);
		} else {
			return variables[index];
		}
		break;
	case EXPR:
		if (index < expressions.size()) {
			// Propagate a failed operation without repeating its diagnostic.
			return expressions[index];
		}
		internal("", "missing expression signature at index " + std::to_string(index), __FILE__, __LINE__);
		break;
	default:
		internal("", "cannot infer the type of an undefined operand", __FILE__, __LINE__);
	}
	return Signature(Signature::UNKNOWN);
}

void Operand::set(State &values, vector<ValRef> &expressions, ValRef v) const {
	if (isExpr()) {
		if (index < expressions.size()) {
			expressions[index] = v;
		} else {
			printf("error: Expression index '%lu' out of bounds '%lu'\n", index, expressions.size());
		}
	} else if (isVar()) {
		values.set(index, v.val);
	} else {
		printf("internal:%s:%d: operand %s not writeable\n", __FILE__, __LINE__, ::to_string(*this).c_str());
	}
}

Operand Operand::undef() {
	Operand result;
	result.type = UNDEF;
	result.index = 0;
	return result;
}

Operand Operand::X(Value::ValType type) {
	return Operand(Value::X(type));
}

Operand Operand::U(Value::ValType type) {
	return Operand(Value::U(type));
}

Operand Operand::gnd(Value::ValType type) {
	return Operand(Value::gnd(type));
}

Operand Operand::vdd() {
	return Operand(Value::vdd());
}

Operand Operand::boolOf(bool bval) {
	return Operand(Value::boolOf(bval));
}

Operand Operand::intOf(int64_t ival) {
	return Operand(Value::intOf(ival));
}

Operand Operand::realOf(double rval) {
	return Operand(Value::realOf(rval));
}

Operand Operand::arrOf(vector<Value> arr) {
	return Operand(Value::arrOf(arr));
}

Operand Operand::structOf(string type, vector<Value> arr) {
	return Operand(Value::structOf(type, arr));
}

Operand Operand::stringOf(string sval) {
	return Operand(Value::stringOf(sval));
}

Operand Operand::labelOf(string tag) {
	return Operand(Value::labelOf(tag));
}

Operand Operand::exprOf(size_t index) {
	Operand result;
	result.type = EXPR;
	result.index = index;
	return result;
}

Operand &Operand::offsetExpr(int off) {
	if (isExpr()) {
		index += off;
	}
	return *this;
}

Operand Operand::varOf(size_t index) {
	Operand result;
	result.type = VAR;
	result.index = index;
	return result;
}

Operand &Operand::applyVars(const Mapping<size_t> &m) {
	if (isVar()) {
		index = m.map(index);
		if (index == m.undef) {
			type = UNDEF;
			cnst.signature = Signature(Signature::UNKNOWN);
		}
	}
	return *this;
}

Operand &Operand::applyExprs(const Mapping<size_t> &m) {
	if (isExpr()) {
		index = m.map(index);
		if (index == m.undef) {
			type = UNDEF;
			cnst.signature = Signature(Signature::UNKNOWN);
		}
	}
	return *this;
}

Operand &Operand::applyVars(const Mapping<int> &m) {
	if (isVar()) {
		index = m.map(index);
		if ((int)index == m.undef) {
			type = UNDEF;
			cnst.signature = Signature(Signature::UNKNOWN);
		}
	}
	return *this;
}

Operand &Operand::applyExprs(const Mapping<int> &m) {
	if (isExpr()) {
		index = m.map(index);
		if ((int)index == m.undef) {
			type = UNDEF;
			cnst.signature = Signature(Signature::UNKNOWN);
		}
	}
	return *this;
}

std::string Operand::to_string(bool debug, ucs::ConstNetlist nets) const {
	if (isConst()) {
		return cnst.to_string(debug);
	} else if (isVar()) {
		if (nets.empty()) {
			return "v" + ::to_string(index);
		}
		if (debug) {
			return "v:" + nets.netAt(index);
		}
		return nets.netAt(index);
	} else if (isExpr()) {
		return "e" + ::to_string(index);
	}
	return "undef";
}

ostream &operator<<(ostream &os, Operand o) {
	os << o.to_string();
	return os;
}

bool operator==(Operand o0, Operand o1) {
	return o0.type == o1.type and (
		(o0.isConst() and areSame(o0.cnst, o1.cnst))
		or ((o0.isVar() or o0.isExpr()) and o0.index == o1.index)
		or o0.isUndef());
}

bool operator!=(Operand o0, Operand o1) {
	return not (o0 == o1);
}

bool operator<(Operand o0, Operand o1) {
	return o0.type < o1.type or (o0.type == o1.type
		and (o0.isVar() or o0.isExpr())
		and o0.index < o1.index);
}

Operator::Operator() {
	commutative = false;
	reflexive = true;
}

Operator::Operator(string prefix, string trigger, string infix, string postfix, uint8_t flags) {
	this->prefix = prefix;
	this->trigger = trigger;
	this->infix = infix;
	this->postfix = postfix;
	this->commutative = (flags & COMMUTATIVE) != 0;
	this->reflexive = (flags & REFLEXIVE) != 0;
	this->structured = (flags & STRUCTURED) != 0;
}

Operator::~Operator() {
}

bool Operator::is(string prefix, string trigger, string infix, string postfix) const {
	return this->prefix == prefix and this->trigger == trigger and this->infix == infix and this->postfix == postfix;
}

string Operator::to_string() const {
	string result = prefix + "a";
	if (not trigger.empty()) {
		result += trigger + "b";
	}
	if (not infix.empty()) {
		result += infix + (trigger.empty() ? "b" : "c");
	}
	result += postfix;
	return result;
}

ostream &operator<<(ostream &os, const Operator &o) {
	os << o.to_string();
	return os;
}

bool operator==(Operator o0, Operator o1) {
	return o0.prefix == o1.prefix and o0.trigger == o1.trigger and o0.infix == o1.infix and o0.postfix == o1.postfix;
}

bool operator!=(Operator o0, Operator o1) {
	return not (o0 == o1);
}

Operation::Operation() {
	exprIndex = std::numeric_limits<size_t>::max();
	func = (OpType)IDENTITY;
}

Operation::Operation(int func, vector<Operand> args, size_t exprIndex) {
	this->exprIndex = exprIndex;
	set(func, args);
}

Operation::Operation(Operand arg, size_t exprIndex) {
	this->exprIndex = exprIndex;
	set(IDENTITY, {arg});
}

Operation::~Operation() {
}

Operation Operation::undef(size_t exprIndex) {
	return Operation(Operation::UNDEF, vector<Operand>(), exprIndex);
}

void Operation::set(Operation::OpType index, Operator op) {
	operators.emplace_at(index, op);
}

void Operation::loadOperators() {
	// DESIGN(edward.bingham) wire and boolean operations have been switched
	// to be consistent with HSE and boolean logic expressions

	// DESIGN(edward.bingham) order of these operations matters for the propagate function!

	// DESIGN(edward.bingham) Channel receive will not be used as an operator in
	// the expression engine. Channel actions should be decomposed into their
	// appropriate protocols while expanding the CHP.

	if (Operation::operators.count() == 0) {
		//printf("loading operators\n");

		set(OpType::VALIDITY, Operator("valid(", "", "", ")"));
		set(OpType::WIRE_NOT, Operator("~", "", "", ""));
		set(OpType::WIRE_OR, Operator("", "", "|", "", Operator::COMMUTATIVE));
		set(OpType::WIRE_AND, Operator("", "", "&", "", Operator::COMMUTATIVE));
		set(OpType::WIRE_XOR, Operator("", "", "^", "", Operator::COMMUTATIVE));

		set(OpType::TRUTHINESS, Operator("true(", "", "", ")"));
		set(OpType::BOOLEAN_NOT, Operator("!", "", "", ""));
		set(OpType::BOOLEAN_OR, Operator("", "", "||", "", Operator::COMMUTATIVE));
		set(OpType::BOOLEAN_AND, Operator("", "", "&&", "", Operator::COMMUTATIVE));
		set(OpType::BOOLEAN_XOR, Operator("", "", "^^", "", Operator::COMMUTATIVE));

		set(OpType::EQUAL, Operator("", "", "==", ""));
		set(OpType::NOT_EQUAL, Operator("", "", "!=", ""));
		set(OpType::LESS, Operator("", "", "<", ""));
		set(OpType::GREATER, Operator("", "", ">", ""));
		set(OpType::LESS_EQUAL, Operator("", "", "<=", ""));
		set(OpType::GREATER_EQUAL, Operator("", "", ">=", ""));
		set(OpType::NEGATIVE, Operator("ltz(", "", "", ")"));
		set(OpType::TERNARY, Operator("", "?", ":", "", Operator::STRUCTURED));

		set(OpType::IDENTITY, Operator("+", "", "", "", Operator::REFLEXIVE));
		set(OpType::NEGATION, Operator("-", "", "", ""));
		set(OpType::INVERSE, Operator("inv(", "", "", ")"));

		set(OpType::SHIFT_LEFT, Operator("", "", "<<", ""));
		set(OpType::SHIFT_RIGHT, Operator("", "", ">>", ""));
		set(OpType::ADD, Operator("", "", "+", "", Operator::COMMUTATIVE));
		set(OpType::SUBTRACT, Operator("", "", "-", ""));
		set(OpType::MULTIPLY, Operator("", "", "*", "", Operator::COMMUTATIVE));
		set(OpType::INTDIV, Operator("", "", "/", ""));
		set(OpType::INTMOD, Operator("", "", "%", ""));

		set(OpType::MEMBER_CALL, Operator("", "(", ",", ")", Operator::STRUCTURED));
		set(OpType::CALL, Operator("", "(", ",", ")", Operator::STRUCTURED));
		set(OpType::CAST, Operator("(", ")", ",", "", Operator::STRUCTURED));

		set(OpType::TYPED_ARRAY, Operator("[", "", ",", "]", Operator::STRUCTURED));
		set(OpType::LEGACY_ARRAY, Operator("[", "", ",", "]", Operator::STRUCTURED));
		set(OpType::INDEX, Operator("", "[", ":", "]", Operator::STRUCTURED));

		set(OpType::STRUCT, Operator("", "{", ",", "}", Operator::STRUCTURED));
		set(OpType::MEMBER, Operator("", ".", "", ""));
	
		set(OpType::INVOKE, Operator("", "<", ",", ">", Operator::STRUCTURED));

		//printf("loaded %d operators\n", (int)Operation::operators.size());
	}
}

/*pair<Type, double> Operation::funcCost(int func, vector<Type> args) {
	// If I have two fixed-point inputs, then the offset determines the
	// complexity of the operator because it can affect the overlap of the two
	// inputs. Again, because encodings may not be base-2, the offset may not be
	// an integer.

	int i;
	Type result(0.0, 0.0, 0.0);
	double cost = 0.0;
	std::array<double, 2> ovr;
	if (func == Operation::WIRE_NOT) { // wire not (!) -- rotate digit for non-base-2
		result = args[0];
		result.delay += 1.0;
		cost = args[0].width;
		return {result, cost};
	} else if (func == Operation::IDENTITY) { // identity
		result = args[0];
		cost = 0.0;
		return {result, cost};
	} else if (func == Operation::NEGATION) { // negation (-)
		result = args[0];
		result.delay += args[0].width;
		cost = args[0].width;
		return {result, cost};
	} else if (func == Operation::NEGATIVE) {
		result = Type(0.0, 0.0, 0.0);
		cost = 0.0;
		return {result, cost};
	} else if (func == Operation::INVERSE) { // 1/x
		// TODO(edward.bingham) I'm really not sure about this
		result = Type(1.0/args[0].coeff, args[0].width, args[0].delay + args[0].width);
		cost = args[0].width*args[0].width;
		return {result, cost};
	} else if (func == Operation::VALIDITY
		or func == Operation::BOOLEAN_NOT) { // boolean not (~)
		result = Type(0.0, 0.0, log2(args[0].width));
		cost = args[0].width;
		return {result, cost};
	} else if (func == Operation::WIRE_OR) { // wire or (||) -- max of digit for non-base-2
		result = args[0];
		for (i = 1; i < (int)args.size(); i++) {
			ovr = overlap(result, args[i]);
			cost += ovr[0];
			result.width = ovr[1];
			if (args[i].coeff < result.coeff) {
				result.coeff = args[i].coeff;
			}
			result.delay = max(result.delay, args[i].delay);
		}
		result.delay += (double)args.size() - 1.0;
		return {result, cost};
	} else if (func == Operation::WIRE_AND) { // wire and (&&)
		result = args[0];
		for (i = 1; i < (int)args.size(); i++) {
			ovr = overlap(result, args[i]);
			result.width = ovr[0];
			if (args[i].coeff > result.coeff) {
				result.coeff = args[i].coeff;
			}
			result.delay = max(result.delay, args[i].delay);
		}
		result.delay += (double)args.size() - 1.0;
		cost = result.width*(double)(args.size()-1);
		return {result, cost};
	} else if (func == Operation::EQUAL
		or func == Operation::NOT_EQUAL) { // inequality (!=)
		result = Type(0.0, 0.0, 0.0);
		ovr = overlap(args[0], args[1]);
		result.delay = max(args[0].delay, args[1].delay) + log2(ovr[1]);
		cost = ovr[1];
		return {result, cost};
	} else if (func == Operation::LESS
		or func == Operation::GREATER
		or func == Operation::LESS_EQUAL
		or func == Operation::GREATER_EQUAL) { // ">=";
		result = Type(0.0, 0.0, 0.0);
		ovr = overlap(args[0], args[1]);
		result.delay = max(args[0].delay, args[1].delay) + ovr[1];
		cost = ovr[1];
		return {result, cost};
	} else if (func == Operation::SHIFT_LEFT) { // shift left  "<<" (arithmetic/logical based on type?)
		result = Type(args[0].coeff*pow(2.0, args[1].coeff),
		              args[0].width + args[1].coeff*pow(2.0, args[1].width) - args[1].coeff,
									max(args[0].delay, args[1].delay)+args[1].width);
		cost = args[0].width*args[1].width;
		return {result, cost};
	} else if (func == Operation::SHIFT_RIGHT) { // shift right ">>" (arithmetic/logical based on type?)
		result = Type(args[0].coeff/pow(2.0, args[1].coeff*pow(2.0, args[1].width)),
		              args[0].width + args[1].coeff*pow(2.0, args[1].width) - args[1].coeff,
									max(args[0].delay, args[1].delay)+args[1].width);
		cost = args[0].width*args[1].width;
		return {result, cost};
	} else if (func == Operation::ADD or func == Operation::SUBTRACT) { // subtraction "-"
		// TODO(edward.bingham) I should really keep track of overlapping intervals
		// here and then the critical path is the total overlap at the bit with
		// maximum overlap. If there are multiple bits with the same maximum
		// overlap, then we use the least significant one. Then we look at the
		// location of the first overlap relative to the width of the final result
		// and add that in for the carry chain. Complexity is dependent upon the
		// wallace/dadda tree used to implement the reduction along with the ripple
		// carry or carry look-ahead used to implement the final sum.
		result = args[0];
		cost = 0.0;
		for (i = 1; i < (int)args.size(); i++) {
			ovr = overlap(result, args[i]);
			if (ovr[0] > 0.0) {
				cost += ovr[0];
			}

			result.width = ovr[1];
			if (args[i].coeff < result.coeff) {
				result.coeff = args[i].coeff;
			}
			result.delay = max(result.delay, args[i].delay);
		}
		result.delay += (double)args.size() + result.width;
		return {result, cost};
	} else if (func == Operation::MULTIPLY) { // multiply "*"
		// TODO(edward.bingham) This assumes a set of N sequental multiplications.
		// Doing so completely ignores multiplication trees and bit-level
		// parallelism. It's likely going to make iterative multiplication look
		// more expensive than it really is.
		result = args[0];
		cost = 0.0;
		for (i = 1; i < (int)args.size(); i++) {
			cost += result.width*args[i].width;
			result.width += args[i].width;
			result.coeff *= args[i].coeff;
			result.delay = max(result.delay, args[i].delay);
		}
		result.delay += result.width;
		return {result, cost};
	} else if (func == Operation::INTDIV or func == Operation::INTMOD) { // modulus "%"
		// TODO(edward.bingham) I'm really not sure about this
		result = args[0];
		cost = 0.0;
		for (i = 1; i < (int)args.size(); i++) {
			cost += result.width*args[i].width;
			result.delay = max(result.delay, args[i].delay) + result.width*args[i].width;
			result.coeff /= args[i].coeff;
		}
		return {result, cost};
	} else if (func == Operation::TERNARY) { // ternary operator "a ? b : c"
		ovr = overlap(args[1], args[2]);
		result.coeff = min(args[1].coeff, args[2].coeff);
		result.width = ovr[1];
		result.delay = max(max(args[0].delay, args[1].delay), args[2].delay) + 1.0;
		cost = ovr[1];
		return {result, cost};
	} else if (func == Operation::BOOLEAN_AND
		or func == Operation::BOOLEAN_OR
		or func == Operation::BOOLEAN_XOR) { // boolean AND "&"
		result = Type(0.0, 0.0, args[0].delay);
		for (i = 1; i < (int)args.size(); i++) {
			result.delay = max(result.delay, args[i].delay);
		}
		cost = 0.0;
		return {result, cost};
	} else if (func == Operation::ARRAY) { // array ","
		// TODO(edward.bingham) we need to create a way to handle arrayed types
		result = args[0];
		for (i = 1; i < (int)args.size(); i++) {
			result.delay = max(result.delay, args[i].delay);
		}
		result.bounds.push_back((int)args.size());
		cost = 0.0;
		return {result, cost};
	} else if (func == Operation::INDEX) { // index "."
		// Need to select the appropriate type from the array
		// but we can compute cost
		result = args[0];
		result.bounds.pop_back();
		result.delay = max(result.delay, args[1].delay)+1.0;
		cost = pow(2.0, args[1].width);
		return {result, cost};
	}
	return {result, cost};
}*/

void Operation::set(int func, vector<Operand> args) {
	this->func = (OpType)func;
	numParams = 0;
	this->operands = args;
}

bool Operation::isCommutative() const {
	if (func >= 0 and func < (int)Operation::operators.size()) {
		return Operation::operators[func].commutative;
	}
	return false;
}

bool Operation::isReflexive() const {
	if (func >= 0 and func < (int)Operation::operators.size()) {
		return Operation::operators[func].reflexive;
	}
	return true;
}

bool Operation::isStructured() const {
	if (func >= 0 and func < (int)Operation::operators.size()) {
		return Operation::operators[func].structured;
	}
	return false;
}

bool Operation::isCall() const {
	return func == CALL or func == MEMBER_CALL;
}

bool Operation::isConstructor() const {
	return func == CAST and numParams == 0 and operands.size() == 3
		and operands.front().cnst.type == Value::TYPE;
}

bool Operation::isIntrinsicCast() const {
	return func == CAST and numParams == 0 and operands.size() == 2
		and operands.front().cnst.type == Value::TYPE;
}

size_t Operation::argumentOffset() const {
	if (isConstructor()) {
		return 2;
	}
	return isCall() or func == CAST ? 1 + numParams : 0;
}

int Operation::termId() const {
	if (numParams != 0 or operands.empty() or (not isCall() and not isConstructor())) {
		return -1;
	}
	const Operand &target = operands[argumentOffset() - 1];
	if (not target.isConst() or target.cnst.type != Value::TERM
			or target.cnst.signature.kind != Signature::TERM or target.cnst.signature.empty()) {
		return -1;
	}
	return target.cnst.signature.id;
}

bool Operation::canFoldInvocation() const {
	if (operands.empty() or not operands.front().isConst()) {
		return false;
	}
	// The target supplies the lookup name. Only its arguments must already be resolved.
	const Value &target = operands.front().cnst;
	if (target.type != Value::TYPE and target.type != Value::STRUCT) {
		return false;
	}
	return all_of(next(operands.begin()), operands.end(), [](const Operand &arg) {
		return arg.isConst() and arg.cnst.isConcreteParameter();
	});
}

bool Operation::hasUnresolvedIdentity() const {
	for (const Operand &arg : operands) {
		if (arg.isConst() and arg.cnst.hasUnresolvedIdentity()) {
			return true;
		}
	}
	return false;
}

bool Operation::isUndef() const {
	return func == Operation::UNDEF;
}

Signature Operation::getSignature(int func, vector<Signature> args, TypeSet types) {
	string name;
	switch (func) {
	case IDENTITY: name = "identity"; break;
	case VALIDITY: name = "validity"; break;
	case WIRE_NOT: name = "wire NOT"; break;
	case BOOLEAN_NOT: name = "Boolean NOT"; break;
	case NEGATIVE: name = "sign test"; break;
	case NEGATION: name = "negation"; break;
	}
	if (not name.empty() and args.size() != 1u) {
		internal("", name + " expects one operand, found " + std::to_string(args.size()), __FILE__, __LINE__);
		return Signature(Signature::UNKNOWN);
	}
	for (const Signature &arg : args) {
		// A failed operand already reported its diagnostic.
		if (arg.empty()) {
			return Signature(Signature::UNKNOWN);
		}
	}
	switch (func) {
	case IDENTITY:
		return ident(args.front());
	case VALIDITY:
		return isValid(args.front(), types);
	case WIRE_NOT:
		return wireNot(args.front(), types);
	case WIRE_AND:
		return wireAnd(std::move(args), types);
	case WIRE_OR:
		return wireOr(std::move(args), types);
	case WIRE_XOR:
		return wireXor(std::move(args), types);
	case BOOLEAN_NOT:
		return booleanNot(args.front(), types);
	case NEGATIVE:
		return isNegative(args.front(), types);
	case LESS:
	case LESS_EQUAL:
	case GREATER:
	case GREATER_EQUAL:
		if (args.size() != 2) {
			internal("", "ordering expects two operands", __FILE__, __LINE__);
			return Signature(Signature::UNKNOWN);
		}
		return ordering(args[0], args[1], types);
	case BOOLEAN_AND:
		return booleanAnd(std::move(args), types);
	case BOOLEAN_OR:
		return booleanOr(std::move(args), types);
	case BOOLEAN_XOR:
		return booleanXor(std::move(args), types);
	case TERNARY:
		if (args.size() != 3) {
			internal("", "ternary selection expects three operands", __FILE__, __LINE__);
			return Signature(Signature::UNKNOWN);
		}
		return arithmetic::ternary(args[0], args[1], args[2], types);
	case EQUAL:
	case NOT_EQUAL:
		if (args.size() != 2) {
			internal("", "equality comparison expects two operands", __FILE__, __LINE__);
			return Signature(Signature::UNKNOWN);
		}
		return func == EQUAL ? arithmetic::equal(args[0], args[1], types) : notEqual(args[0], args[1], types);
	case NEGATION:
		return negation(args.front(), types);
	case ADD:
		return arithmetic::add(args, types);
	case SUBTRACT:
		return arithmetic::subtract(args, types);
	case MULTIPLY:
		return arithmetic::multiply(args, types);
	case INTDIV:
	case INTMOD: {
		if (args.size() != 2) {
			internal("", "invalid operand count for constant arithmetic", __FILE__, __LINE__);
			return Signature(Signature::UNKNOWN);
		}
		for (const Signature &arg : args) {
			if (not arg.isUnconstrained() or not arg.isNumeric() or not arg.isScalar()) {
				error("", "constant arithmetic requires numeric scalar constants", __FILE__, __LINE__);
				return Signature(Signature::UNKNOWN);
			}
			if (arg.kind != args.front().kind) {
				error("", "mixing integer and real operands requires an explicit cast", __FILE__, __LINE__);
				return Signature(Signature::UNKNOWN);
			}
		}
		if (func == INTMOD and args.front().kind != Signature::INTEGER) {
			error("", "modulo requires integer constants", __FILE__, __LINE__);
			return Signature(Signature::UNKNOWN);
		}
		return args.front();
	}
	}
	internal("", "signature inference is not implemented for operation " + std::to_string(func), __FILE__, __LINE__);
	return Signature(Signature::UNKNOWN);
}

Signature Operation::getSignature(const vector<Signature> &variables, const vector<Signature> &expressions, TypeSet types) const {
	vector<Signature> args;
	args.reserve(operands.size());
	for (const Operand &operand : operands) {
		args.push_back(operand.getSignature(variables, expressions));
	}
	return Operation::getSignature(func, std::move(args), types);
}

static Value intrinsicCast(const Value &target, Value source) {
	if (target.type == Value::TYPE) {
		const Signature &sig = target.signature;
		if (sig.kind == Signature::BOOL) {
			return boolOf(source);
		}
		if (sig.kind == Signature::WIRE) {
			return wireOf(source);
		}
		if (sig.isNumeric()) {
			// Keep valid numeric inputs at source precision until quantization.
			if (not source.isValid() or (source.type != Value::INT and source.type != Value::REAL)) {
				source = sig.kind == Signature::INTEGER ? intOf(source) : realOf(source);
			}
			return convertNumeric(source, sig);
		}
		internal("", "expected a built-in signature for intrinsic cast", __FILE__, __LINE__);
		return Value::undef();
	}
	// Only legacy, unchecked LABEL operands carry no signature.
	return cast(target.sval, source);
}

static bool validCall(const Value *target, bool missingReceiver, bool missingCaller) {
	if (target == nullptr or target->type != Value::TERM or target->signature.kind != Signature::TERM
		or target->signature.empty()) {
		internal("", "expected a resolved term before call evaluation", __FILE__, __LINE__);
		return false;
	}
	if (missingReceiver or missingCaller) {
		internal("", missingReceiver ? "missing member call receiver" : "missing caller for " + target->sval,
			__FILE__, __LINE__);
		return false;
	}
	return true;
}

// Preserve the branch layout without exposing data from an unselected branch.
static void propagateCondition(Value &result, Value::StateType state) {
	result.state = state;
	for (Value &item : result.arr) {
		propagateCondition(item, state);
	}
}

static Value evaluateNegative(const Value &input) {
	return input < (input.type == Value::REAL ? Value::realOf(0) : Value::intOf(0));
}

static Value evaluateTernary(const Value &condition, const Value &whenTrue, const Value &whenFalse) {
	if (condition.isValid()) {
		return condition.isTrue() ? whenTrue : whenFalse;
	}
	Value result = whenTrue;
	propagateCondition(result, condition.state);
	return result;
}

ValRef Operation::evaluate(int func, vector<ValRef> args, TypeSet types, Caller caller) {
	if (func == Operation::VALIDITY) {
		if (args.size() != 1u) {
			printf("internal:%s:%d: validity operator expected 1 operand, found %zu\n", __FILE__, __LINE__, args.size());
			return Value::X();
		}
		return isValid(args[0].val);
	} else if (func == Operation::WIRE_NOT) {
		if (args.size() != 1u) {
			printf("internal:%s:%d: wire not (~) operator expected 1 operand, found %zu\n", __FILE__, __LINE__, args.size());
			return Value::X();
		}
		return ~args[0].val;
	} else if (func == Operation::WIRE_OR) {
		if (args.empty()) {
			printf("internal:%s:%d: function %d requires operands\n", __FILE__, __LINE__, func);
			return Value::X();
		}
		if (args.size() == 1u) {
			return wireOf(args[0].val);
		}
		Value result = args[0].val;
		for (size_t i = 1u; i < args.size(); i++) {
			result = result | args[i].val;
		}
		return result;
	} else if (func == Operation::WIRE_AND) {
		if (args.empty()) {
			printf("internal:%s:%d: function %d requires operands\n", __FILE__, __LINE__, func);
			return Value::X();
		}
		if (args.size() == 1u) {
			return wireOf(args[0].val);
		}
		Value result = args[0].val;
		for (size_t i = 1u; i < args.size(); i++) {
			result = result & args[i].val;
		}
		return result;
	} else if (func == Operation::WIRE_XOR) {
		if (args.empty()) {
			printf("internal:%s:%d: function %d requires operands\n", __FILE__, __LINE__, func);
			return Value::X();
		}
		if (args.size() == 1u) {
			return wireOf(args[0].val);
		}
		Value result = args[0].val;
		for (size_t i = 1u; i < args.size(); i++) {
			result = result ^ args[i].val;
		}
		return result;
	} else if (func == Operation::TRUTHINESS) {
		if (args.size() != 1u) {
			printf("internal:%s:%d: truthiness operator expected 1 operand, found %zu\n", __FILE__, __LINE__, args.size());
			return Value::X();
		}
		return isTrue(args[0].val);
	} else if (func == Operation::BOOLEAN_NOT) {
		if (args.size() != 1u) {
			printf("internal:%s:%d: boolean not operator expected 1 operand, found %zu\n", __FILE__, __LINE__, args.size());
			return Value::X();
		}
		return !args[0].val;
	} else if (func == Operation::BOOLEAN_OR) {
		if (args.empty()) {
			printf("internal:%s:%d: function %d requires operands\n", __FILE__, __LINE__, func);
			return Value::X();
		}
 		if (args.size() == 1u) {
			return boolOf(args[0].val);
		}
		Value result = args[0].val;
		for (size_t i = 1u; i < args.size(); i++) {
			result = result or args[i].val;
		}
		return result;
	} else if (func == Operation::BOOLEAN_AND) {
		if (args.empty()) {
			printf("internal:%s:%d: function %d requires operands\n", __FILE__, __LINE__, func);
			return Value::X();
		}
 		if (args.size() == 1u) {
			return boolOf(args[0].val);
		}
		Value result = args[0].val;
		for (size_t i = 1u; i < args.size(); i++) {
			result = result and args[i].val;
		}
		return result;
	} else if (func == Operation::BOOLEAN_XOR) {
		if (args.empty()) {
			printf("internal:%s:%d: function %d requires operands\n", __FILE__, __LINE__, func);
			return Value::X();
		}
 		if (args.size() == 1u) {
			return boolOf(args[0].val);
		}
		Value result = args[0].val;
		for (size_t i = 1u; i < args.size(); i++) {
			result = (result and !args[i].val) or (!result and args[i].val);
		}
		return result;
	} else if (func == Operation::EQUAL) {
		if (args.empty() or args.size() > 2u) {
			printf("internal:%s:%d: function %d expected 1 or 2 operands, found %zu\n", __FILE__, __LINE__, func, args.size());
			return Value::X();
		}
		if (args.size() == 1u) {
			return args[0];
		}
		return (args[0].val == args[1].val);
	} else if (func == Operation::NOT_EQUAL) {
		if (args.empty() or args.size() > 2u) {
			printf("internal:%s:%d: function %d expected 1 or 2 operands, found %zu\n", __FILE__, __LINE__, func, args.size());
			return Value::X();
		}
		if (args.size() == 1u) {
			return args[0];
		}
		return (args[0].val != args[1].val);
	} else if (func == Operation::LESS) {
		if (args.empty() or args.size() > 2u) {
			printf("internal:%s:%d: function %d expected 1 or 2 operands, found %zu\n", __FILE__, __LINE__, func, args.size());
			return Value::X();
		}
		if (args.size() == 1u) {
			return args[0];
		}
		return (args[0].val <  args[1].val);
	} else if (func == Operation::GREATER) {
		if (args.empty() or args.size() > 2u) {
			printf("internal:%s:%d: function %d expected 1 or 2 operands, found %zu\n", __FILE__, __LINE__, func, args.size());
			return Value::X();
		}
		if (args.size() == 1u) {
			return args[0];
		}
		return (args[0].val >  args[1].val);
	} else if (func == Operation::LESS_EQUAL) {
		if (args.empty() or args.size() > 2u) {
			printf("internal:%s:%d: function %d expected 1 or 2 operands, found %zu\n", __FILE__, __LINE__, func, args.size());
			return Value::X();
		}
		if (args.size() == 1u) {
			return args[0];
		}
		return (args[0].val <= args[1].val);
	} else if (func == Operation::GREATER_EQUAL) {
		if (args.empty() or args.size() > 2u) {
			printf("internal:%s:%d: function %d expected 1 or 2 operands, found %zu\n", __FILE__, __LINE__, func, args.size());
			return Value::X();
		}
		if (args.size() == 1u) {
			return args[0];
		}
		return (args[0].val >= args[1].val);
	} else if (func == Operation::NEGATIVE) {
		if (args.size() != 1u) {
			printf("internal:%s:%d: function %d expected 1 operand, found %zu\n", __FILE__, __LINE__, func, args.size());
			return Value::X();
		}
		return evaluateNegative(args[0].val);
	} else if (func == Operation::TERNARY) { // ternary operator
		if (args.empty() or args.size() > 3u) {
			printf("internal:%s:%d: function %d expected 1 to 3 operands, found %zu\n", __FILE__, __LINE__, func, args.size());
			return Value::X();
		}
		if (args.size() == 1u) {
			return args[0];
		} else if (args.size() == 2u) {
			args.push_back(Value::X());
		}
		return evaluateTernary(args[0].val, args[1].val, args[2].val);
	} else if (func == Operation::IDENTITY) {
		if (args.size() != 1u) {
			printf("internal:%s:%d: identity (+) operator expected 1 operand, found %zu\n", __FILE__, __LINE__, args.size());
			return Value::X();
		}
		return args[0];
	} else if (func == Operation::NEGATION) {
		if (args.size() != 1u) {
			printf("internal:%s:%d: negation (-) operator expected 1 operand, found %zu\n", __FILE__, __LINE__, args.size());
			return Value::X();
		}
		return -args[0].val;
	} else if (func == Operation::INVERSE) {
		if (args.size() != 1u) {
			printf("internal:%s:%d: inverse (1/x) operator expected 1 operand, found %zu\n", __FILE__, __LINE__, args.size());
			return Value::X();
		}
		return inv(args[0].val);
	} else if (func == Operation::SHIFT_LEFT) {
		if (args.empty() or args.size() > 2u) {
			printf("internal:%s:%d: function %d expected 1 or 2 operands, found %zu\n", __FILE__, __LINE__, func, args.size());
			return Value::X();
		}
		if (args.size() == 1u) {
			return args[0];
		}
		return (args[0].val << args[1].val);
	} else if (func == Operation::SHIFT_RIGHT) {
		if (args.empty() or args.size() > 2u) {
			printf("internal:%s:%d: function %d expected 1 or 2 operands, found %zu\n", __FILE__, __LINE__, func, args.size());
			return Value::X();
		}
		if (args.size() == 1u) {
			return args[0];
		}
		return (args[0].val >> args[1].val);
	} else if (func == Operation::ADD) {
		if (args.empty()) {
			printf("internal:%s:%d: function %d requires operands\n", __FILE__, __LINE__, func);
			return Value::X();
		}
 		if (args.size() == 1u) {
			return args[0];
		}
		Value result = args[0].val;
		for (size_t i = 1u; i < args.size(); i++) {
			result = result + args[i].val;
		}
		return result;
	} else if (func == Operation::SUBTRACT) {
		if (args.empty()) {
			printf("internal:%s:%d: function %d requires operands\n", __FILE__, __LINE__, func);
			return Value::X();
		}
		if (args.size() == 1u) {
			return args[0];
		}
		Value result = args[0].val;
		for (size_t i = 1u; i < args.size(); i++) {
			result = result - args[i].val;
		}
		return result;
	} else if (func == Operation::MULTIPLY) {
		if (args.empty()) {
			printf("internal:%s:%d: function %d requires operands\n", __FILE__, __LINE__, func);
			return Value::X();
		}
 		if (args.size() == 1u) {
			return args[0];
		}
		Value result = args[0].val;
		for (size_t i = 1u; i < args.size(); i++) {
			result = result * args[i].val;
		}
		return result;
	} else if (func == Operation::INTDIV) {
		if (args.empty() or args.size() > 2u) {
			printf("internal:%s:%d: function %d expected 1 or 2 operands, found %zu\n", __FILE__, __LINE__, func, args.size());
			return Value::X();
		}
		if (args.size() == 1u) {
			return args[0];
		}
		return (args[0].val /  args[1].val);
	} else if (func == Operation::INTMOD) {
		if (args.empty() or args.size() > 2u) {
			printf("internal:%s:%d: function %d expected 1 or 2 operands, found %zu\n", __FILE__, __LINE__, func, args.size());
			return Value::X();
		}
		if (args.size() == 1u) {
			return args[0];
		}
		return (args[0].val %  args[1].val);
	} else if (func == Operation::CALL or func == Operation::MEMBER_CALL) {
		const Value *target = args.empty() ? nullptr : &args.front().val;
		if (not validCall(target, func == Operation::MEMBER_CALL and args.size() < 2, caller.empty())) {
			return Value::undef();
		}
		int termId = target->signature.id;
		args.erase(args.begin());
		return caller.evaluateCall(termId, std::move(args));
	} else if (func == Operation::CAST) {
		if (args.size() == 3 and args[0].val.type == Value::TYPE) {
			return Operation::evaluate(CALL, {args[1], args[2]}, types, caller);
		}
		if (args.size() != 2u) {
			printf("internal:%s:%d: cast ((type)val) operator expected two operands, found %zu\n", __FILE__, __LINE__, args.size());
			return Value::X();
		}

		if (args[0].val.type == Value::LABEL or args[0].val.type == Value::TYPE) {
			return intrinsicCast(args[0].val, args[1].val);
		} else {
			printf("internal:%s:%d: cast ((type)val) operator expected type, found %s\n", __FILE__, __LINE__, ::to_string(args[0].val).c_str());
			return Value::X();
		}
	} else if (func == Operation::LEGACY_ARRAY or func == Operation::TYPED_ARRAY) {
		vector<Value> values;
		values.reserve(args.size());
		for (const auto &arg : args) {
			values.push_back(arg.val);
		}
		return Operation::evaluateConstExpr(func, values);
	} else if (func == Operation::INDEX) {
		if (args.size() == 2) {
			return index(args[0], args[1].val);
		} else if (args.size() == 3) {
			return index(args[0], args[1].val, args[2].val);
		}
		printf("internal:%s:%d: index operator expected 2 or 3 operands, found %zu\n", __FILE__, __LINE__, args.size());
		return Value::X();
	} else if (func == Operation::STRUCT) { // concat arrays
		if (args.empty()) {
			printf("internal:%s:%d: struct ({}) operator expected type name\n", __FILE__, __LINE__);
			return Value::X();
		}
		if (args[0].val.type != Value::LABEL) {
			printf("internal:%s:%d: struct ({}) operator expected string name, found %s\n", __FILE__, __LINE__, ::to_string(args[0].val).c_str());
			return Value::X();
		}
		vector<Value> arr;
		for (size_t i = 1; i < args.size(); i++) {
			arr.push_back(args[i].val);
		}
		return Value::structOf(args[0].val.sval, arr);
	} else if (func == Operation::MEMBER) {
		if (args.size() != 2u) {
			printf("internal:%s:%d: '.' operator expects 2 arguments, found %zu\n", __FILE__, __LINE__, args.size());
			return Value::X();
		} else if (args[1].val.type != Value::LABEL) {
			printf("internal:%s:%d: '.' operator expected string name, found %s\n", __FILE__, __LINE__, ::to_string(args[1].val).c_str());
			return Value::X();
		}

		return member(args[0], args[1].val);
	} else if (func == Operation::INVOKE) {
		if (args.empty()) {
			internal("", "template operator expects at least 1 argument, found none", __FILE__, __LINE__);
			return Value::X();
		}

		if (not types.empty()) {
			vector<Value> params;
			for (size_t i = 1; i < args.size(); i++) {
				params.push_back(args[i].val);
			}
			return invoke(args[0].val, params, types);
		}
	}
	printf("internal:%s:%d: function %d with %d args not implemented\n", __FILE__, __LINE__, func, (int)args.size());
	return Value::X();
}

ValRef Operation::evaluate(State values, vector<ValRef> expressions, TypeSet types, Caller caller) const {
	if (numParams != 0) {
		internal("", "call still has template parameters during evaluation", __FILE__, __LINE__);
		return Value::undef();
	}
	vector<ValRef> args;
	args.reserve(operands.size());
	for (int i = 0; i < (int)operands.size(); i++) {
		args.push_back(operands[i].get(values, expressions));
	}

	return Operation::evaluate(func, args, types, caller);
}

Value Operation::evaluateConstExpr(int func, vector<Value> args, TypeSet types, CallerConstExpr caller) {
	if (func == Operation::VALIDITY) {
		if (args.size() != 1u) {
			printf("internal:%s:%d: validity operator expected 1 operand, found %zu\n", __FILE__, __LINE__, args.size());
			return Value::X();
		}
		return isValid(args[0]);
	} else if (func == Operation::WIRE_NOT) {
		if (args.size() != 1u) {
			printf("internal:%s:%d: wire not (~) operator expected 1 operand, found %zu\n", __FILE__, __LINE__, args.size());
			return Value::X();
		}
		return ~args[0];
	} else if (func == Operation::WIRE_OR) {
		if (args.empty()) {
			printf("internal:%s:%d: function %d requires operands\n", __FILE__, __LINE__, func);
			return Value::X();
		}
		if (args.size() == 1u) {
			return wireOf(args[0]);
		}
		Value result = args[0];
		for (size_t i = 1u; i < args.size(); i++) {
			result = result | args[i];
		}
		return result;
	} else if (func == Operation::WIRE_AND) {
		if (args.empty()) {
			printf("internal:%s:%d: function %d requires operands\n", __FILE__, __LINE__, func);
			return Value::X();
		}
		if (args.size() == 1u) {
			return wireOf(args[0]);
		}
		Value result = args[0];
		for (size_t i = 1u; i < args.size(); i++) {
			result = result & args[i];
		}
		return result;
	} else if (func == Operation::WIRE_XOR) {
		if (args.empty()) {
			printf("internal:%s:%d: function %d requires operands\n", __FILE__, __LINE__, func);
			return Value::X();
		}
		if (args.size() == 1u) {
			return wireOf(args[0]);
		}
		Value result = args[0];
		for (size_t i = 1u; i < args.size(); i++) {
			result = result ^ args[i];
		}
		return result;
	} else if (func == Operation::TRUTHINESS) {
		if (args.size() != 1u) {
			printf("internal:%s:%d: truthiness operator expected 1 operand, found %zu\n", __FILE__, __LINE__, args.size());
			return Value::X();
		}
		return isTrue(args[0]);
	} else if (func == Operation::BOOLEAN_NOT) {
		if (args.size() != 1u) {
			printf("internal:%s:%d: boolean not operator expected 1 operand, found %zu\n", __FILE__, __LINE__, args.size());
			return Value::X();
		}
		return !args[0];
	} else if (func == Operation::BOOLEAN_OR) {
		if (args.empty()) {
			printf("internal:%s:%d: function %d requires operands\n", __FILE__, __LINE__, func);
			return Value::X();
		}
 		if (args.size() == 1u) {
			return boolOf(args[0]);
		}
		Value result = args[0];
		for (size_t i = 1u; i < args.size(); i++) {
			result = result or args[i];
		}
		return result;
	} else if (func == Operation::BOOLEAN_AND) {
		if (args.empty()) {
			printf("internal:%s:%d: function %d requires operands\n", __FILE__, __LINE__, func);
			return Value::X();
		}
 		if (args.size() == 1u) {
			return boolOf(args[0]);
		}
		Value result = args[0];
		for (size_t i = 1u; i < args.size(); i++) {
			result = result and args[i];
		}
		return result;
	} else if (func == Operation::BOOLEAN_XOR) {
		if (args.empty()) {
			printf("internal:%s:%d: function %d requires operands\n", __FILE__, __LINE__, func);
			return Value::X();
		}
 		if (args.size() == 1u) {
			return boolOf(args[0]);
		}
		Value result = args[0];
		for (size_t i = 1u; i < args.size(); i++) {
			result = (result and !args[i]) or (!result and args[i]);
		}
		return result;
	} else if (func == Operation::EQUAL) {
		if (args.empty() or args.size() > 2u) {
			printf("internal:%s:%d: function %d expected 1 or 2 operands, found %zu\n", __FILE__, __LINE__, func, args.size());
			return Value::X();
		}
		if (args.size() == 1u) {
			return args[0];
		}
		return (args[0] == args[1]);
	} else if (func == Operation::NOT_EQUAL) {
		if (args.empty() or args.size() > 2u) {
			printf("internal:%s:%d: function %d expected 1 or 2 operands, found %zu\n", __FILE__, __LINE__, func, args.size());
			return Value::X();
		}
		if (args.size() == 1u) {
			return args[0];
		}
		return (args[0] != args[1]);
	} else if (func == Operation::LESS) {
		if (args.empty() or args.size() > 2u) {
			printf("internal:%s:%d: function %d expected 1 or 2 operands, found %zu\n", __FILE__, __LINE__, func, args.size());
			return Value::X();
		}
		if (args.size() == 1u) {
			return args[0];
		}
		return (args[0] <  args[1]);
	} else if (func == Operation::GREATER) {
		if (args.empty() or args.size() > 2u) {
			printf("internal:%s:%d: function %d expected 1 or 2 operands, found %zu\n", __FILE__, __LINE__, func, args.size());
			return Value::X();
		}
		if (args.size() == 1u) {
			return args[0];
		}
		return (args[0] >  args[1]);
	} else if (func == Operation::LESS_EQUAL) {
		if (args.empty() or args.size() > 2u) {
			printf("internal:%s:%d: function %d expected 1 or 2 operands, found %zu\n", __FILE__, __LINE__, func, args.size());
			return Value::X();
		}
		if (args.size() == 1u) {
			return args[0];
		}
		return (args[0] <= args[1]);
	} else if (func == Operation::GREATER_EQUAL) {
		if (args.empty() or args.size() > 2u) {
			printf("internal:%s:%d: function %d expected 1 or 2 operands, found %zu\n", __FILE__, __LINE__, func, args.size());
			return Value::X();
		}
		if (args.size() == 1u) {
			return args[0];
		}
		return (args[0] >= args[1]);
	} else if (func == Operation::NEGATIVE) {
		if (args.size() != 1u) {
			printf("internal:%s:%d: function %d expected 1 operand, found %zu\n", __FILE__, __LINE__, func, args.size());
			return Value::X();
		}
		return evaluateNegative(args[0]);
	} else if (func == Operation::TERNARY) { // ternary operator
		if (args.empty() or args.size() > 3u) {
			printf("internal:%s:%d: function %d expected 1 to 3 operands, found %zu\n", __FILE__, __LINE__, func, args.size());
			return Value::X();
		}
		if (args.size() == 1u) {
			return args[0];
		} else if (args.size() == 2u) {
			args.push_back(Value::X());
		}
		return evaluateTernary(args[0], args[1], args[2]);
	} else if (func == Operation::IDENTITY) {
		if (args.size() != 1u) {
			printf("internal:%s:%d: identity (+) operator expected 1 operand, found %zu\n", __FILE__, __LINE__, args.size());
			return Value::X();
		}
		return args[0];
	} else if (func == Operation::NEGATION) {
		if (args.size() != 1u) {
			printf("internal:%s:%d: negation (-) operator expected 1 operand, found %zu\n", __FILE__, __LINE__, args.size());
			return Value::X();
		}
		return -args[0];
	} else if (func == Operation::INVERSE) {
		if (args.size() != 1u) {
			printf("internal:%s:%d: inverse (1/x) operator expected 1 operand, found %zu\n", __FILE__, __LINE__, args.size());
			return Value::X();
		}
		return inv(args[0]);
	} else if (func == Operation::SHIFT_LEFT) {
		if (args.empty() or args.size() > 2u) {
			printf("internal:%s:%d: function %d expected 1 or 2 operands, found %zu\n", __FILE__, __LINE__, func, args.size());
			return Value::X();
		}
		if (args.size() == 1u) {
			return args[0];
		}
		return (args[0] << args[1]);
	} else if (func == Operation::SHIFT_RIGHT) {
		if (args.empty() or args.size() > 2u) {
			printf("internal:%s:%d: function %d expected 1 or 2 operands, found %zu\n", __FILE__, __LINE__, func, args.size());
			return Value::X();
		}
		if (args.size() == 1u) {
			return args[0];
		}
		return (args[0] >> args[1]);
	} else if (func == Operation::ADD) {
		if (args.empty()) {
			printf("internal:%s:%d: function %d requires operands\n", __FILE__, __LINE__, func);
			return Value::X();
		}
 		if (args.size() == 1u) {
			return args[0];
		}
		Value result = args[0];
		for (size_t i = 1u; i < args.size(); i++) {
			result = result + args[i];
		}
		return result;
	} else if (func == Operation::SUBTRACT) {
		if (args.empty()) {
			printf("internal:%s:%d: function %d requires operands\n", __FILE__, __LINE__, func);
			return Value::X();
		}
		if (args.size() == 1u) {
			return args[0];
		}
		Value result = args[0];
		for (size_t i = 1u; i < args.size(); i++) {
			result = result - args[i];
		}
		return result;
	} else if (func == Operation::MULTIPLY) {
		if (args.empty()) {
			printf("internal:%s:%d: function %d requires operands\n", __FILE__, __LINE__, func);
			return Value::X();
		}
 		if (args.size() == 1u) {
			return args[0];
		}
		Value result = args[0];
		for (size_t i = 1u; i < args.size(); i++) {
			result = result * args[i];
		}
		return result;
	} else if (func == Operation::INTDIV) {
		if (args.empty() or args.size() > 2u) {
			printf("internal:%s:%d: function %d expected 1 or 2 operands, found %zu\n", __FILE__, __LINE__, func, args.size());
			return Value::X();
		}
		if (args.size() == 1u) {
			return args[0];
		}
		return (args[0] /  args[1]);
	} else if (func == Operation::INTMOD) {
		if (args.empty() or args.size() > 2u) {
			printf("internal:%s:%d: function %d expected 1 or 2 operands, found %zu\n", __FILE__, __LINE__, func, args.size());
			return Value::X();
		}
		if (args.size() == 1u) {
			return args[0];
		}
		return (args[0] %  args[1]);
	} else if (func == Operation::CALL or func == Operation::MEMBER_CALL) {
		const Value *target = args.empty() ? nullptr : &args.front();
		if (not validCall(target, func == Operation::MEMBER_CALL and args.size() < 2, caller.empty())) {
			return Value::undef();
		}
		int termId = target->signature.id;
		if (types.empty()) {
			internal("", "constant call requires a term registry", __FILE__, __LINE__);
			return Value::undef();
		}
		if (not types.isConstExpr(termId)) {
			error("", "term '" + target->sval + "' cannot be evaluated at compile time", __FILE__, __LINE__);
			return Value::undef();
		}
		args.erase(args.begin());
		return caller.evaluateCallConstExpr(termId, std::move(args));
	} else if (func == Operation::CAST) {
		if (args.size() == 3 and args[0].type == Value::TYPE) {
			return Operation::evaluateConstExpr(CALL, {args[1], args[2]}, types, caller);
		}
		if (args.size() != 2u) {
			printf("internal:%s:%d: cast ((type)val) operator expected two operands, found %zu\n", __FILE__, __LINE__, args.size());
			return Value::X();
		}

		if (args[0].type == Value::LABEL or args[0].type == Value::TYPE) {
			return intrinsicCast(args[0], args[1]);
		} else {
			printf("internal:%s:%d: cast ((type)val) operator expected type, found %s\n", __FILE__, __LINE__, ::to_string(args[0]).c_str());
			return Value::X();
		}
	} else if (func == Operation::TYPED_ARRAY) {
		if (args.empty() or args.front().type != Value::TYPE) {
			error("", "array construction requires an element type", __FILE__, __LINE__);
			return Value::undef();
		}
		return Value::arrOf(vector<Value>(args.begin() + 1, args.end()));
	} else if (func == Operation::LEGACY_ARRAY) {
		return Value::arrOf(args);
	} else if (func == Operation::INDEX) {
		if (args.size() == 2) {
			return index(args[0], args[1]);
		} else if (args.size() == 3) {
			return index(args[0], args[1], args[2]);
		}
		printf("internal:%s:%d: index operator expected 2 or 3 operands, found %zu\n", __FILE__, __LINE__, args.size());
		return Value::X();
	} else if (func == Operation::STRUCT) { // concat arrays
		if (args.empty()) {
			printf("internal:%s:%d: struct ({}) operator expected type name\n", __FILE__, __LINE__);
			return Value::X();
		}
		if (args[0].type != Value::LABEL) {
			printf("internal:%s:%d: struct ({}) operator expected type name, found %s\n", __FILE__, __LINE__, ::to_string(args[0]).c_str());
			return Value::X();
		}
		vector<Value> arr;
		for (size_t i = 1; i < args.size(); i++) {
			arr.push_back(args[i]);
		}
		return Value::structOf(args[0].sval, arr);
	} else if (func == Operation::MEMBER) {
		if (args.size() != 2u) {
			printf("internal:%s:%d: '.' operator expects 2 arguments, found %zu\n", __FILE__, __LINE__, args.size());
			return Value::X();
		} else if (args[1].type != Value::LABEL) {
			printf("internal:%s:%d: '.' operator expected string name, found %s\n", __FILE__, __LINE__, ::to_string(args[1]).c_str());
			return Value::X();
		}

		return member(args[0], args[1]);
	} else if (func == Operation::INVOKE) {
		if (args.empty()) {
			internal("", "template operator expects at least 1 argument, found none", __FILE__, __LINE__);
			return Value::X();
		}
		if (not types.empty()) {
			vector<Value> params;
			for (size_t i = 1; i < args.size(); i++) {
				params.push_back(args[i]);
			}
			return invoke(args[0], params, types);
		}
	}
	printf("internal:%s:%d: function %d not implemented\n", __FILE__, __LINE__, func);
	return Value::X();
}

Value Operation::evaluateConstExpr(vector<Value> expressions, TypeSet types, CallerConstExpr caller) const {
	if (numParams != 0) {
		internal("", "call still has template parameters during evaluation", __FILE__, __LINE__);
		return Value::undef();
	}
	vector<Value> args;
	args.reserve(operands.size());
	for (int i = 0; i < (int)operands.size(); i++) {
		args.push_back(operands[i].getConst(expressions));
	}

	return Operation::evaluateConstExpr(func, args, types, caller);
}

// only used in arithemtic::Expression::passesGuard at the moment for CHP sim
void Operation::propagate(State &result, const State &global, vector<ValRef> &expressions, const vector<ValRef> gexpressions, Value v) const {
	if (v.isValid() or v.isUnknown()) {
		if (func == Operation::WIRE_NOT) {
			if (operands[0].isVar() or operands[0].isExpr()) {
				Value v = operands[0].get(result, expressions).val;
				operands[0].set(result, expressions, Value::gnd(v.type));
			}
		} else if (func == Operation::WIRE_OR) {
			for (size_t i = 0; i < operands.size(); i++) {
				if (operands[i].isVar() or operands[i].isExpr()) {
					Value v0 = operands[i].get(global, gexpressions).val;
					if (v0.isValid()) {
						operands[i].set(result, expressions, v0);
					}
				}
			}
		} else {
			for (size_t i = 0; i < operands.size(); i++) {
				if (operands[i].isVar() or operands[i].isExpr()) {
					operands[i].set(result, expressions, operands[i].get(global, gexpressions).val);
				}
			}
		}
	} else if (v.isNeutral()) {
		if (func == Operation::WIRE_NOT) {
			if (operands[0].isVar() or operands[0].isExpr()) {
				operands[0].set(result, expressions, operands[0].get(global, gexpressions).val);
			}
		} else if (func == Operation::WIRE_OR or operands.size() == 1u) {
			for (size_t i = 0; i < operands.size(); i++) {
				if (operands[i].isVar() or operands[i].isExpr()) {
					Value v = operands[0].get(result, expressions).val;
					operands[i].set(result, expressions, Value::gnd(v.type));
				}
			}
		} else {
			for (size_t i = 0; i < operands.size(); i++) {
				if (operands[i].isVar() or operands[i].isExpr()) {
					Value v0 = operands[0].get(global, gexpressions).val;
					if (v0.isNeutral()) {
						operands[i].set(result, expressions, v0);
					}
				}
			}
		}
	} else {
		for (size_t i = 0; i < operands.size(); i++) {
			if (operands[i].isVar() or operands[i].isExpr()) {
				Value v = operands[0].get(result, expressions).val;
				operands[i].set(result, expressions, Value::U(v.type));
			}
		}
	}
}

Operation &Operation::applyVars(const Mapping<size_t> &m) {
	for (int i = 0; i < (int)operands.size(); i++) {
		operands[i].applyVars(m);
	}
	return *this;
}

Operation &Operation::applyExprs(const Mapping<size_t> &m) {
	for (int i = 0; i < (int)operands.size(); i++) {
		operands[i].applyExprs(m);
	}
	return *this;
}

Operation &Operation::applyVars(const Mapping<int> &m) {
	for (int i = 0; i < (int)operands.size(); i++) {
		operands[i].applyVars(m);
	}
	return *this;
}

Operation &Operation::applyExprs(const Mapping<int> &m) {
	for (int i = 0; i < (int)operands.size(); i++) {
		operands[i].applyExprs(m);
	}
	return *this;
}

Operation &Operation::apply(const Mapping<Operand> &m) {
	for (int i = 0; i < (int)operands.size(); i++) {
		if (operands[i].isVar() or operands[i].isExpr()) {
			operands[i] = m.map(operands[i]);
		}
	}
	return *this;
}

Operation Operation::extract(vector<size_t> idx, size_t exprIndex) {
	Operation result(func, {}, exprIndex);
	for (int i = (int)idx.size()-1; i >= 0; i--) {
		result.operands.push_back(operands[idx[i]]);
		if (i != 0) {
			operands.erase(operands.begin()+idx[i]);
		}
	}
	operands[idx[0]] = Operand::exprOf(exprIndex);
	return result;
}

Operation &Operation::offsetExpr(int off) {
	exprIndex += off;
	for (int i = 0; i < (int)operands.size(); i++) {
		operands[i].offsetExpr(off);
	}
	return *this;
}

Operand Operation::op() const {
	return Operand::exprOf(exprIndex);
}

void Operation::tidy() {
	if (isCommutative()) {
		// Move constants to the left hand side for evaluation
		// Order variables by index
		sort(operands.begin(), operands.end(),
			[](const Operand &a, const Operand &b) {
				return a.type < b.type or (a.type == b.type
					and a.isVar() and a.index < b.index);
			});
	}

	if (isStructured()) {
		return;
	}

	// merge adjacent constants from left to right as a result of operator precedence
	auto i = operands.begin();
	while (i != operands.end() and next(i) != operands.end()) {
		auto j = next(i);
		if (i->isConst() and j->isConst()) {
			*i = evaluate(func, {i->get(), j->get()}).val;
			operands.erase(j);
		} else if (i->isConst()
			and (func == Operation::BOOLEAN_OR
			or func == Operation::BOOLEAN_AND
			or func == Operation::BOOLEAN_XOR)
			and i->cnst.type != Value::BOOL) {
			i->cnst = cast(Value::BOOL, i->cnst);
			i++;
		} else if (i->isConst()
			and (func == Operation::WIRE_OR
			or func == Operation::WIRE_AND
			or func == Operation::WIRE_XOR)
			and i->cnst.type != Value::WIRE) {
			i->cnst = cast(Value::WIRE, i->cnst);
			i++;
		} else {
			i++;
		}
	}
}

string Operation::format(const vector<string> &args) const {
	Operator op;
	if (func >= 0 and func < (int)Operation::operators.size()) {
		op = Operation::operators[func];
	} else {
		op = Operation::operators[Operation::IDENTITY];
		printf("error: unrecognized operator\n");
	}

	string result = op.prefix;
	for (size_t i = 0; i < args.size(); i++) {
		if (i == 1 and isConstructor()) {
			continue; // The constructor ID is execution metadata.
		}
		result += args[i];
		if (i == 0 and numParams != 0) {
			result += "<";
		} else if (i == numParams and not op.trigger.empty()) {
			if (numParams != 0) {
				result += ">";
			}
			result += op.trigger;
		} else if (i+1 < args.size()) {
			result += op.infix;
		}
	}
	return result + op.postfix;
}

std::string Operation::to_string(bool debug, ucs::ConstNetlist nets) const {
	std::string result;
	result += "e" + ::to_string(exprIndex) + " = ";
	vector<string> args;
	for (const Operand &arg : operands) {
		args.push_back(arg.to_string(debug, nets));
	}
	result += format(args);
	result += "  (" + ::to_string(func) + ")";
	return result;
}


bool operator==(Operation o0, Operation o1) {
	if (o0.func != o1.func or o0.numParams != o1.numParams or
		o0.operands.size() != o1.operands.size()) {
		return false;
	}

	for (int j = 0; j < (int)o0.operands.size(); j++) {
		if (o0.operands[j] != o1.operands[j]) {
			return false;
		}
	}
	return true;
}

bool operator!=(Operation o0, Operation o1) {
	return not (o0 == o1);
}

ostream &operator<<(ostream &os, Operation o) {
	os << o.to_string();
	return os;
}

}
