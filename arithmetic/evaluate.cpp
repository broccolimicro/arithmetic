#include "evaluate.h"

#include "algorithm.h"
#include "template.h"

#include <common/message.h>
#include <common/text.h>

namespace arithmetic {

static bool validCastTarget(const Value *target, size_t count) {
	if ((count != 2 and count != 3) or target == nullptr or target->type != Value::TYPE
		or not target->signature.isConcrete()) {
		internal("", "expected a resolved cast target and one source", __FILE__, __LINE__);
		return false;
	}
	return true;
}

static Value intrinsicCast(const Signature &sig, Value source) {
	if (source.signature.isConcrete() and source.signature == sig) {
		return source;
	}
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

static bool validStructTarget(const Value *target, size_t arity) {
	if (target == nullptr or target->type != Value::TYPE
		or target->signature.kind != (target->sval.empty() ? Signature::ANONYMOUS : Signature::TYPE)
		or (target->sval.empty() and target->signature.members.size() + 1 != arity)
		or not target->signature.isConcrete()
		or not target->signature.isScalar()) {
		internal("", "expected a resolved structure type before evaluation", __FILE__, __LINE__);
		return false;
	}
	return true;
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

bool applyCallSignature(Value &value, const Signature &output) {
	if (value.isUndef()) return false;
	if (output.empty()) return true;
	if (output.kind == Signature::ANONYMOUS and output.isScalar()) {
		if (value.type != Value::STRUCT or not value.sval.empty() or value.arr.size() != output.members.size()) {
			internal("", "expected an anonymous call result with " + std::to_string(output.members.size())
				+ " members", __FILE__, __LINE__);
			return false;
		}
		for (size_t i = 0; i < output.members.size(); ++i) {
			if (not applyCallSignature(value.arr[i], output.members[i])) return false;
		}
	}
	value.signature = output;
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

ValRef Operation::evaluate(int func, vector<ValRef> args, TypeSet types, Caller caller, const Signature &output) {
	if (func == Operation::VALIDITY) {
		if (args.size() != 1u) {
			printf("internal:%s:%d: validity operator expected 1 operand, found %zu\n", __FILE__, __LINE__, args.size());
			return Value::X();
		}
		return isValid(args[0].val);
	} else if (func == Operation::DIGIT) {
		if (args.size() != 2) {
			internal("", "digit expects two operands", __FILE__, __LINE__);
			return Value::undef();
		}
		return digit(args[0].val, args[1].val);
	} else if (func == Operation::SYNC) {
		if (args.size() != 2) {
			internal("", "sync expects two operands", __FILE__, __LINE__);
			return Value::undef();
		}
		return sync(args[0].val, args[1].val);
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
			return args[0].val;
		}
		return (args[0].val == args[1].val);
	} else if (func == Operation::NOT_EQUAL) {
		if (args.empty() or args.size() > 2u) {
			printf("internal:%s:%d: function %d expected 1 or 2 operands, found %zu\n", __FILE__, __LINE__, func, args.size());
			return Value::X();
		}
		if (args.size() == 1u) {
			return args[0].val;
		}
		return (args[0].val != args[1].val);
	} else if (func == Operation::LESS) {
		if (args.empty() or args.size() > 2u) {
			printf("internal:%s:%d: function %d expected 1 or 2 operands, found %zu\n", __FILE__, __LINE__, func, args.size());
			return Value::X();
		}
		if (args.size() == 1u) {
			return args[0].val;
		}
		return (args[0].val <  args[1].val);
	} else if (func == Operation::GREATER) {
		if (args.empty() or args.size() > 2u) {
			printf("internal:%s:%d: function %d expected 1 or 2 operands, found %zu\n", __FILE__, __LINE__, func, args.size());
			return Value::X();
		}
		if (args.size() == 1u) {
			return args[0].val;
		}
		return (args[0].val >  args[1].val);
	} else if (func == Operation::LESS_EQUAL) {
		if (args.empty() or args.size() > 2u) {
			printf("internal:%s:%d: function %d expected 1 or 2 operands, found %zu\n", __FILE__, __LINE__, func, args.size());
			return Value::X();
		}
		if (args.size() == 1u) {
			return args[0].val;
		}
		return (args[0].val <= args[1].val);
	} else if (func == Operation::GREATER_EQUAL) {
		if (args.empty() or args.size() > 2u) {
			printf("internal:%s:%d: function %d expected 1 or 2 operands, found %zu\n", __FILE__, __LINE__, func, args.size());
			return Value::X();
		}
		if (args.size() == 1u) {
			return args[0].val;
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
			return args[0].val;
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
			return args[0].val;
		}
		return (args[0].val << args[1].val);
	} else if (func == Operation::SHIFT_RIGHT) {
		if (args.empty() or args.size() > 2u) {
			printf("internal:%s:%d: function %d expected 1 or 2 operands, found %zu\n", __FILE__, __LINE__, func, args.size());
			return Value::X();
		}
		if (args.size() == 1u) {
			return args[0].val;
		}
		return (args[0].val >> args[1].val);
	} else if (func == Operation::ADD) {
		if (args.empty()) {
			printf("internal:%s:%d: function %d requires operands\n", __FILE__, __LINE__, func);
			return Value::X();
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
			return args[0].val;
		}
		return divide(args[0].val, args[1].val, output);
	} else if (func == Operation::INTMOD) {
		if (args.empty() or args.size() > 2u) {
			printf("internal:%s:%d: function %d expected 1 or 2 operands, found %zu\n", __FILE__, __LINE__, func, args.size());
			return Value::X();
		}
		if (args.size() == 1u) {
			return args[0].val;
		}
		return (args[0].val %  args[1].val);
	} else if (func == Operation::CALL or func == Operation::MEMBER_CALL) {
		const Value *target = args.empty() ? nullptr : &args.front().val;
		if (not validCall(target, func == Operation::MEMBER_CALL and args.size() < 2, caller.empty())) {
			return Value::undef();
		}
		int termId = target->signature.id;
		args.erase(args.begin());
		ValRef result = caller.evaluateCall(termId, std::move(args));
		if (not applyCallSignature(result.val, output)) return Value::undef();
		return result.val;
	} else if (func == Operation::CAST) {
		const Value *target = args.empty() ? nullptr : &args.front().val;
		if (not validCastTarget(target, args.size())) {
			return Value::undef();
		}
		if (args.size() == 3) {
			return Operation::evaluate(CALL, {args[1], args[2]}, types, caller).val;
		}
		return intrinsicCast(target->signature, args[1].val);
	} else if (func == Operation::ARRAY) {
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
	} else if (func == Operation::STRUCT) {
		const Value *target = args.empty() ? nullptr : &args.front().val;
		if (not validStructTarget(target, args.size())) {
			return Value::undef();
		}
		ValRef result(Value::structOf(target->sval, {}));
		result.val.signature = target->signature;
		for (size_t i = 1; i < args.size(); i++) {
			result.val.arr.push_back(args[i].val);
			if (target->signature.kind == Signature::ANONYMOUS) {
				result.ref.members.push_back(args[i].ref);
			}
		}
		return result;
	} else if (func == Operation::MEMBER) {
		if (args.size() != 2u) {
			printf("internal:%s:%d: '.' operator expects 2 arguments, found %zu\n", __FILE__, __LINE__, args.size());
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

ValRef Operation::evaluate(const State &values, const vector<ValRef> &expressions, TypeSet types, Caller caller) const {
	if (numParams != 0) {
		internal("", "call still has template parameters during evaluation", __FILE__, __LINE__);
		return Value::undef();
	}
	vector<ValRef> args;
	args.reserve(operands.size());
	for (const Operand &operand : operands) {
		args.push_back(operand.get(values, expressions));
	}

	ValRef result = Operation::evaluate(func, std::move(args), types, caller, signature);
	if (not isCall() and not signature.empty()) {
		result.val.signature = signature;
	}
	return result;
}

Value Operation::evaluateConstExpr(int func, vector<Value> args, TypeSet types, CallerConstExpr caller, const Signature &output) {
	if (func == Operation::VALIDITY) {
		if (args.size() != 1u) {
			printf("internal:%s:%d: validity operator expected 1 operand, found %zu\n", __FILE__, __LINE__, args.size());
			return Value::X();
		}
		return isValid(args[0]);
	} else if (func == Operation::DIGIT) {
		if (args.size() != 2) {
			internal("", "digit expects two operands", __FILE__, __LINE__);
			return Value::undef();
		}
		return digit(args[0], args[1]);
	} else if (func == Operation::SYNC) {
		if (args.size() != 2) {
			internal("", "sync expects two operands", __FILE__, __LINE__);
			return Value::undef();
		}
		return sync(args[0], args[1]);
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
		return divide(args[0], args[1], output);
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
		Value result = caller.evaluateCallConstExpr(termId, std::move(args));
		if (not applyCallSignature(result, output)) return Value::undef();
		return result;
	} else if (func == Operation::CAST) {
		const Value *target = args.empty() ? nullptr : &args.front();
		if (not validCastTarget(target, args.size())) {
			return Value::undef();
		}
		if (args.size() == 3) {
			return Operation::evaluateConstExpr(CALL, {args[1], args[2]}, types, caller);
		}
		return intrinsicCast(target->signature, args[1]);
	} else if (func == Operation::ARRAY) {
		if (args.empty() or args.front().type != Value::TYPE or not args.front().signature.isConcrete()) {
			internal("", "expected a resolved element type before array evaluation", __FILE__, __LINE__);
			return Value::undef();
		}
		return Value::arrOf(vector<Value>(args.begin() + 1, args.end()));
	} else if (func == Operation::INDEX) {
		if (args.size() == 2) {
			return index(args[0], args[1]);
		} else if (args.size() == 3) {
			return index(args[0], args[1], args[2]);
		}
		printf("internal:%s:%d: index operator expected 2 or 3 operands, found %zu\n", __FILE__, __LINE__, args.size());
		return Value::X();
	} else if (func == Operation::STRUCT) {
		const Value *target = args.empty() ? nullptr : &args.front();
		if (not validStructTarget(target, args.size())) {
			return Value::undef();
		}
		Value result = Value::structOf(target->sval, {});
		result.signature = target->signature;
		result.arr.assign(args.begin() + 1, args.end());
		return result;
	} else if (func == Operation::MEMBER) {
		if (args.size() != 2u) {
			printf("internal:%s:%d: '.' operator expects 2 arguments, found %zu\n", __FILE__, __LINE__, args.size());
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
	for (const Operand &operand : operands) {
		args.push_back(operand.getConst(expressions));
	}

	Value result = Operation::evaluateConstExpr(func, std::move(args), types, caller, signature);
	if (not isCall() and not signature.empty()) {
		result.signature = signature;
	}
	return result;
}

ValRef evaluate(ConstOperationSet ops, Operand top, State values, TypeSet types, Caller caller) {
	if (not top.isExpr()) {
		return top.get(values, vector<ValRef>());
	}

	return evaluate(ops, vector<Operand>{top}, std::move(values), types, caller).front();
}

ValRef evaluate(ConstOperationSet ops, Operand top, const State &local, const State &global,
		State *observations, TypeSet types, Caller caller) {
	vector<ValRef> expressions;
	vector<ValRef> gexpressions;

	for (ConstUpIterator i(ops, {top}); not i.done(); ++i) {
		ValRef g = i->evaluate(global, gexpressions, types, caller);
		ValRef l = i->evaluate(local, expressions, types, caller);

		if (l.val.isUndef() or g.val.isUndef()) {
			return Value::undef();
		}
		// A pending controlling input can mask X once its assignment arrives.
		// Keep it pending. Only a valid root can record the observation.
		bool high = i->func == Operation::WIRE_OR and g.val.isValid();
		bool low = i->func == Operation::WIRE_AND and g.val.isNeutral();
		if (l.val.isUnstable() and (high or low)) {
			for (const Operand &arg : i->operands) {
				if (not arg.get(local, expressions).val.isUnknown()) continue;
				Value assigned = arg.get(global, gexpressions).val;
				if ((high and assigned.isValid()) or (low and assigned.isNeutral())) {
					l.val.state = Value::UNKNOWN;
					break;
				}
			}
		}
		if (l.val.isUnstable() or g.val.isUnstable()
			or (g.val.isNeutral() and l.val.isValid())
			or (g.val.isValid() and l.val.isNeutral())
			or (g.val.isValid() and l.val.isValid() and not sameData(g.val, l.val))) {
			l.val.state = Value::UNSTABLE;
		}

		if (i->exprIndex >= expressions.size()) {
			expressions.resize(i->exprIndex+1, Value::X());
		}
		if (i->exprIndex >= gexpressions.size()) {
			gexpressions.resize(i->exprIndex+1, Value::X());
		}
		expressions[i->exprIndex] = l;
		gexpressions[i->exprIndex] = g;
	}

	ValRef result = top.get(local, expressions);
	ValRef assigned = top.get(global, gexpressions);
	if (result.val.isNeutral() or result.val.isUnstable() or result.val.isUndef()) {
		return result;
	}
	if (assigned.val.isUnstable() or (result.val.isValid() and not sameData(result.val, assigned.val))) {
		result.val.state = Value::UNSTABLE;
		return result;
	}
	if (not assigned.val.isValid()) {
		return result;
	}

	if (observations != nullptr and top.isVar()) {
		observations->set(top.index, assigned.val);
	} else if (observations != nullptr and top.isExpr()) {
		// A shared operation participates if any passing path reaches it.
		vector<bool> participating(expressions.size(), false);
		participating[top.index] = true;
		for (ConstDownIterator i(ops, {top}); not i.done(); ++i) {
			if (participating[i->exprIndex]) {
				i->propagate(*observations, participating, local, global, expressions, gexpressions);
			}
		}
	}
	return assigned;
}

vector<ValRef> evaluate(ConstOperationSet ops, const vector<Operand> &roots, State values, TypeSet types, Caller caller) {
	vector<ValRef> exprs;
	for (auto i = ConstUpIterator(ops, roots); not i.done(); ++i) {
		if (i->exprIndex >= exprs.size()) {
			exprs.resize(i->exprIndex+1, Value::X());
		}
		exprs[i->exprIndex] = i->evaluate(values, exprs, types, caller);
		if ((i->isCall() or i->func == Operation::CAST or i->func == Operation::STRUCT
				or i->func == Operation::ARRAY)
			and exprs[i->exprIndex].val.isUndef()) {
			return vector<ValRef>(roots.size(), Value::undef());
		}
	}

	vector<ValRef> results;
	results.reserve(roots.size());
	for (const Operand &root : roots) {
		results.push_back(root.get(values, exprs));
	}
	return results;
}

Value evaluateConstExpr(ConstOperationSet ops, Operand top, TypeSet types, CallerConstExpr caller) {
	if (not top.isExpr()) {
		return top.getConst();
	}

	size_t prev = 0;
	vector<Value> exprs;
	for (auto i = ConstUpIterator(ops, {top}); not i.done(); ++i) {
		// Identities can wrap names before resolution. Calls checked without
		// a caller can still be dispatched by ID here.
		if (i->func != Operation::IDENTITY and not i->isCall() and not i->isConstructor()) {
			internal("", "expected checkTypes to fold constant expression at operation "
				+ std::to_string(i->exprIndex), __FILE__, __LINE__);
			return Value::undef();
		}
		if (i->exprIndex >= exprs.size()) {
			exprs.resize(i->exprIndex+1, Value::X());
		}
		exprs[i->exprIndex] = i->evaluateConstExpr(exprs, types, caller);
		if ((i->isCall() or i->func == Operation::CAST)
			and exprs[i->exprIndex].isUndef()) {
			return Value::undef();
		}
		prev = i->exprIndex;
	}

	if (prev >= exprs.size()) {
		printf("internal:%s:%d: malformed expression structure\n", __FILE__, __LINE__);
		return Value::X();
	}
	return exprs[prev];
}

}
