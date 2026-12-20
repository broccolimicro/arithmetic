#include "rewrite.h"
#include "algorithm.h"
#include "expression.h"
#include <common/text.h>

namespace arithmetic {

Rule::Rule() {
	directed = true;
}

Rule::Rule(Operand left, Operand right, bool directed) {
	this->left = left;
	this->right = right;
	this->directed = directed;
}

Rule::~Rule() {
}

ostream &operator<<(ostream &os, const Rule &r) {
	os << r.left << (r.directed ? ">" : "=") << r.right << endl;
	return os;
}

RuleSet::RuleSet() {
}

RuleSet::RuleSet(std::initializer_list<Expression> lst) {
	for (auto e = lst.begin(); e != lst.end(); e++) {
		if (not verifyRuleFormat(*e, e->top, true)) {
			continue;
		}

		Operation rule = *sub.getExpr(sub.appendExpr(e->sub).map(e->top.index));
		if (rule.func == Operation::EQUAL) {
			rules.push_back(Rule(rule.operands[0], rule.operands[1], false));
		} else if (rule.func == Operation::GREATER) {
			rules.push_back(Rule(rule.operands[0], rule.operands[1], true));
		} else if (rule.func == Operation::LESS) {
			rules.push_back(Rule(rule.operands[1], rule.operands[0], true));
		}
	}

	Mapping<Operand> m = arithmetic::tidy(sub, top(), TypeSet(), true);
	for (auto i = rules.begin(); i != rules.end(); i++) {
		i->left = m.map(i->left);
		i->right = m.map(i->right);
	}
}

RuleSet::~RuleSet() {
}

bool RuleSet::empty() const {
	return rules.empty();
}

vector<Operand> RuleSet::top() const {
	vector<Operand> result;
	for (auto i = rules.begin(); i != rules.end(); i++) {
		if (i->left.isExpr()) {
			result.push_back(i->left);
		}
		if (i->right.isExpr()) {
			result.push_back(i->right);
		}
	}

	sort(result.begin(), result.end());
	result.erase(unique(result.begin(), result.end()), result.end());
	return result;
}

RuleSet &RuleSet::operator+=(const RuleSet &r1) {
	Mapping<size_t> m = sub.appendExpr(r1.sub);
	for (int i = 0; i < (int)r1.rules.size(); i++) {
		Rule r = r1.rules[i];
		r.left.renumberExprs(m);
		r.right.renumberExprs(m);
		rules.push_back(r);
	}
	return *this;
}


bool verifyRuleFormat(ConstOperationSet ops, Operand i, bool msg) {
	// ==, <, >
	if (not i.isExpr()) {
		if (msg) printf("internal:%s:%d: invalid format for rule\n", __FILE__, __LINE__);
		return false;
	}
	auto j = ops.getExpr(i.index);
	if (j == nullptr
		or j->operands.size() != 2u
		or (j->func != Operation::EQUAL
		and j->func != Operation::LESS
		and j->func != Operation::GREATER)) {
		if (msg) printf("internal:%s:%d: invalid format for rule\n", __FILE__, __LINE__);
		return false;
	}
	return true;
}

RuleSet operator+(RuleSet r0, const RuleSet &r1) {
	return (r0+=r1);
}

ostream &operator<<(ostream &os, const RuleSet &r) {
	os << r.sub;
	
	for (int i = 0; i < (int)r.rules.size(); i++) {
		os << i << ": " << r.rules[i].left << "(" << to_string(r.sub, r.rules[i].left, false) << ")" << (r.rules[i].directed ? ">" : "=") << r.rules[i].right << "(" << to_string(r.sub, r.rules[i].right, false) << ")" << endl;
	}
	return os;
}

RuleSet rewriteCanonical() {
	Expression a = Expression::varOf(0);
	Expression b = Expression::varOf(1);
 
	return RuleSet({
		(a-b) > (a+(-b)),
		//(a/b) > (a*inv(b)),
		(a > b) > isNegative(b+(-a)),
		(a >= b) > not isNegative(a+(-b)),
		(a < b) > isNegative(a+(-b)),
		(a <= b) > not isNegative(b+(-a)),
	});
}

RuleSet rewriteSimple() {
	Expression a = Expression::varOf(0);
	Expression b = Expression::varOf(1);
	Expression c = Expression::varOf(2);

	Expression X = Expression::X();
	Expression gnd = Expression::gnd();
	Expression vdd = Expression::vdd();

	Expression validA = cast("bool", isValid(a));
	Expression validB = cast("bool", isValid(b));
	Expression falseWhenValid = sync(cast("bool", Expression::boolOf(false)), a);

	return RuleSet({
		// Synchronization gates validity only. Validate destinations before minimizing.
		isValid(sync(a,b)) > (a & b),
		sync(a,isValid(b)) > sync(a,b),
		sync(a,vdd) > a,
		sync(a,a) > a,
		sync(sync(a,b),b) > sync(a,b),
		sync(sync(a,b),c) > sync(a,b & c),

		// Wire identity rules
		(~(~a)) > (isValid(a)),
		(isValid(~a)) > (~a),
		(~isValid(a)) > (~a),
		(isValid(isValid(a))) > (isValid(a)),

		(isValid(a) & b) > (a & b),
		(isValid(a & b)) > (a & b),

		(isValid(a) | b) > (a | b),
		(isValid(a | b)) > (a | b),
		
		(a & a) > (isValid(a)),
		(a & ~a) > (a ^ a),
		
		(a | a) > (isValid(a)),
		(a | ~a) > (~(a ^ a)),

		// Wire constant propagation
		(vdd & a) > (isValid(a)),
		(gnd & a) > (gnd),
		
		(vdd | a) > (vdd),
		(gnd | a) > (isValid(a)),

		// Unwrap validity of arithmetic operations
		(a & (-b)) > (a & b),
		(a | (-b)) > (a | b),
		(isValid(-a)) > (isValid(a)),
		(~(-b)) > (~b),

		(a & inv(b)) > (a & b),
		(a | inv(b)) > (a | b),
		(isValid(inv(a))) > (isValid(a)),
		(~inv(a)) > (~a),

		(a & (!b)) > (a & b),
		(a | (!b)) > (a | b),
		(isValid(!a)) > (isValid(a)),
		(~(!a)) > (~a),

		(a & (b+c)) > (a & b & c),
		(a | (b+c)) > (a | (b & c)),
		(isValid(a+b)) > (a & b),
		(~(a+b)) > (~a | ~b),

		(a & (b*c)) > (a & b & c),
		(a | (b*c)) > (a | (b & c)),
		(isValid(a*b)) > (a & b),
		(~(a*b)) > (~a | ~b),

		(a & isNegative(b)) > (a & isValid(b)),
		(a | isNegative(b)) > (a | isValid(b)),
		(isValid(isNegative(a))) > (isValid(a)),

		// Simplify arithmetic expressions	
		(a+a) > (2*a),
		(a+(-a)) > sync(Expression::intOf(0), a),
		(X+a) > (X),
		(0+a) > (a),
		(a/a) > sync(Expression::intOf(1), a),
		// (a*b)/a needs a rounding check and strong indication on both inputs.

		//(a*inv(a)) > (1),
		//(inv(a*b)) > (inv(a)*inv(b)),
		//(inv(inv(a))) > a,
		(X*a) > (X),
		(0*a) > sync(Expression::intOf(0), a),
		(1*a) > (a),
		(-1*a) > (-a),

		isTrue(isTrue(a)) > isTrue(a),
		isTrue(isValid(a)) > isValid(a),
		isValid(isTrue(a)) > isTrue(a),
		isTrue(cast("bool", a)) > isTrue(a),
		isValid(cast("bool", a)) > isValid(a),

		// Distributing isTrue over a Boolean gate would allow early output.
		isTrue(a&b) > (a&b),
		isTrue(a|b) > (a|b),

		// Keep casts on gate inputs. The converted operand may be a wire.
		(!(!a)) > (cast("bool", a)),
		(cast("bool", !a)) > (!a),
		(cast("bool", cast("bool", a))) > (cast("bool", a)),

		(cast("bool", a && b)) > (a && b),
		(cast("bool", a || b)) > (a || b),

		(a && a) > cast("bool", a),
		(a || a) > cast("bool", a),

		// Keep a concrete Boolean result and wait for the eliminated input.
		(a && !a) > falseWhenValid,
		(a || !a) > validA,

		// Boolean absorption waits for b even when a determines the payload.
		(a && validA) > cast("bool", a),
		(b || falseWhenValid) > (b && validA),
		((a && b) || a) > (a && validB),
		((a || b) && a) > (a && validB),
		((a && b) || (a && c)) > (a && (b || c)),
		((a || b) && (a || c)) > (a || (b && c)),

		booleanXor(a, false) > cast("bool", a),
		booleanXor(a, true) > (!a),
		booleanXor(a, a) > falseWhenValid,
		booleanXor(a, !a) > validA,
		booleanXor(!a, !b) > booleanXor(a, b),

		// Boolean constant propagation
		(true && a) > (cast("bool", a)),
		(false && a) > falseWhenValid,
		//(U && a) > (isTrue(a)),
		
		(true || a) > sync(cast("bool", Expression::boolOf(true)), a),
		(false || a) > (cast("bool", a)),
		//(U || a) > (true),

		(not (a == b)) > (a != b),
		(not (a != b)) > (a == b),

		(a & (b == c)) > (a & isValid(b) & isValid(c)),
		(a | (b == c)) > (a | (isValid(b) & isValid(c))),
		(isValid(a == b)) > (isValid(a) & isValid(b)),

		(a & (b != c)) > (a & isValid(b) & isValid(c)),
		(a | (b != c)) > (a | (isValid(b) & isValid(c))),
		(isValid(a != b)) > (isValid(a) & isValid(b)),

		/*(a & (b | c)) > ((a & b) | (a & c)),
		(a && (b || c)) > ((a && b) || (a && c)),*/
		((a & b) | a) > (isValid(a)),

		//(a & wireOr(b)) > wireOr(a & b),
		//(a && booleanOr(b)) > booleanOr(a && b),
	});
}

RuleSet rewriteHuman() {
	// matches all variables and Expressions
	Expression a = Expression::varOf(0);
	Expression b = Expression::varOf(1);
	Expression c = Expression::varOf(2);

	Expression X = Expression::X();
	Expression U = Expression::U();
	Expression gnd = Expression::gnd();
	Expression vdd = Expression::vdd();

	// true matches valid
	// false matches neutral
	// All rewrites on only constants handled explicitly (without rewrite rules, using value)
 
	return RuleSet({
		(a + (-b)) > (a - b),
		//(inv(a)) > (1/a),
		(isNegative(a)) > (a < 0),
		(not (a < b)) > (a >= b),
		(not (a > b)) > (a <= b),
		(not (a <= b)) > (a > b),
		(not (a >= b)) > (a < b),
		(a-b < c) > (a < b+c),
		(a-b > c) > (a > b+c),
		(a-b <= c) > (a <= b+c),
		(a-b >= c) > (a >= b+c),
		(a-b == c) > (a == b+c),
		(a-b != c) > (a != b+c),
	});
}

RuleSet rewriteUndirected() {
	// matches all variables and Expressions
	Expression a = Expression::varOf(0);
	Expression b = Expression::varOf(1);
	Expression c = Expression::varOf(2);

	Expression X = Expression::X();
	Expression U = Expression::U();
	Expression gnd = Expression::gnd();
	Expression vdd = Expression::vdd();

	return RuleSet({
		(not booleanAnd(a)) == booleanOr(not a),
		(not booleanOr(a)) == booleanAnd(not a),
		(a and booleanOr(b)) == booleanOr(a and b),
		(~wireAnd(a)) == wireOr(~a),
		(~wireOr(a)) == wireAnd(~a),
		(a & wireOr(b)) == wireOr(a & b),
		(-add(a)) == add(-a),
		(-(a * b)) == ((-a)*b),
		(a * add(b)) == add(a * b),
		booleanXor(a, b) == ((a and (not b)) or ((not a) and b)),
		(a ^ b) == ((a & (~b)) | ((~a) & b)),
	});
}

/*void valrdyRewrite(vector<Expression> and rewrite) {

}*/

}
