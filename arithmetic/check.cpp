#include "check.h"

#include "algorithm.h"
#include "template.h"

#include <common/message.h>
#include <cmath>

namespace arithmetic {

static void eraseFoldedOperations(OperationSet operations, Mapping<Operand> &replacements) {
	if (replacements.fwd.empty()) {
		return;
	}
	// Failed or unchecked consumers may still reference a folded operation.
	// Its own folded inputs have already been replaced with constants.
	for (const Operand &ref : operations.exprIndex()) {
		for (const Operand &arg : operations.getExpr(ref.index)->operands) {
			if (arg.isExpr()) {
				replacements.fwd.erase(arg);
			}
		}
	}
	for (const auto &entry : replacements.fwd) {
		if (entry.first.isExpr()) operations.eraseExpr(entry.first.index);
	}
}

static Signature checkInvocation(const Operation &op, TypeSet types, Mapping<Operand> &replacements) {
	if (types.empty() or not op.canFoldInvocation()) {
		internal("", "cannot resolve " + op.to_string() + (types.empty() ?
			" (missing type registry)" : " (unresolved target or arguments)"), __FILE__, __LINE__);
		replacements.set(op.op(), Operand::undef());
		return Signature(Signature::UNKNOWN);
	}
	Value resolved = op.evaluateConstExpr({}, types);
	if (resolved.isUndef()) {
		replacements.set(op.op(), Operand::undef());
		return Signature(Signature::UNKNOWN);
	}
	replacements.set(op.op(), Operand(resolved));
	return resolved.signature;
}

static Value foldCheckedConstant(const Operation &op, const Signature &result, TypeSet types) {
	// A declaration has no field storage to read.
	if (op.func == Operation::MEMBER and op.operands[0].cnst.type == Value::TYPE) {
		if (result.kind == Signature::OVERLOAD) return Value::overload(result.id);
		return Value::typeOf(op.operands[1].cnst.sval, result);
	}
	bool valid = all_of(op.operands.begin(), op.operands.end(), [](const Operand &arg) {
		return arg.cnst.isValid();
	});
	Value value = op.evaluateConstExpr({}, types);
	if (value.type == Value::REAL and value.isValid() and not std::isfinite(value.rval)) {
		error("", "non-finite real constant", __FILE__, __LINE__);
		return Value::undef();
	}
	if (valid and value.isUnstable() and result.isNumeric()) {
		// The arithmetic evaluator already diagnosed overflow or division by zero.
		return Value::undef();
	}
	return value;
}

static bool checkIndexOperand(Signature position, const Operand &operand) {
	if (position.empty()) {
		return false;
	}
	if (position.kind != Signature::INTEGER or not position.isScalar()) {
		error("", "array index must be a scalar integer", __FILE__, __LINE__);
		return false;
	}
	if (operand.isConst() and operand.cnst.isValid() and operand.cnst.type != Value::INT) {
		internal("", "expected an integer value for array index", __FILE__, __LINE__);
		return false;
	}
	return true;
}

static bool checkCastEncoding(const Signature &target) {
	if (target.isNumeric() and (not target.isConcrete() or not target.hasNumericEncoding())) {
		internal("", "missing numeric encoding for cast to type " + std::to_string(target.id), __FILE__, __LINE__);
		return false;
	}
	return true;
}

// Bind only the remapped edge. Other consumers may need a different encoding.
static Signature bindOperand(Operand &operand, Signature source, Signature target, TypeSet types) {
	if (operand.isConst()) {
		return bindConstant(operand.cnst, target, types);
	}
	Signature bound = bindConstant(source, target, types);
	if (bound.empty() or not checkCastEncoding(bound)) {
		return Signature(Signature::UNKNOWN);
	}
	return bound;
}

static Signature bindOperand(Operation &curr, size_t index, Signature source, Signature target,
		TypeSet types, vector<pair<size_t, Signature>> &casts) {
	Operand &operand = curr.operands[index];
	Signature bound = bindOperand(operand, source, target, types);
	if (not bound.empty() and not operand.isConst()) {
		casts.emplace_back(index, bound);
	}
	return bound;
}

static Operand insertCast(OperationSet operations, Operand source, Signature target) {
	Operation cast(Operation::CAST, {Value::typeOf("", target), source});
	cast.signature = target;
	return operations.pushExpr(cast);
}

bool checkWritable(ConstOperationSet operations, Operand root) {
	// Walk selections backwards. Each anonymous constructor consumes its own position.
	vector<size_t> positions;
	while (root.isExpr()) {
		const Operation *op = operations.getExpr(root.index);
		if (op == nullptr) {
			internal("", "missing destination operation " + std::to_string(root.index), __FILE__, __LINE__);
			return false;
		}
		if (op->func == Operation::STRUCT and op->signature.kind == Signature::ANONYMOUS) {
			if (positions.empty()) {
				for (size_t i = 1; i < op->operands.size(); ++i) {
					if (not checkWritable(operations, op->operands[i])) return false;
				}
				return true;
			}
			root = op->operands[1 + positions.back()];
			positions.pop_back();
			continue;
		}
		if (not op->preservesReference()) break;
		if (op->operands.empty()) {
			internal("", "missing destination base operand", __FILE__, __LINE__);
			return false;
		}
		if (op->func == Operation::MEMBER and op->operands[1].cnst.type == Value::INT) {
			positions.push_back(op->operands[1].cnst.ival);
		}
		root = op->operands.front();
	}
	if (root.isVar()) return true;
	error("", "expected a writable destination", __FILE__, __LINE__);
	return false;
}

Signature checkRoot(OperationSet operations, Operand &root, Signature inferred, Signature target, TypeSet types) {
	if (inferred.empty() or target.empty() or target.isUnconstrained()) {
		internal("", "root checking requires an inferred signature and a resolved target", __FILE__, __LINE__);
		return Signature(Signature::UNKNOWN);
	}
	if (inferred.isUnconstrained() and target.isConcrete()) {
		Signature bound = bindOperand(root, inferred, target, types);
		if (not bound.empty() and not root.isConst()) {
			root.cacheSignature(inferred);
			root = insertCast(operations, root, bound);
		}
		return bound;
	}
	if (target.isConcrete() and inferred == target) {
		root.cacheSignature(inferred);
		return target;
	}
	if (inferred.isConcrete() and target.isConcrete() and inferred.isNumericScalar() and target.isNumericScalar()) {
		if (not checkCastEncoding(inferred) or not checkCastEncoding(target)) {
			return Signature(Signature::UNKNOWN);
		}
		if (inferred.radix == target.radix) {
			if (root.isConst()) {
				bindNumeric(root.cnst, target);
			} else {
				root.cacheSignature(inferred);
				root = insertCast(operations, root, target);
			}
			return target;
		}
	}
	error("", "expression does not match the required data type", __FILE__, __LINE__);
	return Signature(Signature::UNKNOWN);
}

static Signature checkArray(const Operation &original, Operation &curr, const vector<Signature> &variables,
		const vector<Signature> &expressions, TypeSet types, vector<pair<size_t, Signature>> &casts) {
	if (curr.operands.empty()) {
		error("", "array construction requires an element type", __FILE__, __LINE__);
		return Signature(Signature::UNKNOWN);
	}
	Signature element = original.operands.front().getSignature(variables, expressions);
	if (element.empty()) {
		return element;
	}
	const Operand &decl = curr.operands.front();
	if (not decl.isConst() or decl.cnst.type != Value::TYPE or not element.isConcrete()) {
		error("", "array construction requires an element type", __FILE__, __LINE__);
		return Signature(Signature::UNKNOWN);
	}

	vector<Signature> elements;
	elements.reserve(curr.operands.size() - 1);
	for (size_t i = 1; i < curr.operands.size(); ++i) {
		Signature item = original.operands[i].getSignature(variables, expressions);
		if (item.empty()) {
			return item;
		}
		if (item.isUnconstrained()) {
			item = bindOperand(curr, i, item, element, types, casts);
			if (item.empty()) {
				return item;
			}
		}
		elements.push_back(item);
	}
	return array(element, elements);
}

static Signature checkStruct(const Operation &original, Operation &curr, const vector<Signature> &variables,
		const vector<Signature> &expressions, TypeSet types, vector<pair<size_t, Signature>> &casts) {
	Signature failed(Signature::UNKNOWN);
	if (not original.operands.empty() and original.operands.front().isExpr()
			and expressions[original.operands.front().index].empty()) {
		return failed;
	}
	if (curr.operands.empty() or not curr.operands.front().isConst()) {
		error("", "structure construction requires a type", __FILE__, __LINE__);
		return failed;
	}
	Value &target = curr.operands.front().cnst;
	if (target.sval.empty() and (target.type == Value::LABEL
			or (target.type == Value::TYPE and target.signature.kind == Signature::ANONYMOUS))) {
		Signature layout(Signature::ANONYMOUS);
		for (size_t i = 1; i < original.operands.size(); ++i) {
			Signature item = original.operands[i].getSignature(variables, expressions);
			if (item.empty()) return failed;
			if (not item.isConcrete()) {
				error("", "anonymous fields require concrete data types", __FILE__, __LINE__);
				return failed;
			}
			layout.members.push_back(item);
		}
		target = Value::typeOf("", layout);
		return layout;
	}
	if (target.type == Value::LABEL or (target.type == Value::TYPE and
			(target.signature.empty() or target.signature.kind == Signature::TYPE_TEMPLATE))) {
		Signature resolved = resolveSignature(target, {}, types);
		if (resolved.empty()) return failed;
		target = Value::typeOf(target.sval, resolved);
	}
	const Signature &result = target.signature;
	if (target.type != Value::TYPE or target.sval.empty() or result.kind != Signature::TYPE or not result.isConcrete() or not result.isScalar()) {
		error("", "expected a structure type for '" + target.sval + "'", __FILE__, __LINE__);
		return failed;
	}
	TypeSignature layout = types.empty() ? TypeSignature{} : types.typeSignature(result.id);
	int count = (int)layout.members.size();
	if (count != (int)curr.operands.size() - 1) {
		error("", target.sval + " expects " + std::to_string(count) + " fields, found " +
			std::to_string(curr.operands.size() - 1), __FILE__, __LINE__);
		return failed;
	}
	for (int i = 0; i < count; ++i) {
		const Signature &field = layout.members[i];
		if (not field.isConcrete()) {
			internal("", "missing field signature for " + target.sval, __FILE__, __LINE__);
			return failed;
		}
		Signature item = original.operands[i + 1].getSignature(variables, expressions);
		if (item.isUnconstrained()) {
			item = bindOperand(curr, i + 1, item, field, types, casts);
		}
		if (item.empty()) {
			return failed;
		}
		if (item != field) {
			error("", "type mismatch at field " + std::to_string(i) + " of " + target.sval, __FILE__, __LINE__);
			return failed;
		}
	}
	return result;
}

static Signature callOutput(vector<Signature> outputs, const string &name, Signature constructor = Signature(Signature::UNKNOWN)) {
	Signature failed(Signature::UNKNOWN);
	if (outputs.empty()) {
		error("", "term '" + name + "' has no output for an expression", __FILE__, __LINE__);
		return failed;
	}
	for (const Signature &output : outputs) {
		if (not output.isConcrete()) {
			internal("", "expected concrete output signature for " + name, __FILE__, __LINE__);
			return failed;
		}
	}
	if (not constructor.empty() and (outputs.size() != 1 or outputs.front() != constructor)) {
		error("", "constructor must return exactly one " + name, __FILE__, __LINE__);
		return failed;
	}
	if (outputs.size() == 1) return outputs.front();

	Signature result(Signature::ANONYMOUS);
	result.members = std::move(outputs);
	return result;
}

Signature Operation::resolveCall(ConstOperationSet operations, const Operation &original, const vector<Signature> &variables,
		const vector<Signature> &expressions, TypeSet types, TermSignature &term) {
	Signature failed(Signature::UNKNOWN);
	if (types.empty() or numParams >= operands.size()) {
		internal("", "missing registry or malformed call " + to_string(), __FILE__, __LINE__);
		return failed;
	}
	if (func == CAST and (not operands.front().isConst() or
			(operands.front().cnst.type != Value::TYPE and operands.front().cnst.type != Value::LABEL))) {
		error("", "expected a type as cast target", __FILE__, __LINE__);
		return failed;
	}
	const Operation *method = nullptr;
	if (func == CALL and operands.front().isExpr() and not operations.empty()) {
		method = operations.getExpr(operands.front().index);
		if (method and (method->func != MEMBER or method->signature.kind != Signature::OVERLOAD)) {
			error("", "expected a callable target", __FILE__, __LINE__);
			return failed;
		}
	}
	if (not method and not operands.front().isConst()) {
		internal("", "missing call target " + to_string(), __FILE__, __LINE__);
		return failed;
	}
	const Value &target = method ? method->operands[1].cnst : operands.front().cnst;
	size_t first = argumentOffset();

	bool overload = func == CALL and target.type == Value::TERM and target.signature.kind == Signature::OVERLOAD;
	if (func == CALL and target.type != Value::LABEL and target.type != Value::TERM) {
		error("", "expected a callable target", __FILE__, __LINE__);
		return failed;
	}
	if (overload and target.signature.empty()) {
		internal("", "invalid overload set ID", __FILE__, __LINE__);
		return failed;
	}

	// A checked call already selected its overload and discarded its parameters.
	// A freshly folded type has the intrinsic layout before conversion selection.
	bool pendingCast = isIntrinsicCast() and original.signature.empty();
	if (target.type != Value::LABEL and not overload and not pendingCast) {
		int id = termId();
		if (func == CAST and target.type == Value::TYPE) {
			if (not target.signature.isConcrete() or (not isIntrinsicCast() and not isConstructor())) {
				internal("", "invalid resolved cast", __FILE__, __LINE__);
				return failed;
			}
			if (isIntrinsicCast()) {
				return target.signature;
			}
			if (id < 0) {
				internal("", "invalid constructor target", __FILE__, __LINE__);
				return failed;
			}
			term = types.termSignature(id);
			return callOutput(std::move(term.outputs), target.sval, target.signature);
		}
		if (id < 0) {
			internal("", "invalid call target " + to_string(), __FILE__, __LINE__);
			return failed;
		}
		term = types.termSignature(id);
		return callOutput(std::move(term.outputs), target.sval);
	}

	vector<Value> params;
	for (size_t i = 1; i < first; ++i) {
		if (not operands[i].isConst() or not operands[i].cnst.isConcreteParameter()) {
			error("", "expected a constant template argument for " + target.sval, __FILE__, __LINE__);
			return failed;
		}
		params.push_back(operands[i].cnst);
	}
	if (func == CALL and not checkTemplateParameters(params)) {
		return failed;
	}
	Signature receiver(Signature::UNKNOWN);
	vector<Signature> args;
	for (size_t i = first; i < operands.size(); ++i) {
		const Operand &arg = operands[i];
		if (arg.isConst() and arg.cnst.type == Value::TYPE) {
			error("", "expected data, found a type identifier", __FILE__, __LINE__);
			return failed;
		}
		Signature input = original.operands[i].getSignature(variables, expressions);
		if (input.empty()) {
			return failed;
		}
		if (not input.isType()) {
			error("", "expected a data argument", __FILE__, __LINE__);
			return failed;
		}
		args.push_back(input);
	}
	Value castType;
	if (func == CAST) {
		if (args.size() != 1) {
			error("", "cast requires one data source", __FILE__, __LINE__);
			return failed;
		}
		// The target specialization is the constructor's lookup receiver.
		// The source remains its only runtime argument.
		const string &name = target.sval;
		receiver = resolveSignature(target, std::move(params), types);
		if (receiver.empty()) return failed;
		castType = Value::typeOf(name, receiver);
		Signature source = args.front();
		bool exact = source == receiver;
		if (exact or (receiver.kind != Signature::TYPE and source.kind != Signature::TYPE)) {
			if (not exact and (cast(receiver, source, types).empty() or not checkCastEncoding(receiver))) {
				return failed;
			}
			operands = {Operand(castType), operands.back()};
			numParams = 0;
			return receiver;
		}
	}
	int id;
	if (func == CALL) {
		// A qualified selection already identifies the owner. Never retry it by name.
		Signature set = method ? method->signature : target.signature;
		if (not method and not overload) {
			set = types.resolveMember(-1, target.sval).type;
		}
		if (set.empty()) return failed;
		if (set.kind != Signature::OVERLOAD) {
			error("", "expected a callable target", __FILE__, __LINE__);
			return failed;
		}
		id = types.specializeTerm(set.id, method != nullptr, params, args);
	} else {
		Member set = types.resolveMember(receiver.id, "");
		if (set.type.kind == Signature::UNKNOWN) return failed;
		if (set.type.kind != Signature::OVERLOAD or set.type.id < 0 or set.index != -1) {
			internal("", "invalid constructor overload set", __FILE__, __LINE__);
			return failed;
		}
		id = types.specializeTerm(set.type.id, false, {}, args);
	}
	if (id < 0) return failed;
	term = types.termSignature(id);
	Signature result = callOutput(std::move(term.outputs), target.sval, castType.signature);
	if (result.empty()) {
		return failed;
	}
	operands.front() = Operand(Value::termOf(target.sval, id));
	operands.erase(operands.begin() + 1, operands.begin() + first);
	if (method) {
		operands.insert(operands.begin() + 1, method->operands.front());
	} else if (func == CAST) {
		operands.insert(operands.begin(), Operand(castType));
	}
	numParams = 0;
	return result;
}

// Expression inputs read their producer. Only variables need a local copy.
void Operation::cacheInputs(const vector<Signature> &variables) {
	for (Operand &arg : operands) {
		if (arg.isVar()) {
			arg.cacheSignature(arg.getSignature(variables));
		}
	}
}

Signature Operation::checkOperands(ConstOperationSet operations, const Operation &original, const vector<Signature> &variables,
		const vector<Signature> &expressions, TypeSet types, vector<pair<size_t, Signature>> &casts, const vector<Range> &ranges,
		bool *canFoldTerm) {
	if (canFoldTerm) *canFoldTerm = false;
	if (func != original.func or operands.size() != original.operands.size()) {
		internal("", "expected a remapped copy of the original operation", __FILE__, __LINE__);
		return Signature(Signature::UNKNOWN);
	}
	if (isCall() or func == CAST) {
		TermSignature term;
		Signature result = resolveCall(operations, original, variables, expressions, types, term);
		if (result.empty() or isIntrinsicCast()) {
			return result;
		}

		// Resolution removes template arguments and adds a term ID to constructors.
		// Read types from the original edges, but bind at the final execution positions.
		size_t first = argumentOffset();
		size_t nextInput = original.argumentOffset();
		bool capturedReceiver = operands.size() - first > original.operands.size() - nextInput;
		const auto &inputs = term.inputs;
		Signature failed(Signature::UNKNOWN);
		if (inputs.size() != operands.size() - first) {
			internal("", "wrong input count for " + to_string(), __FILE__, __LINE__);
			return failed;
		}
		for (size_t i = 0; i < inputs.size(); ++i) {
			if (not inputs[i].isConcrete()) {
				internal("", "expected concrete input signature for " + to_string(), __FILE__, __LINE__);
				return failed;
			}
			// Only a newly captured receiver has no corresponding input on the original call.
			const Operand &edge = capturedReceiver and i == 0 ? operands[first]
				: original.operands[nextInput++];
			Signature source = edge.getSignature(variables, expressions);
			if (source.isUnconstrained()) {
				source = bindOperand(*this, first + i, source, inputs[i], types, casts);
			}
			if (source.empty()) {
				return failed;
			}
			if (source != inputs[i]) {
				error("", "type mismatch at input " + std::to_string(i) + " of " + to_string(), __FILE__, __LINE__);
				return failed;
			}
		}
		if (canFoldTerm) *canFoldTerm = term.isConstExpr;
		return result;
	}

	// A type identifier carries its specialization ID, but is not a data instance.
	size_t firstData = (func == ARRAY or func == STRUCT or func == MEMBER) ? 1 : 0;
	for (size_t i = firstData; i < operands.size(); ++i) {
		const Operand &arg = operands[i];
		if (func != Operation::IDENTITY and arg.isConst() and arg.cnst.type == Value::TYPE) {
			error("", "expected data, found a type identifier", __FILE__, __LINE__);
			return Signature(Signature::UNKNOWN);
		}
	}
	Signature failed(Signature::UNKNOWN);
	if (func == Operation::ARRAY) {
		return checkArray(original, *this, variables, expressions, types, casts);
	} else if (func == Operation::STRUCT) {
		return checkStruct(original, *this, variables, expressions, types, casts);
	} else if (func == Operation::MEMBER) {
		if (operands.size() != 2) {
			internal("", "member selection requires a receiver and a selector", __FILE__, __LINE__);
			return failed;
		}
		Signature receiver = original.operands[0].getSignature(variables, expressions);
		if (not operands[1].isConst()) {
			error("", "member position must be a compile-time constant", __FILE__, __LINE__);
			return failed;
		}
		Value &label = operands[1].cnst;
		if (operands[0].isConst() and operands[0].cnst.type == Value::TYPE) {
			if (label.type == Value::LABEL) label.memberIndex = -1;
			if (receiver.empty()) return failed;
			if (label.type != Value::LABEL or label.sval.empty() or not receiver.isConcrete() or not receiver.isScalar()
					or receiver.kind == Signature::ANONYMOUS) {
				error("", "declaration selection requires a named type and member name", __FILE__, __LINE__);
				return failed;
			}
			if (types.empty()) {
				internal("", "cannot select a declaration without a type registry", __FILE__, __LINE__);
				return failed;
			}
			Member member = types.resolveMember(receiver.id, label.sval);
			if (member.type.empty()) return failed;
			if (member.index >= 0) {
				error("", "field '" + label.sval + "' requires an instance", __FILE__, __LINE__);
				return failed;
			}
			if (member.type.kind != Signature::OVERLOAD and member.type.kind != Signature::TYPE_TEMPLATE
					and not member.type.isConcrete()) {
				internal("", "invalid declaration signature for '" + label.sval + "'", __FILE__, __LINE__);
				return failed;
			}
			return member.type;
		}
		if (not receiver.empty()) {
			return resolveMember(receiver, label, types);
		}
		if (label.type == Value::LABEL) {
			label.memberIndex = -1;
		}
		return failed;
	} else if (func == Operation::INDEX) {
		if (operands.size() != 2 and operands.size() != 3) {
			internal("", "index expects a receiver, start and optional length", __FILE__, __LINE__);
			return failed;
		}
		Signature receiver = original.operands[0].getSignature(variables, expressions);
		if (receiver.empty()) {
			return failed;
		}
		for (size_t i = 1; i < operands.size(); ++i) {
			Signature position = original.operands[i].getSignature(variables, expressions);
			if (not checkIndexOperand(position, operands[i])) {
				return failed;
			}
		}
		const Operand &start = operands[1];
		bool known = start.isConst() and start.cnst.isValid();
		if (operands.size() == 2) {
			return known ? index(receiver, start.cnst.ival) : index(receiver);
		} else {
			const Operand &length = operands[2];
			if (not length.isConst() or not length.cnst.isValid()) {
				error("", "slice length must be a constant integer", __FILE__, __LINE__);
				return failed;
			}
			// For a dynamic start, check that the length fits at offset zero.
			return slice(receiver, known ? start.cnst.ival : 0, length.cnst.ival);
		}
	} else if (func == Operation::EQUAL or func == Operation::NOT_EQUAL or func == Operation::TERNARY) {
		vector<Signature> args;
		for (const Operand &arg : original.operands) {
			args.push_back(arg.getSignature(variables, expressions));
		}
		// Only the two branches participate in binding. The condition has its own type.
		size_t first = func == Operation::TERNARY ? 1 : 0;
		if (args.size() == first + 2 and not args[first].empty() and not args[first + 1].empty()
				and args[first].isUnconstrained() != args[first + 1].isUnconstrained()) {
			size_t open = args[first].isUnconstrained() ? first : first + 1;
			size_t peer = open == first ? first + 1 : first;
			args[open] = bindOperand(*this, open, args[open], args[peer], types, casts);
		}
		return Operation::getSignature(func, args, types);
	}
	if (((func == INTDIV or func == INTMOD) and operands.size() == 2)
			or (func == INVERSE and operands.size() == 1)) {
		const Operand &divisor = operands.back();
		if (divisor.isConst() and divisor.cnst.isValid()
				and ((divisor.cnst.type == Value::INT and divisor.cnst.ival == 0)
					or (divisor.cnst.type == Value::REAL and divisor.cnst.rval == 0.0))) {
			error("", func == INTMOD ? "remainder by zero" : "division by zero", __FILE__, __LINE__);
			return failed;
		}
	}
	vector<Signature> args;
	for (const Operand &arg : original.operands) {
		args.push_back(arg.getSignature(variables, expressions));
	}
	if (func == DIGIT and operands.size() == 2 and operands[1].isConst()) {
		const Value &position = operands[1].cnst;
		if (position.isValid() and position.type == Value::INT and args[0].hasNumericEncoding()
				and (position.ival < 0 or position.ival >= args[0].width)) {
			error("", "digit position out of bounds", __FILE__, __LINE__);
			return failed;
		}
	}
	NumericContext context{operands, ranges};
	Signature result = original.inferSignature(std::move(args), types, &context);
	if (not result.empty() and (func == SHIFT_LEFT or func == SHIFT_RIGHT) and operands[1].isConst()) {
		const Value &count = operands[1].cnst;
		if (count.isValid() and count.type != Value::INT) {
			internal("", "expected an integer value for shift count", __FILE__, __LINE__);
			return failed;
		}
		if (count.isValid() and count.ival < 0) {
			error("", "shift count cannot be negative", __FILE__, __LINE__);
			return failed;
		}
	}
	return result;
}

static Signature foldCheckedCall(const Operation &curr, Signature result, TypeSet types,
		CallerConstExpr caller, Mapping<Operand> &replacements) {
	if (curr.isIntrinsicCast()) {
		if (curr.operands.back().isConst()) {
			Value value = curr.evaluateConstExpr({}, types);
			value.signature = result;
			replacements.set(curr.op(), Operand(value));
		}
		return result;
	}
	if (caller.empty()) {
		return result;
	}
	size_t first = curr.argumentOffset();
	vector<Value> args;
	for (size_t i = first; i < curr.operands.size(); ++i) {
		const Operand &arg = curr.operands[i];
		if (not arg.isConst() or arg.cnst.isUnstable()) {
			return result;
		}
		args.push_back(arg.getConst());
	}
	int id = curr.termId();
	if (id < 0) {
		return result;
	}
	Value value = caller.evaluateCallConstExpr(id, std::move(args));
	if (not applyCallSignature(value, result)) {
		replacements.set(curr.op(), Operand::undef());
		return Signature(Signature::UNKNOWN);
	}
	replacements.set(curr.op(), Operand(value));
	return result;
}

// After remapping, static overloads are constants. Only instance selections
// still need an expression edge to carry their receiver.
static bool uncalledMethod(const Operand &arg, const vector<Signature> &expressions) {
	if (arg.isExpr() and arg.index < expressions.size() and expressions[arg.index].kind == Signature::OVERLOAD) {
		error("", "instance method selection requires a call", __FILE__, __LINE__);
		return true;
	}
	return false;
}

static Signature checkOperation(OperationSet operations, Operation &curr, const Operation &original,
		const vector<Signature> &variables, const vector<Signature> &expressions,
		const vector<Range> &ranges, TypeSet types, CallerConstExpr caller, Mapping<Operand> &replacements) {
	curr.remapOperands(replacements);
	if (curr.func != Operation::IDENTITY) {
		for (size_t i = curr.func == Operation::CALL ? 1 : 0; i < curr.operands.size(); ++i) {
			if (uncalledMethod(curr.operands[i], expressions)) {
				return Signature(Signature::UNKNOWN);
			}
		}
	}
	bool call = curr.isCall() or curr.func == Operation::CAST;
	if (call or curr.func == Operation::INVOKE) {
		bool failed = any_of(original.operands.begin(), original.operands.end(), [&](const Operand &arg) {
			return arg.isExpr() and expressions[arg.index].empty();
		});
		if (curr.func == Operation::INVOKE) {
			if (failed) {
				replacements.set(curr.op(), Operand::undef());
				return Signature(Signature::UNKNOWN);
			}
			return checkInvocation(curr, types, replacements);
		}
		if (failed) {
			// Keep remapped dependencies even when lookup cannot proceed.
			return Signature(Signature::UNKNOWN);
		}
	}

	vector<pair<size_t, Signature>> casts;
	bool canFoldTerm = false;
	Signature result = curr.checkOperands(operations, original, variables, expressions, types, casts, ranges, &canFoldTerm);
	if (result.empty()) {
		// Retain remapped call inputs and cleared member positions on failure.
		bool member = curr.func == Operation::MEMBER and curr.operands.size() == 2 and curr.operands[1].isConst();
		if (not call and not member) {
			curr = original;
		}
		return result;
	}
	curr.cacheInputs(variables);
	if (result.kind == Signature::OVERLOAD and curr.func == Operation::IDENTITY) {
		replacements.set(curr.op(), curr.operands.front());
	} else if (result.kind == Signature::OVERLOAD and curr.func == Operation::MEMBER
			and curr.operands.front().cnst.type != Value::TYPE) {
		// Keep the receiver available to every call. The self mapping lets
		// eraseFoldedOperations discard the selection once no use remains.
		replacements.set(curr.op(), curr.op());
		return result;
	} else if (call) {
		if (curr.isIntrinsicCast() or canFoldTerm) {
			result = foldCheckedCall(curr, result, types, caller, replacements);
		}
	} else if (all_of(curr.operands.begin(), curr.operands.end(), [](const Operand &arg) { return arg.isConst(); })) {
		curr.signature = result;
		Value value = foldCheckedConstant(curr, result, types);
		if (value.isUndef()) {
			curr = original;
			return Signature(Signature::UNKNOWN);
		}
		// A forwarded argument can still carry its temporary literal kind.
		value.signature = result.isUnconstrained() ? Signature(Signature::UNKNOWN) : result;
		replacements.set(curr.op(), Operand(value));
	}
	// Finish validating the consumer before adding nodes. pushExpr may invalidate original.
	for (const auto &[index, target] : casts) {
		Operand &source = curr.operands[index];
		source = insertCast(operations, source, target);
	}
	return result;
}

std::vector<Signature> checkTypes(OperationSet operations, std::vector<Operand> &roots,
		const std::vector<Signature> &declarations, TypeSet types, CallerConstExpr caller, const State &parameters) {
	Mapping<Operand> replacements(Operand::undef(), true);
	// Remapped operands carry values, but original edges still need their signatures.
	std::vector<Signature> bound;
	if (parameters.size() != 0) {
		bound = declarations;
		bound.resize(std::max(bound.size(), parameters.size()), Signature(Signature::UNKNOWN));
		for (size_t uid = 0; uid < parameters.size(); ++uid) {
			const Value &value = parameters.values[uid];
			if (value.isUndef()) continue;
			if (not value.isConcreteParameter() or not value.signature.isConcrete()) {
				internal("", "expected a concrete parameter at UID " + std::to_string(uid), __FILE__, __LINE__);
				return std::vector<Signature>(roots.size(), Signature(Signature::UNKNOWN));
			}
			bound[uid] = value.signature;
			replacements.set(Operand::varOf(uid), Operand(value));
		}
	}
	const auto &variables = parameters.size() == 0 ? declarations : bound;

	std::vector<Signature> expressions;
	std::vector<Range> ranges;
	// A failed operation has an empty signature but has already been checked.
	enum Status { Unchecked, Checked, Changed };
	std::vector<Status> status;
	for (UpIterator it(operations, roots); not it.done(); ++it) {
		size_t index = it.stack.back();
		if (index >= expressions.size()) {
			expressions.resize(index + 1, Signature(Signature::UNKNOWN));
			ranges.resize(index + 1);
			status.resize(index + 1, Unchecked);
		}
		if (status[index] != Unchecked) {
			continue;
		}
		const Operation *op = operations.getExpr(index);
		if (op != nullptr) {
			bool ready = true;
			bool inputChanged = false;
			for (const Operand &arg : op->operands) {
				if (not arg.isExpr()) continue;
				if (arg.index >= status.size() or status[arg.index] == Unchecked) {
					internal("", "cyclic expression at operation " + std::to_string(index), __FILE__, __LINE__);
					ready = false;
					break;
				}
				inputChanged |= status[arg.index] == Changed;
			}
			Operation curr = *op;
			Signature previous = op->signature;
			if (ready) {
				if (inputChanged and previous.isConcrete() and previous.isNumeric()) {
					// Keep the original edges for lookup but discard the previous family.
					Operation fresh = curr;
					fresh.signature = Signature(Signature::UNKNOWN);
					expressions[index] = checkOperation(operations, curr, fresh, variables, expressions, ranges, types, caller, replacements);
				} else {
					expressions[index] = checkOperation(operations, curr, *op, variables, expressions, ranges, types, caller, replacements);
				}
			}
			if (previous.empty() or expressions[index].empty() or previous != expressions[index]) {
				status[index] = Changed;
			}
			// Write back the copy even on failure to clear a previous result.
			curr.signature = expressions[index];
			// Folded producers reach consumers as literals on the remapped edges.
			ranges[index] = Range::infer(curr, ranges);
			operations.setExpr(curr);
		}
		// UpIterator diagnoses missing operations before yielding their indices.
		if (status[index] == Unchecked) status[index] = Checked;
	}

	std::vector<Signature> results;
	results.reserve(roots.size());
	for (Operand &root : roots) {
		results.push_back(root.getSignature(variables, expressions));
		root = replacements.map(root);
		if (uncalledMethod(root, expressions)) {
			replacements.fwd.erase(root);
			results.back() = Signature(Signature::UNKNOWN);
		}
		root.cacheSignature(results.back());
	}
	eraseFoldedOperations(operations, replacements);
	return results;
}

Signature checkTypes(Expression &expression, const std::vector<Signature> &variables,
		TypeSet types, CallerConstExpr caller, const State &parameters) {
	std::vector<Operand> roots = {expression.top};
	auto results = checkTypes(expression, roots, variables, types, caller, parameters);
	expression.top = roots.front();
	return results.front();
}

}
