#include "algorithm.h"

#include <common/standard.h>
#include <common/text.h>
#include <common/combinatoric.h>
#include <common/message.h>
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
		if (i->isExpr() and not getSeen(i->index)) {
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

bool Match::validPositions(size_t arity) const {
	for (size_t i = 0; i < top.size(); ++i) {
		if (top[i] >= arity or (i > 0 and top[i-1] >= top[i])) {
			return false;
		}
	}
	return true;
}

bool Match::coversAll(size_t arity) const {
	return top.empty() or top.size() == arity;
}

ostream &operator<<(ostream &os, Match m) {
	os << "e" << m.expr << ::to_string(m.top) << " -> " << "rules:" << m.replace << ".map(v" << ::to_string(m.vars) << ")";
	return os;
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
	Operand result = Operand::undef();
	vector<bool> invalidated;
	for (UpIterator it(expr, expr.exprIndex()); not it.done(); ++it) {
		bool modified = it->exprIndex == from;
		for (const auto &arg : it->operands) {
			if (arg.isExpr() and arg.index < invalidated.size() and invalidated[arg.index]) {
				modified = true;
				break;
			}
		}
		if (not modified) {
			continue;
		}

		Operation operation = *it;
		if (operation.exprIndex == from) {
			result = expr.pushExpr(Operation());
			expr.setExpr(operation.extract(operands, result.index));
		} else {
			operation.signature = Signature(Signature::UNKNOWN);
		}
		if (operation.exprIndex >= invalidated.size()) {
			invalidated.resize(operation.exprIndex + 1, false);
		}
		invalidated[operation.exprIndex] = true;
		expr.setExpr(operation);
	}
	return result;
}

Expression subExpr(ConstOperationSet e0, Operand top) {
	Expression result(top);
	if (top.isExpr()) {
		Mapping<size_t> m(std::numeric_limits<size_t>::max(), false);
		for (ConstUpIterator i(e0, {top}); not i.done(); ++i) {
			m.set(i->op().index, result.pushExpr(Operation(*i).renumberExprs(m)).index);
		}
		result.top.renumberExprs(m);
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
template <typename Replace>
static void substituteInputs(OperationSet expr, Replace replace) {
	// Visit original producers before their consumers, including disconnected roots.
	vector<bool> invalidated;
	// Mappings can redirect a later edge from or to an edited producer.
	// Keep the original signatures available until all edges are checked.
	vector<Operation> edits;
	for (UpIterator it(expr, expr.exprIndex()); not it.done(); ++it) {
		Operation operation = *it;
		bool modified = false;

		for (auto &arg : operation.operands) {
			if (arg.isExpr() and arg.index < invalidated.size() and invalidated[arg.index]) {
				modified = true;
			}
			if (replace(arg)) {
				modified = true;
			}
		}

		if (modified) {
			if (operation.exprIndex >= invalidated.size()) {
				invalidated.resize(operation.exprIndex + 1, false);
			}
			invalidated[operation.exprIndex] = true;
			operation.signature = Signature(Signature::UNKNOWN);
			edits.push_back(std::move(operation));
		}
	}
	for (auto &operation : edits) {
		expr.setExpr(std::move(operation));
	}
}

void substitute(OperationSet expr, const Mapping<Operand> &mapping) {
	substituteInputs(expr, [&](Operand &arg) {
		if (not arg.isVar() and not arg.isExpr()) {
			return false;
		}
		Operand replacement = mapping.map(arg);
		if (replacement == arg or not arg.signature(expr).checkSubstitution(replacement.signature(expr))) {
			return false;
		}
		arg = replacement;
		return true;
	});
}

void substitute(OperationSet expr, std::vector<size_t> from, std::vector<Expression> to) {
	substituteInputs(expr, [&](Operand &arg) {
		if (not arg.isVar()) {
			return false;
		}
		auto pos = find(from.begin(), from.end(), arg.index);
		if (pos == from.end()) {
			return false;
		}

		const Expression &replacement = to[pos - from.begin()];
		if (not arg.signature().checkSubstitution(replacement.top.signature(replacement))) {
			return false;
		}
		if (replacement.top.isExpr()) {
			Mapping<size_t> result = expr.appendExpr(replacement);
			arg = Operand::exprOf(result.map(replacement.top.index));
		} else {
			arg = replacement.top;
		}
		return true;
	});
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

static bool failedInvocationInput(const Operation &original, const Operation &mapped) {
	for (size_t i = 0; i < mapped.operands.size(); ++i) {
		if (mapped.operands[i].isUndef() and original.operands[i].isExpr()) {
			return true;
		}
	}
	return false;
}

static bool canForwardUnary(OperationSet ops, const Operation &curr) {
	if (curr.preservesReference()) return true;
	Operand input = curr.operands.front();
	if (input.isExpr() and not curr.signature.empty()) {
		const auto &source = ops.getExpr(input.index)->signature;
		if (source.empty() or source != curr.signature) return false;
	}
	// Follow selections to distinguish stored data from computed values.
	while (input.isExpr()) {
		auto op = ops.getExpr(input.index);
		if (op->isCall()) return false;
		if (op->func == Operation::STRUCT and op->signature.kind == Signature::ANONYMOUS) return false;
		if (not op->preservesReference()) return true;
		if (op->operands.empty()) return false;
		input = op->operands.front();
	}
	return not input.isVar();
}

// tidy() does a few things:
// 1. propagate constants
// 2. remove single-input identities, preserving elastic rule patterns
// 3. remove dangling operations
// 4. flatten nested associative operations
// 5. sort operands into a canonical order for commutative operations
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

	// cout << ::to_string(exprMap) << " " << exprMapIsDirty << endl;
	// cout << *this << endl;
	auto currIter = UpIterator(expr, top);
	for (; not currIter.done(); ++currIter) {
		Operation curr = *currIter;
		// cout << "start: " << curr << endl;

		Mapping<Operand> step(Operand::undef(), true);
		bool squish = false;

		// Flatten nested applications of the same associative operator.
		for (int i = (int)curr.operands.size()-1; i >= 0; i--) {
			Operand &op = curr.operands[i];
			if (op.isExpr()) {
				op = result.map(op);
			}
			if (op.isExpr()) {
				auto opExpr = expr.getExpr(op.index);
				if (curr.isAssociative() and opExpr->func == curr.func) {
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
		bool unary = not curr.isCall()
			and curr.func != Operation::INVOKE and curr.func != Operation::ARRAY
			and curr.operands.size() == 1u;
		// A unary wire reduction reads validity. Rule patterns still capture groups.
		if (unary and not rules and curr.isWireGate()) {
			curr.func = Operation::VALIDITY;
		}
		if (curr.func == Operation::INVOKE and not types.empty() and curr.canFoldInvocation()) {
			Value resolved = curr.evaluateConstExpr({}, types);
			step.set(curr.op(), resolved.isUndef() ? Operand::undef() : Operand(resolved));
		} else if (curr.func == Operation::INVOKE and failedInvocationInput(*currIter, curr)) {
			// The inner invocation already reported the failure.
			step.set(curr.op(), Operand::undef());
		} else if (curr.func == Operation::INVOKE and requireConcrete) {
			string reason = types.empty() ? "missing type registry" : "unresolved target or arguments";
			internal("", "cannot resolve " + curr.to_string() + " (" + reason + ")", __FILE__, __LINE__);
			step.set(curr.op(), Operand::undef());
		} else if (unary and curr.canFoldConstant(curr.operands[0])) {
			Value folded = curr.evaluate(State(), {}, types).val;
			if (folded.signature.isUnconstrained()) {
				folded.signature = Signature(Signature::UNKNOWN);
			}
			step.set(curr.op(), folded);
		} else if (unary and not curr.operands[0].isConst() and curr.isReflexive()
				and (not rules or not curr.isAssociative())
				and canForwardUnary(expr, curr)) {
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
		if (i->isExpr()) {
			*i = result.map(*i);
		}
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
static vector<Match> search(ConstOperationSet ops, const vector<Operand> &pin, const RuleSet &rules,
		size_t count, bool fwd, bool bwd, bool preserveUnconstrained) {
	if (not fwd and not bwd) {
		return {};
	}
	vector<Matcher> stack;

	// A structural rule can introduce a concrete cast or expose a concrete gate
	// input. Replacing a dependency also invalidates the signature guarding its
	// consumer on the next iteration. Keep the entire computation intact.
	auto indices = ops.exprIndex();
	vector<Operand> open;
	if (preserveUnconstrained) {
		for (const Operand &op : indices) {
			if (ops.getExpr(op.index)->signature.isUnconstrained()) open.push_back(op);
		}
	}
	ConstUpIterator protectedOps(ops, open);
	while (not protectedOps.done()) ++protectedOps;

	// search through the rules and add all of the matching starts
	for (const Operand &op : indices) {
		if (protectedOps.getSeen(op.index)) continue;
		for (const Rule &rule : rules.rules) {
			if (fwd) {
				tryInitialMapping(stack, ops, rules, op, rule.left, rule.right);
			}
			if (bwd and not rule.directed) {
				tryInitialMapping(stack, ops, rules, op, rule.right, rule.left);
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

		if (curr.leaves.empty()) {
			result.push_back(curr.match);
			if (count != 0 and result.size() >= count) {
				return result;
			}
			continue;
		}

		Leaf leaf = curr.leaves.back();
		curr.leaves.pop_back();

		//cout << "Curr: " << curr.match << " leaf=" << leaf << endl;
		//cout << "Leaves: " << ::to_string(curr.leaves) << endl;

		if (leaf.to.isExpr()) {
			auto fOp = ops.getExpr(leaf.from.index);
			auto tOp = rules.sub.getExpr(leaf.to.index);

			if (protectedOps.getSeen(leaf.from.index) or vector_intersects_unsorted(fOp->operands, pin)) {
				continue;
			}

			bool commute = tOp->isCommutative();
			bool structured = tOp->isStructured();
			if (not tOp->isAssociative()) {
				size_t n = tOp->operands.size();
				if (fOp->operands.size() != n) {
					continue;
				}
				// The identity permutation covers the full root in subject order.
				CombinatoricIterator positions(n, n);
				if (curr.match.top.empty()) {
					curr.match.top = positions.get();
				}
				do {
					Matcher next = curr;
					bool found = true;
					for (size_t i = 0; i < n; ++i) {
						const Operand &from = fOp->operands[positions[i]];
						const Operand &to = tOp->operands[i];
						if (not next.map(from, to)) {
							found = false;
							break;
						}
						if (to.isExpr()) {
							next.leaves.emplace_back(to, from);
						}
					}
					if (found) {
						stack.push_back(next);
					}
				} while (commute and n > 1 and positions.nextPerm());
			} else if (commute and tOp->operands.size() == 1u) {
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
		} else {
			stack.push_back(curr);
		}
		//cout << endl;
	}
	//cout << "Done" << endl;
	return result;
}

vector<Match> search(ConstOperationSet ops, vector<Operand> pin, const RuleSet &rules, size_t count, bool fwd, bool bwd) {
	return search(ops, pin, rules, count, fwd, bwd, false);
}

// Build children first so shared subexpressions stay shared within a copy.
// Leave the root for the caller to install at the matched index.
static Operation buildReplacement(OperationSet expr, const RuleSet &rules, Operand root,
		const map<size_t, Operation> &vars) {
	map<size_t, Operand> copied;
	for (ConstUpIterator it(rules.sub, {root}); not it.done(); ++it) {
		Operation op(it->func, vector<Operand>{});
		op.numParams = it->numParams;
		for (const Operand &arg : it->operands) {
			if (arg.isExpr()) {
				op.operands.push_back(copied.at(arg.index));
			} else if (arg.isVar()) {
				auto var = vars.find(arg.index);
				if (var == vars.end()) {
					internal("", "unbound replacement variable", __FILE__, __LINE__);
					return Operation::undef();
				}
				const Operation &binding = var->second;
				if (binding.func == Operation::IDENTITY) {
					op.operands.insert(op.operands.end(), binding.operands.begin(), binding.operands.end());
				} else {
					op.operands.push_back(expr.pushExpr(binding));
				}
			} else {
				op.operands.push_back(arg);
			}
		}
		if (it->op() == root) return op;
		copied[it->exprIndex] = expr.pushExpr(op);
	}
	return Operation::undef();
}

static Operation expandReplacement(OperationSet expr, const RuleSet &rules, const Match &match) {
	const Operation &root = *rules.sub.getExpr(match.replace.index);
	if (not root.isAssociative() or not root.isCommutative() or root.operands.size() != 1
			or not root.operands.front().isExpr()) {
		return buildReplacement(expr, rules, match.replace, match.vars);
	}

	// Each distinct group in the body contributes one dimension. Repeated
	// occurrences of the same variable use the same element in each copy.
	Operand body = root.operands.front();
	vector<size_t> groups, widths;
	for (ConstUpIterator it(rules.sub, {body}); not it.done(); ++it) {
		for (const Operand &arg : it->operands) {
			if (not arg.isVar() or find(groups.begin(), groups.end(), arg.index) != groups.end()) continue;
			auto var = match.vars.find(arg.index);
			if (var != match.vars.end() and var->second.func == Operation::IDENTITY
					and var->second.operands.size() > 1) {
				groups.push_back(arg.index);
				widths.push_back(var->second.operands.size());
			}
		}
	}
	if (groups.empty()) return buildReplacement(expr, rules, match.replace, match.vars);

	Operation result(root.func, vector<Operand>{});
	auto vars = match.vars;
	for (LatticeIterator pos(widths); not pos.done(); pos.next()) {
		for (size_t i = 0; i < groups.size(); ++i) {
			size_t uid = groups[i];
			vars[uid] = Operation(match.vars.at(uid).operands[pos[i]]);
		}
		result.operands.push_back(expr.pushExpr(buildReplacement(expr, rules, body, vars)));
	}
	return result;
}

static bool applyReplacement(OperationSet expr, const RuleSet &rules, Match &match) {
	auto slotPtr = expr.getExpr(match.expr);
	if (slotPtr == nullptr or not match.validPositions(slotPtr->operands.size())) {
		internal("", "invalid replacement target or operand positions", __FILE__, __LINE__);
		return false;
	}
	bool whole = match.coversAll(slotPtr->operands.size());
	if (not match.replace.isExpr()) {
		Operation slot = *slotPtr;

		if (whole) {
			slot.operands.clear();
			slot.func = Operation::OpType::IDENTITY;
			slot.numParams = 0;
			match.top = {0};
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

		slot.signature = Signature(Signature::UNKNOWN);
		expr.setExpr(slot);
	} else {
		bool extracted = not whole and rules.sub.getExpr(match.replace.index)->func != slotPtr->func;
		if (extracted) {
			// We matched to a commutative operation and we need to collapse the
			// matched operands to the output of our expression.
			match.expr = extract(expr, match.expr, match.top).index;
		}

		Operation replacement = expandReplacement(expr, rules, match);
		if (not whole and not extracted) {
			Operation slot = *expr.getExpr(match.expr);
			for (auto i = match.top.rbegin(); i != match.top.rend(); ++i) {
				slot.operands.erase(slot.operands.begin() + *i);
			}
			slot.operands.insert(slot.operands.begin() + match.top.front(),
				replacement.operands.begin(), replacement.operands.end());
			slot.signature = Signature(Signature::UNKNOWN);
			expr.setExpr(slot);
		} else {
			replacement.exprIndex = match.expr;
			expr.setExpr(replacement);
		}
		// Extraction already invalidated the outer operation and its consumers.
		if (extracted) {
			return true;
		}
	}

	// The matched index stays the same, so follow dependencies from every live root.
	vector<bool> invalidated(match.expr + 1, false);
	invalidated[match.expr] = true;
	for (UpIterator it(expr, expr.exprIndex()); not it.done(); ++it) {
		for (const auto &arg : it->operands) {
			if (arg.isExpr() and arg.index < invalidated.size() and invalidated[arg.index]) {
				Operation consumer = *it;
				if (consumer.exprIndex >= invalidated.size()) {
					invalidated.resize(consumer.exprIndex + 1, false);
				}
				invalidated[consumer.exprIndex] = true;
				consumer.signature = Signature(Signature::UNKNOWN);
				expr.setExpr(consumer);
				break;
			}
		}
	}
	return true;
}

void replace(OperationSet expr, const RuleSet &rules, Match match) {
	applyReplacement(expr, rules, match);
}

void replace(OperationSet expr, const RuleSet &rules, Match match, vector<Operand> &roots,
		const vector<Signature> &variables, TypeSet types, CallerConstExpr caller) {
	// Include intermediate results as temporary roots so their inferred types
	// survive folding even when the operations themselves are erased.
	map<size_t, Signature> previous;
	for (UpIterator it(expr, roots); not it.done(); ++it) {
		bool affected = it->exprIndex == match.expr;
		for (const Operand &arg : it->operands) {
			if (arg.isExpr() and previous.count(arg.index)) {
				affected = true;
				break;
			}
		}
		if (affected) {
			previous.emplace(it->exprIndex, it->signature);
		}
	}
	if (not previous.count(match.expr)) {
		internal("", "replacement target is unreachable from the supplied roots", __FILE__, __LINE__);
		return;
	}

	if (not applyReplacement(expr, rules, match)) {
		return;
	}
	size_t live = roots.size();
	for (const auto &entry : previous) {
		roots.push_back(Operand::exprOf(entry.first));
	}
	auto inferred = checkTypes(expr, roots, variables, types, caller);
	roots.resize(live);

	size_t i = live;
	for (const auto &[index, before] : previous) {
		const Signature &after = inferred[i++];
		if (before.empty() or after.empty()) {
			internal("", "cannot verify replacement at unchecked operation " + std::to_string(index), __FILE__, __LINE__);
			continue;
		}
		if (before == after) {
			continue;
		}
		if (before.isConcrete() and after.isConcrete() and before.accommodates(after) and not types.empty()) {
			// Ask for the original specialization in the new result's family.
			Signature encoding = before;
			encoding.id = -1;
			Signature original = types.resolveNumeric(after.id, encoding);
			if (not original.empty() and original == before) {
				continue;
			}
		}
		internal("", "replacement changed operation " + std::to_string(index)
			+ " from type " + std::to_string(before.id) + " (width " + std::to_string(before.width)
			+ ") to incompatible type " + std::to_string(after.id) + " (width "
			+ std::to_string(after.width) + ")", __FILE__, __LINE__);
	}
}

Mapping<Operand> minimize(OperationSet expr, vector<Operand> top, RuleSet rules, Minimizer minimizer) {
	static const RuleSet defaultRules = rewriteCanonical() + rewriteSimple();
	const bool useDefaults = rules.empty();
	if (useDefaults) {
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

	vector<Match> tokens = search(expr, top, rules, 1u, true, true, useDefaults);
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
		
		tokens = search(expr, top, rules, 1u, true, true, useDefaults);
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
