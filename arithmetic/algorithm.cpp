#include "algorithm.h"
#include "template.h"

#include <common/standard.h>
#include <common/text.h>
#include <common/combinatoric.h>
#include <common/message.h>
#include <cmath>
#include <sstream>

namespace arithmetic {

UpIterator::UpIterator(OperationSet root, vector<Operand> start) : root(root) {
	for (auto i = start.begin(); i != start.end(); i++) {
		if (i->isExpr()) {
			stack.push_back(i->index);
			setSeen(i->index);
		}
	}
	stack.push_back(-1);
	++*this;
}

UpIterator::~UpIterator() {
}

void UpIterator::setSeen(size_t index) {
	if (index >= seen.size()) {
		seen.resize(index+1, false);
	}
	seen[index] = true;
}

bool UpIterator::getSeen(size_t index) const {
	return index < seen.size() and seen[index];
}

const Operation &UpIterator::get() {
	return *root.getExpr(stack.back());
}

const Operation &UpIterator::operator*() {
	return *root.getExpr(stack.back());
}

const Operation *UpIterator::operator->() {
	return root.getExpr(stack.back());
}

// Depth first from leaves to root
UpIterator &UpIterator::operator++() {
	if (not stack.empty()) {
		stack.pop_back();
	}

	while (not stack.empty()) {
		if (stack.back() >= expand.size()) {
			expand.resize(stack.back()+1, false);
		}
		if (expand[stack.back()]) {
			return *this;
		}

		expand[stack.back()] = true;
		auto curr = root.getExpr(stack.back());
		if (curr != nullptr) {
			for (auto i = curr->operands.begin(); i != curr->operands.end(); i++) {
				if (i->isExpr() and not getSeen(i->index)) {
					stack.push_back(i->index);
					setSeen(i->index);
				} else if (i->isExpr()) {
					auto pos = find(stack.begin(), stack.end(), i->index);
					if (pos != stack.end()) {
						stack.erase(pos);
						stack.push_back(i->index);
					}
				}
			}
		} else {
			internal("", "malformed arithmetic expression", __FILE__, __LINE__);
		}
	}

	return *this;
}

bool UpIterator::done() const {
	return stack.empty();
}

bool operator==(const UpIterator &i0, const UpIterator &i1) {
	return i0.stack == i1.stack;
}

bool operator!=(const UpIterator &i0, const UpIterator &i1) {
	return i0.stack != i1.stack;
}

ConstUpIterator::ConstUpIterator(ConstOperationSet root, vector<Operand> start) : root(root) {
	for (auto i = start.begin(); i != start.end(); i++) {
		if (i->isExpr()) {
			stack.push_back(i->index);
			setSeen(i->index);
		}
	}
	stack.push_back(-1);
	++*this;
}

ConstUpIterator::~ConstUpIterator() {
}

void ConstUpIterator::setSeen(size_t index) {
	if (index >= seen.size()) {
		seen.resize(index+1, false);
	}
	seen[index] = true;
}

bool ConstUpIterator::getSeen(size_t index) const {
	return index < seen.size() and seen[index];
}

const Operation &ConstUpIterator::get() {
	return *root.getExpr(stack.back());
}

const Operation &ConstUpIterator::operator*() {
	return *root.getExpr(stack.back());
}

const Operation *ConstUpIterator::operator->() {
	return root.getExpr(stack.back());
}

ConstUpIterator &ConstUpIterator::operator++() {
	if (not stack.empty()) {
		stack.pop_back();
	}

	while (not stack.empty()) {
		if (stack.back() >= expand.size()) {
			expand.resize(stack.back()+1, false);
		}
		if (expand[stack.back()]) {
			return *this;
		}

		expand[stack.back()] = true;
		auto curr = root.getExpr(stack.back());
		if (curr != nullptr) {
			for (auto i = curr->operands.begin(); i != curr->operands.end(); i++) {
				if (i->isExpr() and not getSeen(i->index)) {
					stack.push_back(i->index);
					setSeen(i->index);
				} else if (i->isExpr()) {
					auto pos = find(stack.begin(), stack.end(), i->index);
					if (pos != stack.end()) {
						stack.erase(pos);
						stack.push_back(i->index);
					}
				}
			}
		} else {
			internal("", "malformed arithmetic expression", __FILE__, __LINE__);
		}
	}

	return *this;
}

bool ConstUpIterator::done() const {
	return stack.empty();
}

bool operator==(const ConstUpIterator &i0, const ConstUpIterator &i1) {
	return i0.stack == i1.stack;
}

bool operator!=(const ConstUpIterator &i0, const ConstUpIterator &i1) {
	return i0.stack != i1.stack;
}

DownIterator::DownIterator(OperationSet root, vector<Operand> start) : root(root) {
	for (auto i = start.begin(); i != start.end(); i++) {
		if (i->isExpr()) {
			stack.push_back(i->index);
			setSeen(i->index);
		}
	}
	++*this;
}

DownIterator::~DownIterator() {
}

void DownIterator::setSeen(size_t index) {
	if (index >= seen.size()) {
		seen.resize(index+1, false);
	}
	seen[index] = true;
}

bool DownIterator::getSeen(size_t index) const {
	return index < seen.size() and seen[index];
}

const Operation &DownIterator::get() {
	return *root.getExpr(stack.back());
}

const Operation &DownIterator::operator*() {
	return *root.getExpr(stack.back());
}

const Operation *DownIterator::operator->() {
	return root.getExpr(stack.back());
}

DownIterator &DownIterator::operator++() {
	if (stack.empty()) {
		return *this;
	}

	if (stack.back() >= expand.size()) {
		expand.resize(stack.back()+1, false);
	}

	if (expand[stack.back()]) {
		auto curr = root.getExpr(stack.back());
		stack.pop_back();
		if (curr != nullptr) {
			for (auto i = curr->operands.begin(); i != curr->operands.end(); i++) {
				if (i->isExpr() and not getSeen(i->index)) {
					stack.push_back(i->index);
					setSeen(i->index);
				}
			}
		} else {
			internal("", "malformed arithmetic expression", __FILE__, __LINE__);
		}
	}

	if (not stack.empty()) {
		if (stack.back() >= expand.size()) {
			expand.resize(stack.back()+1, false);
		}

		expand[stack.back()] = true;
	}
	return *this;
}

bool DownIterator::done() const {
	return stack.empty();
}

bool operator==(const DownIterator &i0, const DownIterator &i1) {
	return i0.stack == i1.stack;
}

bool operator!=(const DownIterator &i0, const DownIterator &i1) {
	return i0.stack != i1.stack;
}

ConstDownIterator::ConstDownIterator(ConstOperationSet root, vector<Operand> start) : root(root) {
	for (auto i = start.begin(); i != start.end(); i++) {
		if (i->isExpr()) {
			stack.push_back(i->index);
			setSeen(i->index);
		}
	}
	++*this;
}

ConstDownIterator::~ConstDownIterator() {
}

void ConstDownIterator::setSeen(size_t index) {
	if (index >= seen.size()) {
		seen.resize(index+1, false);
	}
	seen[index] = true;
}

bool ConstDownIterator::getSeen(size_t index) const {
	return index < seen.size() and seen[index];
}

const Operation &ConstDownIterator::get() {
	return *root.getExpr(stack.back());
}

const Operation &ConstDownIterator::operator*() {
	return *root.getExpr(stack.back());
}

const Operation *ConstDownIterator::operator->() {
	return root.getExpr(stack.back());
}

ConstDownIterator &ConstDownIterator::operator++() {
	if (stack.empty()) {
		return *this;
	}

	if (stack.back() >= expand.size()) {
		expand.resize(stack.back()+1, false);
	}

	if (expand[stack.back()]) {
		auto curr = root.getExpr(stack.back());
		stack.pop_back();
		if (curr != nullptr) {
			for (auto i = curr->operands.begin(); i != curr->operands.end(); i++) {
				if (i->isExpr() and not getSeen(i->index)) {
					stack.push_back(i->index);
					setSeen(i->index);
				}
			}
		} else {
			internal("", "malformed arithmetic expression", __FILE__, __LINE__);
		}
	}

	if (not stack.empty()) {
		if (stack.back() >= expand.size()) {
			expand.resize(stack.back()+1, false);
		}

		expand[stack.back()] = true;
	}
	return *this;
}

bool ConstDownIterator::done() const {
	return stack.empty();
}

bool operator==(const ConstDownIterator &i0, const ConstDownIterator &i1) {
	return i0.stack == i1.stack;
}

bool operator!=(const ConstDownIterator &i0, const ConstDownIterator &i1) {
	return i0.stack != i1.stack;
}

PostOrderDFSIterator::PostOrderDFSIterator(ConstOperationSet root, vector<Operand> start) : root(root), current(-1) {
	// Initialize with all root expressions
	for (auto &op : start) {
		if (op.isExpr()) {
			stack.push_back(op.index);
		}
	}
	// Start the traversal
	if (!stack.empty()) {
		++*this;
	}
}

PostOrderDFSIterator::~PostOrderDFSIterator() {}

const Operation &PostOrderDFSIterator::get() {
	return *root.getExpr(current);
}

const Operation &PostOrderDFSIterator::operator*() {
	return *root.getExpr(current);
}

const Operation *PostOrderDFSIterator::operator->() {
	return root.getExpr(current);
}

PostOrderDFSIterator &PostOrderDFSIterator::operator++() {
	while (!stack.empty()) {
		size_t idx = stack.back();

		// Resize visited vector if needed
		if (idx >= visited.size()) {
			visited.resize(idx + 1, false);
		}

		if (!visited[idx]) {
			// Mark as visited
			visited[idx] = true;

			// Push children in reverse order to process them in order
			const Operation *op = root.getExpr(idx);
			for (auto it = op->operands.rbegin(); it != op->operands.rend(); ++it) {
				if (it->isExpr()) {
					stack.push_back(it->index);
				}
			}
		} else {
			// All children processed, this is the next node in post-order
			stack.pop_back();
			current = idx;
			return *this;
		}
	}

	// No more nodes to process
	current = -1;
	return *this;
}

bool PostOrderDFSIterator::done() const {
	return current == (size_t)-1;
}

bool operator==(const PostOrderDFSIterator &i0, const PostOrderDFSIterator &i1) {
	return i0.current == i1.current && i0.stack == i1.stack;
}

bool operator!=(const PostOrderDFSIterator &i0, const PostOrderDFSIterator &i1) {
	return !(i0 == i1);
}

string to_string(ConstOperationSet ops, Operand top, bool debug, ucs::ConstNetlist symbols) {
	string result;
	if (debug) {
		result += "top: " + top.to_string(debug, symbols) + "\n";
		vector<Operand> idx = ops.exprIndex();
		for (auto i = idx.rbegin(); i != idx.rend(); i++) {
			result += ops.getExpr(i->index)->to_string(debug, symbols) + "\n";
		}
	} else {
		index_vector<string> strs;
		for (ConstUpIterator i(ops, {top}); not i.done(); ++i) {
			vector<string> args;
			for (const Operand &arg : i->operands) {
				args.push_back(arg.isExpr() ? strs[arg.index] : arg.to_string(debug, symbols));
			}
			strs.emplace_at(i->op().index, "(" + i->format(args) + ")");
		}

		if (top.isExpr()) {
			result += strs[top.index];
		} else {
			result += top.to_string(debug, symbols);
		}
	}
	return result;
}

ostream &operator<<(ostream &os, Match m) {
	os << "e" << m.expr << ::to_string(m.top) << " -> " << "rules:" << m.replace << ".map(v" << ::to_string(m.vars) << ")";
	return os;
}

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
		operations.eraseExpr(entry.first.index);
	}
}

static bool canFoldInvocation(const Operation &op);

static Signature checkInvocation(const Operation &op, TypeSet types, Mapping<Operand> &replacements) {
	if (types.empty() or not canFoldInvocation(op)) {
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
	vector<Value> args;
	args.reserve(op.operands.size());
	bool valid = true;
	for (const Operand &arg : op.operands) {
		args.push_back(arg.cnst);
		valid = valid and arg.cnst.isValid();
	}
	Value value = Operation::evaluateConstExpr(op.func, std::move(args), types);
	if (value.type == Value::REAL and value.isValid() and not std::isfinite(value.rval)) {
		error("", "non-finite real constant", __FILE__, __LINE__);
		return Value::undef();
	}
	if (valid and value.isUnstable() and (result.kind == Signature::INTEGER or result.kind == Signature::REAL)) {
		// The arithmetic evaluator already diagnosed overflow or division by zero.
		return Value::undef();
	}
	return value;
}

static bool checkIndexOperand(Signature position, const Operand &operand) {
	if (position.empty()) {
		return false;
	}
	if (position.kind != Signature::INTEGER or not position.bounds.empty()) {
		error("", "array index must be a scalar integer", __FILE__, __LINE__);
		return false;
	}
	if (operand.isConst() and operand.cnst.isValid() and operand.cnst.type != Value::INT) {
		internal("", "expected an integer value for array index", __FILE__, __LINE__);
		return false;
	}
	return true;
}

static bool hasCastEncoding(const Signature &target) {
	if ((target.kind == Signature::INTEGER or target.kind == Signature::REAL)
			and (target.width <= 0 or target.radix < 2)) {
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
	if (bound.empty() or not hasCastEncoding(bound)) {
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
	Operand result = operations.pushExpr(Operation(Operation::CAST, {Value::typeOf("", target), source}));
	result.cnst.signature = target;
	return result;
}

Signature checkRoot(OperationSet operations, Operand &root, Signature inferred, Signature target, TypeSet types) {
	if (inferred.empty() or target.empty() or target.isUnconstrained()) {
		internal("", "root checking requires an inferred signature and a resolved target", __FILE__, __LINE__);
		return Signature(Signature::UNKNOWN);
	}
	if (inferred.isUnconstrained() and target.isConcrete()) {
		Signature bound = bindOperand(root, inferred, target, types);
		if (not bound.empty() and not root.isConst()) {
			root.cnst.signature = inferred;
			root = insertCast(operations, root, bound);
		}
		return bound;
	}
	if (target.isConcrete() and inferred == target) {
		if (root.isVar() or root.isExpr()) {
			root.cnst.signature = inferred;
		}
		return target;
	}
	if (inferred.isConcrete() and target.isConcrete() and numericScalar(inferred) and numericScalar(target)) {
		if (not hasCastEncoding(inferred) or not hasCastEncoding(target)) {
			return Signature(Signature::UNKNOWN);
		}
		if (inferred.radix == target.radix) {
			if (root.isConst()) {
				bindNumeric(root.cnst, target);
			} else {
				root.cnst.signature = inferred;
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

static Signature checkCall(Operation &call, const vector<Signature> &variables,
		const vector<Signature> &expressions, TypeSet types) {
	Signature failed(Signature::UNKNOWN);
	auto &operands = call.operands;
	if (types.empty() or call.numParams >= operands.size() or not operands.front().isConst()) {
		internal("", "missing registry or malformed call " + call.to_string(), __FILE__, __LINE__);
		return failed;
	}
	const Value &target = operands.front().cnst;
	size_t first = 1 + call.numParams;
	bool member = call.func == Operation::MEMBER_CALL;
	if (member and first == operands.size()) {
		error("", "member call requires a receiver", __FILE__, __LINE__);
		return failed;
	}

	bool casting = call.func == Operation::CAST;
	Value castType;
	int id = target.signature.id;
	if (casting and target.type == Value::TYPE) {
		if (call.numParams != 0 or target.signature.empty() or (operands.size() != 2 and operands.size() != 3)) {
			internal("", "invalid resolved cast", __FILE__, __LINE__);
			return failed;
		}
		if (operands.size() == 2) {
			return target.signature;
		}
		if (not operands[1].isConst() or operands[1].cnst.type != Value::TERM or operands[1].cnst.signature.empty()) {
			internal("", "invalid constructor target", __FILE__, __LINE__);
			return failed;
		}
		castType = target;
		id = operands[1].cnst.signature.id;
	} else if (target.type == Value::LABEL) {
		vector<Value> params;
		for (size_t i = 1; i < first; ++i) {
			if (not operands[i].isConst() or not isConcreteParameter(operands[i].cnst)) {
				error("", "expected a constant template argument for " + target.sval, __FILE__, __LINE__);
				return failed;
			}
			params.push_back(operands[i].cnst);
		}
		if (not checkTemplateParameters(params)) {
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
			Signature input = arg.getSignature(variables, expressions);
			if (input.empty()) {
				return failed;
			}
			if (member and i == first) {
				receiver = input;
			} else {
				args.push_back(input);
			}
		}
		if (casting) {
			if (args.size() != 1 or args.front().kind == Signature::TERM) {
				error("", "cast requires one data source", __FILE__, __LINE__);
				return failed;
			}
			// The target specialization is the constructor's lookup receiver.
			// The source remains its only runtime argument.
			const string &name = target.sval;
			receiver = types.resolveType(name, params);
			castType = Value::typeOf(name, receiver);
			if (not receiver.isConcrete()) {
				error("", "unable to resolve cast target '" + name + "'", __FILE__, __LINE__);
				return failed;
			}
			Signature source = args.front();
			if (source == receiver) {
				call = Operation(operands.back(), call.exprIndex);
				return receiver;
			}
			if (receiver.kind != Signature::TYPE and source.kind != Signature::TYPE) {
				if (cast(receiver, source, types).empty()) {
					return failed;
				}
				if (not hasCastEncoding(receiver)) {
					return failed;
				}
				operands = {Operand(castType), operands.back()};
				call.numParams = 0;
				return receiver;
			}
		}
		id = types.resolveTerm(receiver, target.sval, params, args);
		if (id < 0) {
			error("", "unable to resolve call to '" + target.sval + "'", __FILE__, __LINE__);
			return failed;
		}
	} else if (casting or target.type != Value::TERM or id < 0 or call.numParams != 0) {
		internal("", "invalid call target " + call.to_string(), __FILE__, __LINE__);
		return failed;
	}

	vector<Signature> outputs = types.termOutputs(id);
	if (outputs.empty()) {
		error("", "term '" + target.sval + "' has no output for an expression", __FILE__, __LINE__);
		return failed;
	}
	if (outputs.size() > 1) {
		error("", "multiple call outputs are not yet supported", __FILE__, __LINE__);
		return failed;
	}
	if (outputs.front().empty()) {
		internal("", "missing output signature for " + target.sval, __FILE__, __LINE__);
		return failed;
	}
	if (casting and outputs.front() != castType.signature) {
		error("", "constructor must return " + target.sval, __FILE__, __LINE__);
		return failed;
	}
	if (target.type == Value::LABEL) {
		operands.front() = Operand(Value::termOf(target.sval, id));
		operands.erase(operands.begin() + 1, operands.begin() + first);
		if (casting) {
			operands.insert(operands.begin(), Operand(castType));
		}
		call.numParams = 0;
	}
	return outputs.front();
}

// Refresh references after remapping. Constant signatures are part of their identity.
static void cacheInputs(Operation &op, const vector<Signature> &variables, const vector<Signature> &expressions) {
	for (Operand &arg : op.operands) {
		if (arg.isVar() or arg.isExpr()) {
			arg.cnst.signature = arg.getSignature(variables, expressions);
		}
	}
}

static Signature checkOperation(OperationSet operations, const Operation &original,
		const vector<Signature> &variables, const vector<Signature> &expressions,
		TypeSet types, CallerConstExpr caller, Mapping<Operand> &replacements) {
	Operation curr = original;
	curr.apply(replacements);
	if (curr.func == Operation::INVOKE or curr.func == Operation::CAST
		or curr.func == Operation::CALL or curr.func == Operation::MEMBER_CALL) {
		bool failed = any_of(original.operands.begin(), original.operands.end(), [&](const Operand &arg) {
			return arg.isExpr() and expressions[arg.index].empty();
		});
		if (curr.func != Operation::INVOKE) {
			Signature result = failed ? Signature(Signature::UNKNOWN) : checkCall(curr, variables, expressions, types);
			if (not result.empty()) {
				cacheInputs(curr, variables, expressions);
			}
			operations.setExpr(curr);
			if (result.empty()) {
				return result;
			}
			if (curr.func == Operation::IDENTITY) {
				replacements.set(curr.op(), curr.operands.front());
				return result;
			}
			if (curr.func == Operation::CAST and curr.operands.size() == 2) {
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
			size_t termIndex = curr.func == Operation::CAST ? 1 : 0;
			vector<Value> args;
			for (size_t i = termIndex + 1; i < curr.operands.size(); ++i) {
				const Operand &arg = curr.operands[i];
				if (not arg.isConst() or arg.cnst.isUnstable()) {
					return result;
				}
				args.push_back(arg.cnst);
			}
			int id = curr.operands[termIndex].cnst.signature.id;
			if (not types.isConstExpr(id)) {
				return result;
			}
			Value value = caller.evaluateCallConstExpr(id, std::move(args));
			if (value.isUndef()) {
				replacements.set(curr.op(), Operand::undef());
				return Signature(Signature::UNKNOWN);
			}
			value.signature = result;
			replacements.set(curr.op(), Operand(value));
			return result;
		}
		// Redirect folded dependencies before cleanup, even on a failed lookup.
		// Comparing the operand lists would compare unresolved target names.
		operations.setExpr(curr);
		if (failed) {
			replacements.set(curr.op(), Operand::undef());
			return Signature(Signature::UNKNOWN);
		}
		// The target is lookup metadata and the arguments must be actual values.
		return checkInvocation(curr, types, replacements);
	}

	// A type identifier carries its specialization ID, but is not a data instance.
	size_t firstData = curr.func == Operation::TYPED_ARRAY ? 1 : 0;
	for (size_t i = firstData; i < curr.operands.size(); ++i) {
		const Operand &arg = curr.operands[i];
		if (curr.func != Operation::IDENTITY and arg.isConst() and arg.cnst.type == Value::TYPE) {
			error("", "expected data, found a type identifier", __FILE__, __LINE__);
			return Signature(Signature::UNKNOWN);
		}
	}
	Signature result(Signature::UNKNOWN);
	vector<pair<size_t, Signature>> casts;
	if (curr.func == Operation::TYPED_ARRAY) {
		result = checkArray(original, curr, variables, expressions, types, casts);
	} else if (curr.func == Operation::MEMBER) {
		if (curr.operands.size() != 2 or not curr.operands[1].isConst()) {
			internal("", "member selection requires a receiver and a constant label", __FILE__, __LINE__);
			return result;
		}
		Signature receiver = original.operands[0].getSignature(variables, expressions);
		Value &label = curr.operands[1].cnst;
		if (not receiver.empty()) {
			result = resolveMember(receiver, label, types);
		} else if (label.type == Value::LABEL) {
			label.memberIndex = -1;
		}
		if (result.empty()) {
			// Preserve a cleared member index even on failure.
			operations.setExpr(curr);
		}
	} else if (curr.func == Operation::INDEX) {
		if (curr.operands.size() != 2 and curr.operands.size() != 3) {
			internal("", "index expects a receiver, start and optional length", __FILE__, __LINE__);
			return result;
		}
		Signature receiver = original.operands[0].getSignature(variables, expressions);
		if (receiver.empty()) {
			return result;
		}
		for (size_t i = 1; i < curr.operands.size(); ++i) {
			Signature position = original.operands[i].getSignature(variables, expressions);
			if (not checkIndexOperand(position, curr.operands[i])) {
				return result;
			}
		}
		const Operand &start = curr.operands[1];
		bool known = start.isConst() and start.cnst.isValid();
		if (curr.operands.size() == 2) {
			result = known ? index(receiver, start.cnst.ival) : index(receiver);
		} else {
			const Operand &length = curr.operands[2];
			if (not length.isConst() or not length.cnst.isValid()) {
				error("", "slice length must be a constant integer", __FILE__, __LINE__);
				return result;
			}
			// For a dynamic start, check that the length fits at offset zero.
			result = slice(receiver, known ? start.cnst.ival : 0, length.cnst.ival);
		}
	} else if (curr.func == Operation::EQUAL or curr.func == Operation::NOT_EQUAL or curr.func == Operation::TERNARY) {
		vector<Signature> args;
		for (const Operand &arg : original.operands) {
			args.push_back(arg.getSignature(variables, expressions));
		}
		// Only the two branches participate in binding. The condition has its own type.
		size_t first = curr.func == Operation::TERNARY ? 1 : 0;
		if (args.size() == first + 2 and not args[first].empty() and not args[first + 1].empty()
				and args[first].isUnconstrained() != args[first + 1].isUnconstrained()) {
			size_t open = args[first].isUnconstrained() ? first : first + 1;
			size_t peer = open == first ? first + 1 : first;
			args[open] = bindOperand(curr, open, args[open], args[peer], types, casts);
		}
		result = Operation::getSignature(curr.func, args, types);
	} else {
		result = original.getSignature(variables, expressions, types);
	}
	if (result.empty()) {
		return result;
	}
	if (all_of(curr.operands.begin(), curr.operands.end(), [](const Operand &arg) { return arg.isConst(); })) {
		Value value = foldCheckedConstant(curr, result, types);
		if (value.isUndef()) {
			return Signature(Signature::UNKNOWN);
		}
		if (not result.isUnconstrained()) {
			value.signature = result;
		}
		replacements.set(curr.op(), Operand(value));
	}
	// Finish validating the consumer before adding nodes. pushExpr may invalidate original.
	cacheInputs(curr, variables, expressions);
	for (const auto &[index, target] : casts) {
		Operand &source = curr.operands[index];
		source = insertCast(operations, source, target);
	}
	// Reference equality ignores refreshed signatures and member positions.
	operations.setExpr(curr);
	return result;
}

std::vector<Signature> checkTypes(OperationSet operations, std::vector<Operand> &roots,
		const std::vector<Signature> &variables, TypeSet types, CallerConstExpr caller) {
	Mapping<Operand> replacements(Operand::undef(), true);
	std::vector<Signature> expressions;
	// A failed operation has an empty signature but has already been checked.
	std::vector<bool> checked;
	for (UpIterator it(operations, roots); not it.done(); ++it) {
		size_t index = it.stack.back();
		if (index >= expressions.size()) {
			expressions.resize(index + 1, Signature(Signature::UNKNOWN));
			checked.resize(index + 1, false);
		}
		if (checked[index]) {
			continue;
		}
		const Operation *op = operations.getExpr(index);
		if (op != nullptr) {
			bool ready = true;
			for (const Operand &arg : op->operands) {
				if (arg.isExpr() and (arg.index >= checked.size() or not checked[arg.index])) {
					internal("", "cyclic expression at operation " + std::to_string(index), __FILE__, __LINE__);
					ready = false;
					break;
				}
			}
			if (ready) {
				expressions[index] = checkOperation(operations, *op, variables, expressions, types, caller, replacements);
			}
		}
		// UpIterator diagnoses missing operations before yielding their indices.
		checked[index] = true;
	}

	std::vector<Signature> results;
	results.reserve(roots.size());
	for (Operand &root : roots) {
		results.push_back(root.getSignature(variables, expressions));
		root = replacements.map(root);
		if (root.isVar() or root.isExpr()) {
			root.cnst.signature = results.back();
		}
	}
	eraseFoldedOperations(operations, replacements);
	return results;
}

Signature checkTypes(Expression &expression, const std::vector<Signature> &variables, TypeSet types, CallerConstExpr caller) {
	std::vector<Operand> roots = {expression.top};
	auto results = checkTypes(expression, roots, variables, types, caller);
	expression.top = roots.front();
	return results.front();
}

ValRef evaluate(ConstOperationSet ops, Operand top, State values, TypeSet types, Caller caller) {
	if (not top.isExpr()) {
		return top.get(values, vector<ValRef>());
	}

	size_t prev = 0;
	vector<ValRef> exprs;
	for (auto i = ConstUpIterator(ops, {top}); not i.done(); ++i) {
		if (i->exprIndex >= exprs.size()) {
			exprs.resize(i->exprIndex+1, Value::X());
		}
		exprs[i->exprIndex] = i->evaluate(values, exprs, types, caller);
		if ((i->func == Operation::CALL or i->func == Operation::MEMBER_CALL or i->func == Operation::CAST)
			and exprs[i->exprIndex].val.isUndef()) {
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

Value evaluateConstExpr(ConstOperationSet ops, Operand top, TypeSet types, CallerConstExpr caller) {
	if (not top.isExpr()) {
		return top.getConst();
	}

	size_t prev = 0;
	vector<Value> exprs;
	for (auto i = ConstUpIterator(ops, {top}); not i.done(); ++i) {
		// Identities can wrap names before resolution. Calls checked without
		// a caller can still be dispatched by ID here.
		if (i->func != Operation::IDENTITY and i->func != Operation::CALL
			and i->func != Operation::MEMBER_CALL
			and not (i->func == Operation::CAST and i->operands.size() == 3 and i->numParams == 0
				and i->operands.front().cnst.type == Value::TYPE)) {
			internal("", "expected checkTypes to fold constant expression at operation "
				+ std::to_string(i->exprIndex), __FILE__, __LINE__);
			return Value::undef();
		}
		if (i->exprIndex >= exprs.size()) {
			exprs.resize(i->exprIndex+1, Value::X());
		}
		exprs[i->exprIndex] = i->evaluateConstExpr(exprs, types, caller);
		if ((i->func == Operation::CALL or i->func == Operation::MEMBER_CALL or i->func == Operation::CAST)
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

size_t lvalueBase(ConstOperationSet ops, Operand top, TypeSet types) {
	if (top.isVar()) {
		return top.index;
	} else if (not top.isExpr()) {
		printf("error:%s:%d: expected lvalue\n", __FILE__, __LINE__);
		return std::numeric_limits<size_t>::max();
	}

	Operand curr = top;
	while (curr.isExpr()) {
		auto op = ops.getExpr(curr.index);
		if (op == nullptr) {
			printf("internal:%s:%d: malformed arithmetic expression\n", __FILE__, __LINE__);
			return std::numeric_limits<size_t>::max();
		}

		if (op->operands.empty()) {
			printf("error:%s:%d: expected lvalue\n", __FILE__, __LINE__);
			return std::numeric_limits<size_t>::max();
		}
		curr = op->operands[0];
	}

	if (curr.isVar()) {
		return curr.index;
	}
	printf("error:%s:%d: expected lvalue\n", __FILE__, __LINE__);
	return std::numeric_limits<size_t>::max();
}


/*Cost cost(ConstOperationSet ops, Operand top, vector<Type> vars) {
	if (not top.isExpr()) {
		return Cost();
	}

	double complexity = 0.0;
	vector<Type> expr;

	for (auto curr = ConstUpIterator(ops, {top}); not curr.done(); ++curr) {
		pair<Type, double> result(Type(0.0, 0.0, 0.0), 0.0);
		vector<Type> args;
		for (auto j = curr->operands.begin(); j != curr->operands.end(); j++) {
			if (j->isConst()) {
				args.push_back(j->cnst.typeOf());
			} else if (j->isVar() and j->index < vars.size()) {
				args.push_back(vars[j->index]);
			} else if (j->isExpr() and j->index < expr.size()) {
				args.push_back(expr[j->index]);
			} else {
				printf("error: variable not defined for expression\n");
				args.push_back(Type());
			}
		}
		result = curr->funcCost(curr->func, args);
		if (curr->exprIndex >= expr.size()) {
			expr.resize(curr->exprIndex+1);
		}
		expr[curr->exprIndex] = result.first;
		complexity += result.second;
	}

	double delay = 0.0;
	if (top.index < expr.size()) {
		delay = expr[top.index].delay;
	}
	return Cost(complexity, delay);
}*/

Operand extract(OperationSet expr, size_t from, vector<size_t> operands) {
	Operation o0 = *expr.getExpr(from);
	Operand result = expr.pushExpr(Operation());
	expr.setExpr(o0.extract(operands, result.index));
	expr.setExpr(o0);
	return result;
}

Expression subExpr(ConstOperationSet e0, Operand top) {
	Expression result(top);
	if (top.isExpr()) {
		Mapping<size_t> m(std::numeric_limits<size_t>::max(), false);
		for (ConstUpIterator i(e0, {top}); not i.done(); ++i) {
			m.set(i->op().index, result.pushExpr(Operation(*i).applyExprs(m)).index);
		}
		result.top.applyExprs(m);
	}
	return result;
}

bool isMember(ConstOperationSet e0, Operand top) {
	while (true) {
		if (not top.isExpr()) {
			return false;
		}

		const Operation *op = e0.getExpr(top.index);
		if (op == nullptr) {
			return false;
		}

		if (op->func == Operation::MEMBER) {
			return true;
		} else if (op->func != Operation::IDENTITY) {
			return false;
		}

		if (op->operands.empty()) {
			return false;
		}

		top = op->operands[0];
	}
	return false;
}

Expression popMember(OperationSet e0, Operand &top) {
	Operand curr = top;
	vector<size_t> remove;
	while (true) {
		if (not curr.isExpr()) {
			return Expression();
		}

		const Operation *op = e0.getExpr(curr.index);
		if (op == nullptr) {
			return Expression();
		}

		if (op->func == Operation::MEMBER) {
			if (op->operands.size() != 2u) {
				return Expression();
			}

			Expression result = subExpr(e0, op->operands[1]);
			top = op->operands[0];
			for (size_t index : remove) {
				e0.eraseExpr(index);
			}
			e0.eraseExpr(curr.index);
			return result;
		} else if (op->func != Operation::IDENTITY or op->operands.empty()) {
			return Expression();
		}

		remove.push_back(curr.index);
		curr = op->operands[0];
	}
	return Expression();
}

// used to replace variables with their encodings during synthesis or
// parameters with their values during template resolution
void substitute(OperationSet expr, std::vector<size_t> from, std::vector<Expression> to) {
	for (auto operand : expr.exprIndex()) {
		Operation operation = *expr.getExpr(operand.index);
		bool modified = false;

		for (auto &arg : operation.operands) {
			if (not arg.isVar()) {
				continue;
			}

			auto pos = find(from.begin(), from.end(), arg.index);
			if (pos == from.end()) {
				continue;
			}

			size_t index = pos - from.begin();
			if (not to[index].top.isExpr()) {
				arg = to[index].top;
				modified = true;
				continue;
			}

			Mapping<size_t> result = expr.appendExpr(to[index]);
			arg = Operand::exprOf(result.map(to[index].top.index));
			modified = true;
		}


		if (modified) {
			expr.setExpr(operation);
		}
	}
}

// Find all "U" constants and replace them with the replaced constant
Expression replaceUnknown(Expression from, Operand value) {
	for (const auto &idx : from.exprIndex()) {
		Operation op = *from.getExpr(idx.index);
		for (auto &operand : op.operands) {
			if (operand.isConst() and operand.cnst.isUnknown()) {
				operand = value;
			}
		}
		from.setExpr(op);
	}
	if (from.top.isConst() and from.top.cnst.isUnknown()) {
		from.top = value;
	}
	return from;
}

// used to replace variables with their encodings during synthesis
void substituteConst(OperationSet expr, Expression to) {
	for (auto operand : expr.exprIndex()) {
		Operation operation = *expr.getExpr(operand.index);
		bool modified = false;

		for (auto &arg : operation.operands) {
			if (not arg.isConst() or arg.cnst.type == Value::LABEL) {
				continue;
			}

			Expression toCopy = replaceUnknown(to, arg);
			if (not toCopy.top.isExpr()) {
				arg = toCopy.top;
				modified = true;
				continue;
			}

			Mapping<size_t> result = expr.appendExpr(toCopy);
			arg = Operand::exprOf(result.map(toCopy.top.index));
			modified = true;
		}

		if (modified) {
			expr.setExpr(operation);
		}
	}
}

static bool canFoldInvocation(const Operation &op) {
	if (op.operands.empty() or not op.operands.front().isConst()) {
		return false;
	}
	// The target supplies the lookup name. Only its arguments must already be resolved.
	const Value &target = op.operands.front().cnst;
	if (target.type != Value::TYPE and target.type != Value::STRUCT) {
		return false;
	}
	return all_of(next(op.operands.begin()), op.operands.end(), [](const Operand &arg) {
		return arg.isConst() and isConcreteParameter(arg.cnst);
	});
}

static bool failedInvocationInput(const Operation &original, const Operation &mapped) {
	for (size_t i = 0; i < mapped.operands.size(); ++i) {
		if (mapped.operands[i].isUndef() and original.operands[i].isExpr()) {
			return true;
		}
	}
	return false;
}

// tidy() does a few things:
// 1. propagate constants
// 2. remove reflexive operations
// 3. remove unitary commutative operations (if not rules)
// 4. remove dangling operations
// 5. merge successive commutative operations
// 6. sort operands into a canonical order for commutative operations
Mapping<Operand> tidy(OperationSet expr, vector<Operand> top, TypeSet types, bool rules, bool requireConcrete) {
	// Start from the top and do depth first search. That zips up the graph for
	// us. First, we need a mapping of index in operations to exprIndex so we
	// don't have to search for the exprIndex each time.

	// DESIGN(edward.bingham) This algorithm assumes that there are no cycles in
	// the graph. So, a directed acyclic graph. If there are cycles, this
	// function will fail silently and produce a result that doesn't sufficiently
	// propagate all constants. The end result should still be functionally
	// equivalent.

	Mapping<Operand> result(Operand::undef(), true);
	vector<size_t> candidates;
	vector<size_t> refcount;

	// Identical checked operations have the same result type. Preserve it on
	// the redirect itself so callers remapping roots also get the signature.
	auto redirect = [&](Operand &use) {
		if (not use.isExpr()) {
			return;
		}
		auto pos = result.fwd.find(use);
		if (pos != result.fwd.end()) {
			Operand &target = pos->second;
			if (target.isExpr() and target.cnst.signature.empty()) {
				target.cnst.signature = use.cnst.signature;
			}
			use = target;
		}
	};

	// cout << ::to_string(exprMap) << " " << exprMapIsDirty << endl;
	// cout << *this << endl;
	auto currIter = UpIterator(expr, top);
	for (; not currIter.done(); ++currIter) {
		Operation curr = *currIter;
		// cout << "start: " << curr << endl;

		Mapping<Operand> step(Operand::undef(), true);
		bool squish = false;

		// flatten/squish unnecessary hierarchy of commutative operations
		for (int i = (int)curr.operands.size()-1; i >= 0; i--) {
			redirect(curr.operands[i]);
			Operand op = curr.operands[i];
			if (op.isExpr()) {
				auto opExpr = expr.getExpr(op.index);
				if (curr.isCommutative() and opExpr->func == curr.func) {
					curr.operands.erase(curr.operands.begin() + i);
					curr.operands.insert(curr.operands.begin() + i, opExpr->operands.begin(), opExpr->operands.end());
					squish = true;
				} else {
					if (op.index >= refcount.size()) {
						refcount.resize(op.index+1, 0u);
					}
					refcount[op.index]++;
				}
			}
		}
		// cout << "squish: " << curr << endl;

		curr.tidy();
		// cout << "tidy: " << curr << endl;
		if (squish) {
			// cout << "setting expr" << endl;
			expr.setExpr(curr);
		}
		// cout << "replaced: " << curr << endl;

		// Only resolved operations may participate on either side of a comparison.
		bool comparable = not curr.hasUnresolvedIdentity();
		bool unary = curr.func != Operation::CALL and curr.func != Operation::MEMBER_CALL
			and curr.func != Operation::INVOKE and curr.func != Operation::TYPED_ARRAY
			and curr.operands.size() == 1u;
		if (curr.func == Operation::INVOKE and not types.empty() and canFoldInvocation(curr)) {
			Value resolved = curr.evaluateConstExpr({}, types);
			step.set(curr.op(), resolved.isUndef() ? Operand::undef() : Operand(resolved));
		} else if (curr.func == Operation::INVOKE and failedInvocationInput(*currIter, curr)) {
			// The inner invocation already reported the failure.
			step.set(curr.op(), Operand::undef());
		} else if (curr.func == Operation::INVOKE and requireConcrete) {
			string reason = types.empty() ? "missing type registry" : "unresolved target or arguments";
			internal("", "cannot resolve " + curr.to_string() + " (" + reason + ")", __FILE__, __LINE__);
			step.set(curr.op(), Operand::undef());
		} else if (unary and curr.operands[0].isConst()) {
			// cout << "found const " << curr.op() << " = " << curr << endl;
			step.set(curr.op(), Operation::evaluate(curr.func, {curr.operands[0].get()}, types).val);
		} else if (unary and (curr.isReflexive()
			or (not rules and curr.isCommutative()))) {
			// replace reflexive expressions
			// cout << "found reflex " << curr.op() << " = " << curr.operands[0] << endl;
			step.set(curr.op(), curr.operands[0]);
		} else if (comparable) {
			for (size_t candidate : candidates) {
				if (curr == *expr.getExpr(candidate)) {
					step.set(curr.op(), Operand::exprOf(candidate));
					break;
				}
			}
		}

		result *= step;
		if (step.mapsTo(curr.op())) {
			expr.setExpr(curr);
			if (comparable) {
				candidates.push_back(curr.exprIndex);
			}
		}
	}

	for (auto i = top.begin(); i != top.end(); i++) {
		redirect(*i);
		if (i->isExpr()) {
			if (i->index >= refcount.size()) {
				refcount.resize(i->index+1, 0u);
			}
			refcount[i->index]++;
		}
	}

	// TODO(edward.bingham) This ends up being an N^2 algorithm because each
	// erase invalidates the expr mapping... This needs to be a bit more elegant.
	vector<Operand> index = expr.exprIndex();
	for (auto i = index.begin(); i != index.end(); i++) {
		if (not result.mapsTo(*i)) {
			expr.eraseExpr(i->index);
		} else if (not currIter.getSeen(i->index) or i->index >= refcount.size() or refcount[i->index] == 0u) {
			expr.eraseExpr(i->index);
			result.update(*i, Operand::undef());
		}
	}

	// cout << "done: " << *this << endl;

	return result;

	// TODO(edward.bingham) reorder operations into a canonical order

	// for each expression, we need to know if it depends on another
	// expression. If so, then the dependency must come first.
	/*vector<vector<size_t> > depend(operations.size());
	for (int i = 0; i < (int)operations.size(); i++) {
		for (auto j = operations[i].begin(); j != operations[i].end(); j++) {
			if (j->isExpr()) {
				depend[i].insert(depend[i].end(), depend[j->index].begin(), depend[j->index].end());
				depend[i].push_back(j->index);
			}
		}
		sort(depend[i].begin(); depend[i].end());
		depend[i].erase(unique(depend[i].begin(), depend[i].end()), depend[i].end());
	}

	// Remapping is an expensive operation, so lets figure out the
	// mapping first before we start swapping indices in the actual
	// expression.
	vector<size_t> mapping(operations.size());
	for (size_t i = 0; i < mapping.size(); i++) {
		mapping[i] = i;
	}

	// One expression A is less than another B if
	// 1. B depends on A
	// 2. A's operation is less than B's
	// 3. Their operations are not commutative 

	for (size_t i = 1; i < mapping.size(); i++) {
		size_t mi = mapping[i];
		size_t j = i;
		for (; j > 0; j--) {
			size_t mj = mapping[j-1];
			// If operation i depends on operation j-1, then it must be greater
			if (find(depend[mi].begin(), depend[mi].end(), mj) != depend[mi].end()
				or operations[mi].func > operations[mj].func) {
				break;
			} else if (operations[mi].func < operations[mj].func) {
				continue;
			}

			
		}
	}*/

	// 1. identify a mapping from expression index -> expression index
	//   a. determine recursively if one expression should be placed before another
	//   b. use that to order expressons from left to right in the operands in a way that is unaffected by expression index
	//   c. order the expressions for post-order traversal
	// 2. apply that mapping and update all indices

	// TODO(edward.bingham) create hash function on expression for insertion into hash map
}

// TODO(edward.bingham) I need a way to canonicalize expressions and hash
// them so that I can do the state search algorithm.
//
// TODO(edward.bingham) rules aren't currently able to match with a variable
// number of operands. I need to create a comprehension functionality to
// support those more complex matches.
//
// TODO(edward.bingham) look into "tree automata" and "regular tree grammar"
// as a form of regex for trees instead of sequences.

struct Leaf {
	Operand to;
	Operand from;
	std::vector<size_t> sub;

	Leaf(Operand to, Operand from, std::vector<size_t> sub=std::vector<size_t>()) {
		this->to = to;
		this->from = from;
		this->sub = sub;
	}

	~Leaf() {
	}
};

ostream &operator<<(ostream &os, const Leaf &leaf) {
	os << leaf.from << ::to_string(leaf.sub) << " -> " << leaf.to;
	return os;
}

struct Matcher {
	Matcher(ConstOperationSet source, const RuleSet &rules) : source(source), rules(rules) {}
	~Matcher() {}

	ConstOperationSet source;
	const RuleSet &rules;
	Match match;
	vector<Leaf> leaves;

	bool map(Operation fromOp, Operand to) {
		if (to.isConst()) {
			if (fromOp.func != Operation::IDENTITY or fromOp.operands.size() != 1u) {
				return false;
			}
			const Operand &from = fromOp.operands[0];
			return from.isConst()
				and (areSame(from.cnst, to.cnst)
					or (from.cnst.isValid()
						and to.cnst.isUnknown()));
		} else if (to.isVar()) {
			auto ins = match.vars.insert({to.index, fromOp});
			return ins.second or fromOp == ins.first->second;
		} else if (to.isExpr() and fromOp.func == Operation::IDENTITY) {
			for (const Operand &from : fromOp.operands) {
				if (not from.isExpr()) {
					return false;
				}
				auto fromExpr = source.getExpr(from.index);
				auto toExpr = rules.sub.getExpr(to.index);
				if (fromExpr->func != toExpr->func or fromExpr->numParams != toExpr->numParams
					or fromExpr->operands.size() < toExpr->operands.size()) {
					return false;
				}
			}
			return true;
		} else if (to.isExpr()) {
			auto toExpr = rules.sub.getExpr(to.index);
			return fromOp.func == toExpr->func and fromOp.numParams == toExpr->numParams
				and fromOp.operands.size() >= toExpr->operands.size();
		}
		return false;
	}
};

void tryInitialMapping(vector<Matcher> &stack, ConstOperationSet ops, const RuleSet &rules, const Operand &match, const Operand &from, const Operand &to) {
	Matcher next(ops, rules);
	if (next.map(match, from)) {
		next.match.expr = match.index;
		next.match.replace = to;
		next.leaves.push_back(Leaf(from, match));
		stack.push_back(next);
	}
}

// pin - these expression IDs cannot be contained in a match except at the very
// top of the match. These must be preserved through a replace.
vector<Match> search(ConstOperationSet ops, vector<Operand> pin, const RuleSet &rules, size_t count, bool fwd, bool bwd) {
	vector<Matcher> stack;

	// search through the rules and add all of the matching starts
	for (const Operand &op : ops.exprIndex()) {
		for (const Rule &rule : rules.rules) {
			tryInitialMapping(stack, ops, rules, op, rule.left, rule.right); // map left to right
			if (not rule.directed) {
				tryInitialMapping(stack, ops, rules, op, rule.right, rule.left); // map right to left
			}
		}
	}

	//cout << "Search:" << endl;
	//for (int i = 0; i < (int)stack.size(); i++) {
	//	cout << "Stack " << i << ": " << stack[i].match << " " << ::to_string(stack[i].leaves) << endl;
	//}
	// Find expression matches with depth-first search
	vector<Match> result;
	while (not stack.empty()) {
		Matcher curr = stack.back();
		stack.pop_back();

		Leaf leaf = curr.leaves.back();
		curr.leaves.pop_back();

		//cout << "Curr: " << curr.match << " leaf=" << leaf << endl;
		//cout << "Leaves: " << ::to_string(curr.leaves) << endl;

		if (leaf.to.isExpr()) {
			auto fOp = ops.getExpr(leaf.from.index);
			auto tOp = rules.sub.getExpr(leaf.to.index);

			if (vector_intersects_unsorted(fOp->operands, pin)) {
				continue;
			}

			bool commute = tOp->isCommutative();
			bool structured = tOp->isStructured();
			if (commute and tOp->operands.size() == 1u) {
				//cout << "Elastic Commutative" << endl;
				Matcher next = curr;
				if (next.map(Operation(Operation::IDENTITY, fOp->operands), tOp->operands[0])) {
					for (size_t i = 0; i < fOp->operands.size(); i++) {
						next.leaves.push_back(Leaf(tOp->operands[0], fOp->operands[i]));
					}

					if (next.match.top.empty()) {
						for (size_t i = 0; i < fOp->operands.size(); i++) {
							next.match.top.push_back(i);
						}
					}
					stack.push_back(next);
				}
			} else {
				// TODO(edward.bingham) maybe I need an operand to represent "all other operands"?

				// at top, I don't need the groups to be collectively exhausive, otherwise I do
				// if not commutative, the groups need to be consecutive/cohesive. Otherwise, they can be any order
				// variables can always match any number of operands (a sub expr)
				// constants can only match one operand
				// expressions can match any number of operands, but only if commutative? otherwise, they can only match one

				std::vector<size_t> lo, hi;
				for (const Operand &op : tOp->operands) {
					lo.push_back(1);
					if (op.isVar() or (commute and op.isExpr())) {
						hi.push_back(0);
					} else {
						hi.push_back(1);
					}
				}

				for (PartitionIterator part(fOp->operands.size(), lo, hi, not curr.match.top.empty() or structured); not part.done(); part.nextPart()) {
					Matcher next = curr;
					const auto &it = part.get();

					//cout << "Looking at [";
					bool found = true;
					for (size_t i = 0; i < it.size() and found; i++) {
						std::vector<Operand> fromOps;
						//cout << ::to_string(it[i]) << "(";
						for (size_t j = 0; j < it[i].size(); j++) {
							//cout << fOp->operands[it[i][j]] << "==" << tOp->operands[i] << " ";
							next.leaves.push_back(Leaf(tOp->operands[i], fOp->operands[it[i][j]]));
							fromOps.push_back(fOp->operands[it[i][j]]);
						}
						//cout << ") ";
						if (fromOps.size() == 1u) {
							found = next.map(fromOps[0], tOp->operands[i]);
						} else {
							found = next.map(Operation(fOp->func, fromOps), tOp->operands[i]);
						}
					}
					//cout << "] -> ";

					if (found) {
						//cout << "yes" << endl;
						if (next.match.top.empty()) {
							for (size_t i = 0; i < it.size(); i++) {
								next.match.top.insert(next.match.top.end(), it[i].begin(), it[i].end());
							}
						}
						sort(next.match.top.begin(), next.match.top.end());
						next.match.top.erase(unique(next.match.top.begin(), next.match.top.end()), next.match.top.end());
						stack.push_back(next);
					} else {
						//cout << "no" << endl;
					}
				}
			}
		} else if (curr.leaves.empty()) {
			//cout << "Found " << curr.match << endl;
			result.push_back(curr.match);
			if (count != 0 and result.size() >= count) {
				return result;
			}
		} else {
			stack.push_back(curr);
		}
		//cout << endl;
	}
	//cout << "Done" << endl;
	return result;
}

void replace(OperationSet expr, const RuleSet &rules, Match match) {
	if (not match.replace.isExpr()) {
		auto slotPtr = expr.getExpr(match.expr);
		if (slotPtr == nullptr) {
			printf("internal:%s:%d: expression %lu not found\n", __FILE__, __LINE__, match.expr);
			return;
		}
		Operation slot = *slotPtr;

		if (match.top.empty() or match.top.size() == slot.operands.size()) {
			slot.operands.clear();
			slot.func = Operation::OpType::IDENTITY;
			slot.numParams = 0;
			match.top.push_back(0);
		} else {
			// If this match doesn't cover all operands, we only want to replace
			// the ones that are covered.
			for (int i = (int)match.top.size()-1; i >= 0; i--) {
				slot.operands.erase(slot.operands.begin() + match.top[i]);
			}
			match.top.erase(match.top.begin()+1, match.top.end());
		}

		if (match.replace.isVar()) {
			auto v = match.vars.find(match.replace.index);
			if (v != match.vars.end()) {
				if (v->second.func == Operation::IDENTITY) {
					slot.operands.insert(
						slot.operands.begin()+match.top[0],
						v->second.operands.begin(), v->second.operands.end());
				} else {
					slot.operands.insert(
						slot.operands.begin()+match.top[0],
						expr.pushExpr(v->second));
				}
			} else {
				printf("variable not mapped\n");
			}
		} else {
			slot.operands.insert(
				slot.operands.begin()+match.top[0],
				match.replace);
		}

		expr.setExpr(slot);
	} else {
		//cout << "top=e" << match.expr << endl;
		if (match.replace.isExpr()
			and rules.sub.getExpr(match.replace.index)->func != expr.getExpr(match.expr)->func
			and match.top.size() < expr.getExpr(match.expr)->operands.size()) {
			// We matched to a commutative operation and we need to collapse the
			// matched operands to the output of our expression.
			match.expr = extract(expr, match.expr, match.top).index;
			int sz = match.top.size();
			match.top.clear();
			for (int i = 0; i < sz; i++) {
				match.top.push_back(i);
			}
		}

		//cout << "top=e" << match.expr << endl;
		//cout << "after insert: " << expr.cast<Expression>().to_string(true) << endl;

		// Iterate over the replacement expression
		map<size_t, size_t> exprMap;
		for (auto curr = ConstDownIterator(rules.sub, {match.replace}); not curr.done(); ++curr) {
			// TODO(edward.bingham) to support elastic operations (wireAnd, booleanAnd, etc):
			//  1. Identify and remember the most recent elastic operation in the replacement rule, assume there cannot be elastic operation inside elastic operation in the replacement rule
			//  2. If we encounter an elastic operation in the replacement rule, pre-walk the replacement rule and identify all variables
			//  3. Lookup those variables and create the appropriate Lattice Iterator, we'll be mapping a single expression in the replacement rule to all of the iterations of the lattice
			//  4. Create those operations and insert them into the exprMap, for each operation, also keep track of the variable assignments
			//  5. When exprMap has more than one entry, replicate the replacement across the operations.

			// Along the way, compute the exprIndex mapping
			auto pos = exprMap.insert({curr->exprIndex, 0});
			if (pos.second) {
				if (match.top.empty()) {
					pos.first->second = expr.pushExpr(Operation()).index;
				} else {
					pos.first->second = match.expr;
				}
			}
			auto slotPtr = expr.getExpr(pos.first->second);
			if (slotPtr == nullptr) {
				printf("internal:%s:%d: expression %lu not found\n", __FILE__, __LINE__, pos.first->second);
				return;
			}
			Operation slot = *slotPtr;

			slot.func = curr->func;
			slot.numParams = curr->numParams;
			size_t ins = 0;
			if (match.top.empty()) {
				slot.operands.clear();
			} else {
				for (int i = (int)match.top.size()-1; i >= 0; i--) {
					slot.operands.erase(slot.operands.begin() + match.top[i]);
				}
				ins = match.top[0];
			}

			for (auto op = curr->operands.begin(); op != curr->operands.end(); op++) {
				if (op->isExpr()) {
					pos = exprMap.insert({op->index, 0});
					if (pos.second) {
						pos.first->second = expr.pushExpr(Operation()).index;
					}
					
					slot.operands.insert(
						slot.operands.begin()+ins,
						Operand::exprOf(pos.first->second));
					++ins;
				} else if (op->isVar()) {
					auto v = match.vars.find(op->index);
					if (v != match.vars.end()) {
						// TODO(edward.bingham) copy the expression for every combination of variables?
						if (v->second.func == Operation::IDENTITY) {
							slot.operands.insert(
								slot.operands.begin()+ins,
								v->second.operands.begin(), v->second.operands.end());
							ins += v->second.operands.size();
						} else {
							slot.operands.insert(
								slot.operands.begin()+ins,
								expr.pushExpr(v->second));
							++ins;
						}
					} else {
						printf("variable not mapped\n");
					}
				} else {
					slot.operands.insert(
						slot.operands.begin()+ins,
						*op);
					++ins;
				}
			}
			match.top.clear();
			expr.setExpr(slot);
		}
	}
	//cout << "after mapping: " << expr.cast<Expression>().to_string(true) << endl;

	// Let tidy handle the cleanup. There may be other references to these in the DAG

	// cout << "after erase: " << *this << endl;
}

Mapping<Operand> minimize(OperationSet expr, vector<Operand> top, RuleSet rules, Minimizer minimizer) {
	static const RuleSet defaultRules = rewriteCanonical() + rewriteSimple();
	if (rules.empty()) {
		rules = defaultRules;
	}

	//cout << "Rules: " << rules << endl;

	Mapping<Operand> result(Operand::undef(), true);

	{
		result *= tidy(expr, top);
		top = result.map(top);
		//cout << "Canon: " << ::to_string(top) << " " << expr.cast<Expression>().to_string(true) << endl << endl;
	}

	if (minimizer) {
		Mapping<Operand> sub2 = minimizer(expr, top);
		top = sub2.map(top);
		result *= sub2;
		//cout << "Custom: " << ::to_string(top) << " " << expr.cast<Expression>().to_string(true) << endl << endl;
	}

	vector<Match> tokens = search(expr, top, rules, 1u);
	while (not tokens.empty()) {
		//cout << "Expr: " << ::to_string(top) << " " << expr.cast<Expression>().to_string(true) << endl;
		//cout << "Match: " << ::to_string(tokens) << endl;
		replace(expr, rules, tokens.back());
		//cout << "Replace: " << expr.cast<Expression>().to_string(true) << endl;
		{
			Mapping<Operand> sub = tidy(expr, top);
			top = sub.map(top);
			result *= sub;
		}
		//cout << "Canon: " << ::to_string(top) << " " << expr.cast<Expression>().to_string(true) << endl << endl;

		if (minimizer) {
			Mapping<Operand> sub2 = minimizer(expr, top);
			top = sub2.map(top);
			result *= sub2;
			//cout << "Custom: " << ::to_string(top) << " " << expr.cast<Expression>().to_string(true) << endl << endl;
		}
		
		tokens = search(expr, top, rules, 1u);
	}

	// TODO(edward.bingham) Then I need to implement encoding
	// Use the unidirectional expression rewrite system?
	// propagate validity?
	
	return result;
}

/*Expression espresso(Expression expr, vector<Type> vars, Expression directed, Expression undirected) {
	static const Expression rules = rewriteUndirected();
	if (undirected.operations.empty()) {
		undirected = rules;
	}

	// TODO(edward.bingham) Implement the bidirectional search function to search
	// rule applications that minimize the cost function but then apply all of
	// the unidirectional rules in between

	// TODO(edward.bingham) Create a set of unidirectional rewrite rules to
	// change wire operators into arithmetic operators, and then a set of
	// unidirectional rules to switch them back

	// TODO(edward.bingham) Tie this all together into an easy-to-use
	// minimization system.

	//Expression result;
	//Cost best(1e20, 1e20);
	expr.minimize(directed);

	/ *vector<pair<Cost, Expression> > stack;
	stack.push_back({expr.cost(vars), expr});
	while (not stack.empty()) {
		pair<Cost, Expression> curr = stack.back();
		stack.pop_back();

		vector<Expression::Match> opts = curr.second.search(undirected);
		for (auto i = opts.begin(); i != opts.end(); i++) {
			Expression next = curr.second;
			next.replace(undirected, *i);
			Cost cost = next.cost(vars);
			stack.push_back({cost, next});
		}
	}* /

	return expr;
}*/

}
