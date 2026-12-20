#include "operation.h"

#include <algorithm>
#include <common/message.h>
#include <common/text.h>

namespace arithmetic
{

index_vector<Operator> Operation::operators;

Operator::Operator() {
	commutative = false;
	associative = false;
	reflexive = false;
	preservesReference = false;
}

Operator::Operator(string prefix, string trigger, string infix, string postfix, uint8_t flags) {
	this->prefix = prefix;
	this->trigger = trigger;
	this->infix = infix;
	this->postfix = postfix;
	this->commutative = (flags & COMMUTATIVE) != 0;
	this->associative = (flags & ASSOCIATIVE) != 0;
	this->reflexive = (flags & REFLEXIVE) != 0;
	this->preservesReference = (flags & PRESERVES_REFERENCE) != 0;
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

		const uint8_t reductionFlags = Operator::COMMUTATIVE | Operator::ASSOCIATIVE | Operator::REFLEXIVE;

		set(OpType::DIGIT, Operator("digit(", "", ",", ")", Operator::STRUCTURED));
		set(OpType::SYNC, Operator("sync(", "", ",", ")", Operator::STRUCTURED));
		set(OpType::VALIDITY, Operator("valid(", "", "", ")"));
		set(OpType::WIRE_NOT, Operator("~", "", "", ""));
		set(OpType::WIRE_OR, Operator("", "", "|", "", reductionFlags));
		set(OpType::WIRE_AND, Operator("", "", "&", "", reductionFlags));
		set(OpType::WIRE_XOR, Operator("", "", "^", "", reductionFlags));

		set(OpType::TRUTHINESS, Operator("true(", "", "", ")"));
		set(OpType::BOOLEAN_NOT, Operator("!", "", "", ""));
		set(OpType::BOOLEAN_OR, Operator("", "", "||", "", reductionFlags));
		set(OpType::BOOLEAN_AND, Operator("", "", "&&", "", reductionFlags));
		set(OpType::BOOLEAN_XOR, Operator("", "", "^^", "", reductionFlags));

		set(OpType::EQUAL, Operator("", "", "==", "", Operator::COMMUTATIVE));
		set(OpType::NOT_EQUAL, Operator("", "", "!=", "", Operator::COMMUTATIVE));
		set(OpType::LESS, Operator("", "", "<", ""));
		set(OpType::GREATER, Operator("", "", ">", ""));
		set(OpType::LESS_EQUAL, Operator("", "", "<=", ""));
		set(OpType::GREATER_EQUAL, Operator("", "", ">=", ""));
		set(OpType::NEGATIVE, Operator("ltz(", "", "", ")"));
		set(OpType::TERNARY, Operator("", "?", ":", "", Operator::STRUCTURED));

		set(OpType::IDENTITY, Operator("+", "", "", "", Operator::REFLEXIVE | Operator::PRESERVES_REFERENCE));
		set(OpType::NEGATION, Operator("-", "", "", ""));
		set(OpType::INVERSE, Operator("inv(", "", "", ")"));

		set(OpType::SHIFT_LEFT, Operator("", "", "<<", ""));
		set(OpType::SHIFT_RIGHT, Operator("", "", ">>", ""));
		set(OpType::ADD, Operator("", "", "+", "", reductionFlags));
		set(OpType::SUBTRACT, Operator("", "", "-", ""));
		set(OpType::MULTIPLY, Operator("", "", "*", "", reductionFlags));
		set(OpType::INTDIV, Operator("", "", "/", ""));
		set(OpType::INTMOD, Operator("", "", "%", ""));

		set(OpType::MEMBER_CALL, Operator("", "(", ",", ")", Operator::STRUCTURED));
		set(OpType::CALL, Operator("", "(", ",", ")", Operator::STRUCTURED));
		set(OpType::CAST, Operator("(", ")", ",", "", Operator::STRUCTURED));

		set(OpType::ARRAY, Operator("[", "", ",", "]", Operator::STRUCTURED));
		set(OpType::INDEX, Operator("", "[", ":", "]", Operator::STRUCTURED | Operator::PRESERVES_REFERENCE));

		set(OpType::STRUCT, Operator("", "{", ",", "}", Operator::STRUCTURED));
		set(OpType::MEMBER, Operator("", ".", "", "", Operator::PRESERVES_REFERENCE));
	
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
	} else if (func == Operation::DIGIT) {
		return {Type(1.0, 1.0, max(args[0].delay, args[1].delay) + args[1].width), args[0].width};
	} else if (func == Operation::SYNC) {
		result = args[0];
		result.delay = max(result.delay, args[1].delay) + 1.0;
		return {result, 1.0};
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
	signature = Signature(Signature::UNKNOWN);
	this->operands = args;
}

bool Operation::isCommutative() const {
	if (func >= 0 and func < (int)Operation::operators.size()) {
		return Operation::operators[func].commutative;
	}
	return false;
}

bool Operation::isAssociative() const {
	if (func >= 0 and func < (int)Operation::operators.size()) {
		return Operation::operators[func].associative;
	}
	return false;
}

bool Operation::isWireGate() const {
	return func == WIRE_OR or func == WIRE_AND or func == WIRE_XOR;
}

bool Operation::isReflexive() const {
	if (func >= 0 and func < (int)Operation::operators.size()) {
		return Operation::operators[func].reflexive;
	}
	return false;
}

bool Operation::preservesReference() const {
	return func >= 0 and func < (int)Operation::operators.size()
		and Operation::operators[func].preservesReference;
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

Signature Operation::resolveNumeric(Signature encoding, const vector<Signature> &args, TypeSet types) const {
	auto first = find_if(args.begin(), args.end(), [](const Signature &arg) { return arg.isConcrete(); });
	if (encoding.empty() or encoding.isConcrete() or first == args.end()) {
		return encoding;
	}

	bool reuse = signature.isConcrete() and signature.kind == encoding.kind and signature.isScalar();
	for (size_t i = 0; reuse and i < operands.size(); ++i) {
		if (operands[i].isVar() and operands[i].cnst.signature.id != args[i].id) {
			reuse = false;
		}
	}
	// Rechecking verifies the existing encoding. Narrowing is a separate optimization.
	if (reuse and signature.accommodates(encoding)) {
		return signature;
	}

	// Sorting may have moved the operand that originally selected the family.
	int family = reuse and isCommutative() ? signature.id : first->id;
	if (types.empty()) {
		internal("", "cannot resolve numeric result without a type registry", __FILE__, __LINE__);
		return Signature(Signature::UNKNOWN);
	}
	Signature result = types.resolveNumeric(family, encoding);
	if (result.empty()) {
		error("", "no numeric specialization for type " + std::to_string(family)
			+ " at width " + std::to_string(encoding.width), __FILE__, __LINE__);
		return result;
	}
	if (not result.isConcrete() or not result.isScalar() or result.kind != encoding.kind
			or result.width != encoding.width or result.offset != encoding.offset
			or result.radix != encoding.radix or result.isSigned != encoding.isSigned) {
		internal("", "registry returned an incompatible numeric result", __FILE__, __LINE__);
		return Signature(Signature::UNKNOWN);
	}
	return result;
}

Signature Operation::getSignature(int func, vector<Signature> args, TypeSet types) {
	return Operation(func, vector<Operand>{}).inferSignature(std::move(args), types);
}

Signature Operation::inferSignature(vector<Signature> args, TypeSet types, const NumericContext *context) const {
	string name;
	switch (func) {
	case IDENTITY: name = "identity"; break;
	case TRUTHINESS: name = "truthiness"; break;
	case INVERSE: name = "inverse"; break;
	case VALIDITY: name = "validity"; break;
	case WIRE_NOT: name = "wire NOT"; break;
	case BOOLEAN_NOT: name = "Boolean NOT"; break;
	case NEGATIVE: name = "sign test"; break;
	case NEGATION: name = "negation"; break;
	default: break;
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
	case TRUTHINESS:
		return isTrue(args.front(), types);
	case INVERSE:
		return resolveNumeric(arithmetic::inv(args.front()), args, types);
	case DIGIT: {
		if (args.size() != 2) {
			internal("", "digit expects two operands", __FILE__, __LINE__);
			return Signature(Signature::UNKNOWN);
		}
		if (not args[0].isConcrete() or not args[0].isScalar() or not args[0].hasNumericEncoding()) {
			error("", "digit requires a scalar with a concrete numeric encoding", __FILE__, __LINE__);
			return Signature(Signature::UNKNOWN);
		}
		if (args[1].kind != Signature::INTEGER or not args[1].isScalar()) {
			error("", "digit position must be a scalar integer", __FILE__, __LINE__);
			return Signature(Signature::UNKNOWN);
		}
		Signature result(Signature::INTEGER);
		result.width = 1;
		result.offset = 0;
		result.radix = args[0].radix;
		result.isSigned = false;
		return resolveNumeric(result, args, types);
	}
	case SYNC:
		if (args.size() != 2) {
			internal("", "sync expects two operands", __FILE__, __LINE__);
			return Signature(Signature::UNKNOWN);
		}
		return sync(args[0], args[1]);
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
		return resolveNumeric(arithmetic::negation(args.front()), args, types);
	case ADD:
		return resolveNumeric(arithmetic::add(args, context), args, types);
	case SUBTRACT:
		return resolveNumeric(arithmetic::subtract(args, context), args, types);
	case MULTIPLY:
		return resolveNumeric(arithmetic::multiply(args, context), args, types);
	case SHIFT_LEFT:
	case SHIFT_RIGHT:
		if (args.size() != 2) {
			internal("", "shift expects two operands", __FILE__, __LINE__);
		} else if (not args[0].isConcrete() or not args[0].isScalar()
				or not args[0].hasNumericEncoding()) {
			error("", "shift requires a scalar with a concrete numeric encoding", __FILE__, __LINE__);
		} else if (args[1].kind != Signature::INTEGER or not args[1].isScalar()) {
			error("", "shift count must be a scalar integer", __FILE__, __LINE__);
		} else {
			return args[0];
		}
		return Signature(Signature::UNKNOWN);
	case INTDIV:
		return resolveNumeric(arithmetic::divide(args, context), args, types);
	case INTMOD:
		return resolveNumeric(arithmetic::remainder(args, context), args, types);
	default: break;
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
	return inferSignature(std::move(args), types);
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

Operation &Operation::renumberVars(const Mapping<size_t> &m) {
	for (int i = 0; i < (int)operands.size(); i++) {
		operands[i].renumberVars(m);
	}
	return *this;
}

Operation &Operation::renumberExprs(const Mapping<size_t> &m) {
	for (int i = 0; i < (int)operands.size(); i++) {
		operands[i].renumberExprs(m);
	}
	return *this;
}

Operation &Operation::renumberVars(const Mapping<int> &m) {
	for (int i = 0; i < (int)operands.size(); i++) {
		operands[i].renumberVars(m);
	}
	return *this;
}

Operation &Operation::renumberExprs(const Mapping<int> &m) {
	for (int i = 0; i < (int)operands.size(); i++) {
		operands[i].renumberExprs(m);
	}
	return *this;
}

Operation &Operation::remapOperands(const Mapping<Operand> &m) {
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
	signature = Signature(Signature::UNKNOWN);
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

bool Operation::canFoldConstant(const Operand &arg) const {
	if (not arg.isConst()) {
		return false;
	}
	if (func == BOOLEAN_NOT or func == BOOLEAN_AND or func == BOOLEAN_OR or func == BOOLEAN_XOR) {
		return arg.cnst.type == Value::BOOL and isBooleanOperand(arg.signature(), signature);
	}
	return true;
}

void Operation::tidy() {
	if (isCommutative()) {
		// Move constants to the left hand side for evaluation
		// Order variables by UID and expression inputs by producer index.
		sort(operands.begin(), operands.end(),
			[](const Operand &a, const Operand &b) {
				return a.type < b.type or (a.type == b.type
					and (a.isVar() or a.isExpr()) and a.index < b.index);
			});
	}

	if (isStructured()) {
		return;
	}

	// A partial result has no encoding of its own. Keep the original
	// input encodings until the replacement is proven safe to recheck.
	if (signature.isNumeric() and signature.isConcrete()
			and any_of(operands.begin(), operands.end(), [](const Operand &arg) { return not arg.isConst(); })) {
		return;
	}

	const bool wireGate = isWireGate();
	// Folding past the leading constant prefix regroups a left fold.
	auto i = operands.begin();
	while (i != operands.end() and next(i) != operands.end()) {
		auto j = next(i);
		if ((i == operands.begin() or isAssociative()) and canFoldConstant(*i) and canFoldConstant(*j)) {
			vector<ValRef> args = {i->get(), j->get()};
			const Signature &lhs = args[0].val.signature;
			const Signature &rhs = args[1].val.signature;
			// Wire gates consume validity. Otherwise leave mixed literals for checkTypes.
			if (not wireGate and lhs.isUnconstrained() and rhs.isUnconstrained()
					and lhs.isNumeric() and rhs.isNumeric() and lhs.kind != rhs.kind) {
				++i;
				continue;
			}
			Value folded = evaluate(func, std::move(args)).val;
			if (folded.signature.isUnconstrained()) {
				folded.signature = Signature(Signature::UNKNOWN);
			}
			*i = folded;
			operands.erase(j);
		} else if (i->isConst() and wireGate and i->cnst.type != Value::WIRE) {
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


bool Operation::sameOperator(const Operation &other) const {
	if (func != other.func or numParams != other.numParams or operands.size() != other.operands.size()) {
		return false;
	}
	if (signature.empty() or other.signature.empty()) {
		return signature.empty() and other.signature.empty();
	}
	return signature == other.signature;
}

bool operator==(Operation o0, Operation o1) {
	if (not o0.sameOperator(o1)) {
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
