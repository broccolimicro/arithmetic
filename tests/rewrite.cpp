#include <gtest/gtest.h>

#include <arithmetic/algorithm.h>
#include <arithmetic/expression.h>
#include <arithmetic/rewrite.h>
#include <common/mapping.h>
#include <common/text.h>

using namespace arithmetic;
using namespace std;

// Find the data operation whose validity the wire pattern reads.
static const Operation *validityInput(const RuleSet &rules, const Rule &rule) {
	if (not rule.left.isExpr()) return nullptr;
	const Operation &gate = *rules.sub.getExpr(rule.left.index);
	if (gate.func != Operation::VALIDITY and gate.func != Operation::WIRE_NOT
		and gate.func != Operation::WIRE_AND and gate.func != Operation::WIRE_OR) return nullptr;
	for (Operand arg : gate.operands) {
		if (not arg.isExpr()) continue;
		const Operation &op = *rules.sub.getExpr(arg.index);
		if ((op.func == Operation::ADD or op.func == Operation::MULTIPLY
			or op.func == Operation::EQUAL or op.func == Operation::NOT_EQUAL)
			and op.operands.size() == 2 and op.operands[0].isVar() and op.operands[1].isVar()) {
			return &op;
		}
	}
	return nullptr;
}

static void verifyRewrite(RuleSet rules) {
	ASSERT_FALSE(rules.empty());
	// Patterns have no variable declarations. Resolve their Boolean casts
	// on this sample graph only, leaving labels intact for rule matching.
	for (Operand ref : rules.sub.exprIndex()) {
		Operation op = *rules.sub.getExpr(ref.index);
		if (op.func == Operation::CAST and op.operands.front().cnst.type == Value::LABEL) {
			ASSERT_EQ(op.operands.front().cnst.sval, "bool");
			op.signature = Signature(Signature::BOOL, 0);
			op.operands.front() = Value::typeOf("bool", op.signature);
			rules.sub.setExpr(op);
		}
	}
	// Cover every combination of spacer, transition, valid and unstable
	// inputs. A nonzero payload keeps direct divisors in their domain.
	vector<State> states;
	const vector<Value> phases{Value::gnd(Value::INT), Value::U(Value::INT),
		Value::intOf(2), Value::X(Value::INT)};
	for (const Value &a : phases) for (const Value &b : phases) for (const Value &c : phases) {
		State state(0, a);
		state.push_back(b);
		state.push_back(c);
		states.push_back(state);
	}

	// Keep divisors nonzero. Include both orderings, equal inputs and a = b + c.
	for (const auto &rule : rules.rules) {
		SCOPED_TRACE(to_string(rules.sub, rule.left, false) + " -> " + to_string(rules.sub, rule.right, false));
		// Exercise the entire grid and report the first counterexample per rule.
		const Operation *data = validityInput(rules, rule);
		bool reported = false;
		for (const State &state : states) {
			Value left = evaluate(rules.sub, rule.left, state).val;
			Value right = evaluate(rules.sub, rule.right, state).val;
			if (data and left.isUnstable() and not right.isUnstable()) {
				// Masking is safe only if the other input already determines
				// the output for every nonfaulting phase of the unstable input.
				int x = data->operands[0].index, n = data->operands[1].index;
				if (state.values[n].isUnstable()) swap(x, n);
				ASSERT_TRUE(state.values[x].isUnstable() and state.values[n].isNeutral()) << state;
				for (Value phase : {Value::gnd(Value::INT), Value::U(Value::INT), Value::intOf(2)}) {
					State clean = state;
					clean.values[x] = phase;
					EXPECT_EQ(evaluate(rules.sub, rule.left, clean).val.state, right.state) << state << " vs " << clean;
				}
			} else if (left.isUnstable() and right.isUnknown()) {
				// Single-state evaluation loses shared-input correlation.
				// Check each assignment consistently across uses of the same ID.
				for (int mask = 0; mask < 8; ++mask) {
					State global = state, before, after;
					before.extendU(3);
					after.extendU(3);
					for (int id = 0; id < 3; ++id) {
						if (global.values[id].isUnknown()) {
							global.values[id] = mask & (1 << id) ? Value::intOf(2) : Value::gnd(Value::INT);
						}
					}
					Value original = evaluate(rules.sub, rule.left, state, global, &before).val;
					Value rewritten = evaluate(rules.sub, rule.right, state, global, &after).val;
					EXPECT_EQ(original.state, rewritten.state) << state << " assigned " << global;
					EXPECT_EQ(before, after) << state << " assigned " << global;
				}
			} else if (left.state != right.state and not reported) {
				reported = true;
				ADD_FAILURE() << state << " gave " << left << " and " << right;
			}
		}
		for (auto inputs : {vector<int>{2, 5, 3}, {5, 2, 3}, {3, 3, 3}, {-4, 2, -1}, {2, -5, 3}}) {
			State state;
			for (int input : inputs) state.push_back(Value::intOf(input));
			Value left = evaluate(rules.sub, rule.left, state).val;
			Value right = evaluate(rules.sub, rule.right, state).val;
			EXPECT_FALSE(left.isUndef()) << state;
			EXPECT_FALSE(right.isUndef()) << state;
			EXPECT_TRUE(sameData(left, right)) << state << " gave " << left << " and " << right;
		}
	}
}

TEST(Rewrite, OrderingAndGroupingFlagsAreIndependent) {
	Operator ordered("", "", "", "", Operator::ASSOCIATIVE);
	EXPECT_TRUE(ordered.associative);
	EXPECT_FALSE(ordered.commutative);
	Operator symmetric("", "", "", "", Operator::COMMUTATIVE);
	EXPECT_TRUE(symmetric.commutative);
	EXPECT_FALSE(symmetric.associative);

	Operation::loadOperators();
	for (auto func : {Operation::SUBTRACT, Operation::LESS, Operation::GREATER}) {
		Operation op(func, vector<Operand>{});
		EXPECT_FALSE(op.isCommutative());
		EXPECT_FALSE(op.isAssociative());
	}
}

TEST(Rewrite, FlattenAndSortAssociativeCommutativeOperators) {
	Expression x = Expression::varOf(0);
	Expression y = Expression::varOf(1);
	Expression z = Expression::varOf(2);
	for (auto func : {Operation::ADD, Operation::MULTIPLY,
			Operation::WIRE_AND, Operation::WIRE_OR, Operation::WIRE_XOR,
			Operation::BOOLEAN_AND, Operation::BOOLEAN_OR, Operation::BOOLEAN_XOR}) {
		SCOPED_TRACE(func);
		Expression inner(func, vector<Expression>{z, x});
		Expression expr(func, vector<Expression>{y, inner});
		expr.tidy();
		ASSERT_TRUE(expr.top.isExpr());
		const Operation &op = *expr.getExpr(expr.top.index);
		EXPECT_TRUE(op.isAssociative());
		EXPECT_TRUE(op.isCommutative());
		ASSERT_EQ(op.operands.size(), 3u);
		for (size_t i = 0; i < 3; ++i) {
			EXPECT_TRUE(op.operands[i] == Operand::varOf(i));
		}
	}
}

TEST(Rewrite, RuleCleanupKeepsSingleInputPatterns) {
	Operand x = Operand::varOf(0);
	for (auto func : {Operation::ADD, Operation::MULTIPLY,
			Operation::WIRE_AND, Operation::WIRE_OR, Operation::WIRE_XOR,
			Operation::BOOLEAN_AND, Operation::BOOLEAN_OR, Operation::BOOLEAN_XOR}) {
		SCOPED_TRACE(func);
		Expression expr(func, vector<Operand>{x});
		auto mapping = arithmetic::tidy(expr.sub, {expr.top}, TypeSet(), true);
		expr.top = mapping.map(expr.top);
		ASSERT_TRUE(expr.top.isExpr());
		const Operation &op = *expr.getExpr(expr.top.index);
		EXPECT_EQ(op.func, func);
		EXPECT_TRUE(op.isReflexive());
		EXPECT_FALSE(op.preservesReference());
		auto expected = op.isWireGate() ? Operation::VALIDITY : func;
		expr.tidy();
		ASSERT_TRUE(expr.top.isExpr());
		EXPECT_EQ(expr.getExpr(expr.top.index)->func, expected);
	}

	for (bool rules : {false, true}) {
		Expression identity(Operation::IDENTITY, vector<Operand>{x});
		auto mapping = arithmetic::tidy(identity.sub, {identity.top}, TypeSet(), rules);
		EXPECT_TRUE(mapping.map(identity.top) == x);
	}
}

TEST(Rewrite, ReflexiveCleanupRespectsReferenceSources) {
	Expression x = Expression::varOf(0), y = Expression::varOf(1);
	for (auto func : {Operation::IDENTITY, Operation::INDEX, Operation::MEMBER}) {
		Operation op(func, {Operand::varOf(0)});
		EXPECT_TRUE(op.preservesReference());
		EXPECT_EQ(op.isReflexive(), func == Operation::IDENTITY);
	}
	Expression product = x * y;
	Expression sum(Operation::ADD, vector<Expression>{product});
	sum.tidy();
	ASSERT_TRUE(sum.top.isExpr());
	EXPECT_EQ(sum.getExpr(sum.top.index)->func, Operation::MULTIPLY);

	for (Expression source : {x, call("lookup", {x}), call(member(x, "lookup"), {})}) {
		Expression wrapper(Operation::ADD, vector<Expression>{source});
		wrapper.tidy();
		ASSERT_TRUE(wrapper.top.isExpr());
		EXPECT_EQ(wrapper.getExpr(wrapper.top.index)->func, Operation::ADD);
	}

	Expression flag(Operation::BOOLEAN_AND, vector<Expression>{!x});
	flag.tidy();
	ASSERT_TRUE(flag.top.isExpr());
	EXPECT_EQ(flag.getExpr(flag.top.index)->func, Operation::BOOLEAN_NOT);
}

TEST(Rewrite, Canonical) {
	verifyRewrite(rewriteCanonical());
}

TEST(Rewrite, Basic) {
	verifyRewrite(rewriteSimple());
}

TEST(Rewrite, ValidityExpansionPreservesArrivalAndReset) {
	RuleSet rules = rewriteSimple();
	const Value n = Value::gnd(Value::INT), u = Value::U(Value::INT);
	const Value v = Value::intOf(2), x = Value::X(Value::INT);
	int checked = 0;
	for (const Rule &rule : rules.rules) {
		const Operation *data = validityInput(rules, rule);
		if (not data) continue;
		SCOPED_TRACE(to_string(rules.sub, rule.left, false));
		++checked;
		// Each input starts and finishes one transition per phase. Exercise
		// all six interleavings, including overlapping transitions.
		for (Value outer : {n, u, v, x}) {
			for (string order : {"0011", "0101", "0110", "1001", "1010", "1100"}) {
				State state;
				state.values.assign(3, outer);
				for (Operand input : data->operands) state.values[input.index] = n;
				for (Value target : {v, n}) {
					for (char event : order) {
						int index = event - '0';
						int id = data->operands[index].index;
						Value &input = state.values[id];
						input = input.isUnknown() ? target : u;
						Value expected = evaluate(rules.sub, rule.left, state).val;
						EXPECT_EQ(evaluate(rules.sub, rule.right, state).val.state, expected.state) << state;
						// A glitch during a masked transition must neither
						// advance nor delay the clean output edge.
						int other = data->operands[1 - index].index;
						if (input.isUnknown() and state.values[other].isNeutral()) {
							State glitch = state;
							glitch.values[id] = x;
							EXPECT_EQ(evaluate(rules.sub, rule.right, glitch).val.state, expected.state) << glitch;
						}
					}
				}
			}
		}
	}
	EXPECT_EQ(checked, 14);
}

TEST(Rewrite, Human) {
	verifyRewrite(rewriteHuman());
}

TEST(Rewrite, Undirected) {
	verifyRewrite(rewriteUndirected());
}

static void verifyDistribution(const RuleSet &rules, const Expression &expected) {
	Expression a = Expression::varOf(0), b = Expression::varOf(1);
	Expression c = Expression::varOf(2), d = Expression::varOf(3);
	Expression dut = (a | b) & (c | d);
	dut.minimize(rules);
	EXPECT_TRUE(areSame(dut, expected)) << dut << " != " << expected;
	for (int mask = 0; mask < 16; ++mask) {
		State state;
		for (int i = 0; i < 4; ++i) {
			state.push_back(mask & (1 << i) ? Value::vdd() : Value::gnd());
		}
		bool high = (mask & 0b0011) and (mask & 0b1100);
		EXPECT_TRUE(sameData(evaluate(dut, dut.top, state).val, high ? Value::vdd() : Value::gnd())) << state;
	}
}

TEST(Rewrite, Commutative) {
	Expression a = Expression::varOf(0), b = Expression::varOf(1), c = Expression::varOf(2);
	Expression d = Expression::varOf(3);
	verifyDistribution(RuleSet({(a & (b | c)) > ((a & b) | (a & c))}),
		wireOr({b & c, b & d, a & c, a & d}));
}

TEST(Rewrite, ElasticDistribution) {
	Expression a = Expression::varOf(0), b = Expression::varOf(1);
	Expression c = Expression::varOf(2), d = Expression::varOf(3);
	verifyDistribution(RuleSet({(a & wireOr(b)) > wireOr(a & b)}),
		wireOr({a & d, a & c, b & d, b & c}));
}

TEST(Rewrite, WireDistributionMustNotExposeMaskedInstability) {
	Expression a = Expression::varOf(0), b = Expression::varOf(1), c = Expression::varOf(2);
	Expression input = a & (b | c);
	RuleSet rules = rewriteUndirected();

	State state(0, Value::U());
	state.push_back(Value::vdd());
	state.push_back(Value::X());
	ASSERT_TRUE(evaluate(input, input.top, state).val.isUnknown());
	auto matches = arithmetic::search(input, {input.top}, rules, 0, true, false);
	ASSERT_FALSE(matches.empty());
	for (auto match : matches) {
		Expression result = input;
		arithmetic::replace(result, rules, match);
		result.tidy();
		for (Value assigned : {Value::gnd(), Value::vdd()}) {
			State global = state, before, after;
			global.values[0] = assigned;
			before.extendU(3);
			after.extendU(3);
			int expected = assigned.isValid() ? 1 : 0;
			EXPECT_EQ(passesGuard(state, global, input, &before), expected);
			EXPECT_EQ(passesGuard(state, global, result, &after), expected) << result;
			EXPECT_EQ(before, after) << result;
		}
	}
}

TEST(Rewrite, ElasticReplacementUsesEachGroupOncePerCombination) {
	Expression a = Expression::varOf(0), b = Expression::varOf(1);
	Expression c = Expression::varOf(2), d = Expression::varOf(3), e = Expression::varOf(4);
	RuleSet rules({(add(a) * add(b)) > add(a * b)});
	Expression dut = (a+b) * (c+d+e);
	Expression expected = add({a*c, a*d, a*e, b*c, b*d, b*e});
	dut.minimize(rules);
	EXPECT_TRUE(areSame(dut, expected)) << dut << " != " << expected;
}

TEST(Rewrite, ElasticReplacementReusesRepeatedBindings) {
	Expression a = Expression::varOf(0), b = Expression::varOf(1), c = Expression::varOf(2);
	RuleSet rules({(-add(a)) > add(a - (a+a))});
	Expression dut = -(a+b+c);
	Expression expected = add({a-(a+a), b-(b+b), c-(c+c)});
	dut.minimize(rules);
	EXPECT_TRUE(areSame(dut, expected)) << dut << " != " << expected;
}

TEST(Rewrite, Unbundle) {
	Expression a = Expression::varOf(0);
	Expression b = Expression::varOf(1);
	Expression c = Expression::varOf(2);
	Expression d = Expression::varOf(3);

	auto rules = RuleSet({
		member(construct("Bundle", {a, b}), "valid") > a,
		member(construct("Bundle", {a, b}), "data") > b,
	});

	Expression dut = member(construct("Bundle", {a, b}), "valid");
	dut.minimize(rules);
	EXPECT_TRUE(areSame(dut, a)) << dut << " != " << a << endl;

	dut = member(construct("Bundle", {a, b}), "data");
	dut.minimize(rules);
	EXPECT_TRUE(areSame(dut, b)) << dut << " != " << b << endl;
}

TEST(Rewrite, SubtractionMatchesOnlyInOrder) {
	Expression a = Expression::varOf(0), b = Expression::varOf(1);
	Expression x = Expression::varOf(3), y = Expression::varOf(2);
	RuleSet rules({(a - b) > (a + (-b))});
	Expression diff = x - y;
	auto matches = arithmetic::search(diff, {diff.top}, rules);
	ASSERT_EQ(matches.size(), 1u);
	const Match &m = matches.front();
	EXPECT_TRUE(m.top == vector<size_t>({0, 1}));
	EXPECT_TRUE(m.vars.at(0).operands.front() == x.top);
	EXPECT_TRUE(m.vars.at(1).operands.front() == y.top);

	Expression longer(Operation::SUBTRACT, vector<Operand>{x.top, y.top, x.top});
	EXPECT_TRUE(arithmetic::search(longer, {longer.top}, rules).empty());

	RuleSet repeated({(a - a) > Expression::intOf(0)});
	EXPECT_TRUE(arithmetic::search(diff, {diff.top}, repeated).empty());
	Expression same = x - x;
	EXPECT_EQ(arithmetic::search(same, {same.top}, repeated).size(), 1u);
}

TEST(Rewrite, PositionalMatchesPreserveNestedRoles) {
	Expression a = Expression::varOf(0), b = Expression::varOf(1);
	Expression flag = Expression::varOf(2);
	Expression pattern(Operation::TERNARY, vector<Expression>{flag, call("f", {a, b}), a});
	RuleSet rules({pattern > a});
	auto matches = arithmetic::search(pattern, {pattern.top}, rules);
	ASSERT_EQ(matches.size(), 1u);
	EXPECT_TRUE(matches.front().top == vector<size_t>({0, 1, 2}));
	for (size_t i = 0; i < 3; ++i) {
		EXPECT_TRUE(matches.front().vars.at(i).operands.front() == Operand::varOf(i));
	}

	Expression swapped(Operation::TERNARY, vector<Expression>{flag, call("f", {b, a}), a});
	EXPECT_TRUE(arithmetic::search(swapped, {swapped.top}, rules).empty());
	Expression extra(Operation::TERNARY, vector<Expression>{flag, call("f", {a, b, flag}), a});
	EXPECT_TRUE(arithmetic::search(extra, {extra.top}, rules).empty());
}

TEST(Rewrite, AdditionStillMatchesBothOrders) {
	Expression a = Expression::varOf(0), b = Expression::varOf(1);
	Expression sum = a + b;
	RuleSet rules({sum > (b + a)});
	auto matches = arithmetic::search(sum, {sum.top}, rules);
	ASSERT_EQ(matches.size(), 2u);
	EXPECT_TRUE(matches[0].vars.at(0).operands.front() != matches[1].vars.at(0).operands.front());
}

TEST(Rewrite, ComparisonsPermuteWithoutGrouping) {
	Expression a = Expression::varOf(0), b = Expression::varOf(1);
	for (auto func : {Operation::EQUAL, Operation::NOT_EQUAL}) {
		SCOPED_TRACE(func);
		Expression comparison(func, vector<Operand>{a.top, b.top});
		Expression extra(func, vector<Operand>{a.top, b.top, a.top});
		RuleSet rules({comparison > a});
		auto matches = arithmetic::search(comparison, {comparison.top}, rules);
		ASSERT_EQ(matches.size(), 2u);
		for (const Match &match : matches) {
			EXPECT_TRUE(match.top == vector<size_t>({0, 1}));
			EXPECT_TRUE(match.vars.at(0).operands.front() != match.vars.at(1).operands.front());
		}
		EXPECT_TRUE(matches[0].vars.at(0).operands.front() != matches[1].vars.at(0).operands.front());
		EXPECT_TRUE(arithmetic::search(extra, {extra.top}, rules).empty());

		Expression unary(func, vector<Operand>{a.top});
		unary.tidy();
		EXPECT_TRUE(unary.top.isExpr());
	}
}

TEST(Rewrite, ComparisonsShareReversedInputsAndStayBinary) {
	Operand x = Operand::varOf(0), y = Operand::varOf(1), flag = Operand::varOf(2);
	for (auto func : {Operation::EQUAL, Operation::NOT_EQUAL}) {
		SCOPED_TRACE(func);
		SimpleOperationSet ops;
		Operand a = ops.pushExpr(Operation(func, {y, x}));
		Operand b = ops.pushExpr(Operation(func, {x, y}));
		Expression reversed(func, vector<Operand>{y, x});
		Operand nested = ops.pushExpr(Operation(func, {a, flag}));
		vector<Operand> roots = {a, b, nested};
		roots = tidy(ops, roots).map(roots);
		ASSERT_TRUE(roots[0] == roots[1]);
		ASSERT_EQ(ops.size(), 2u);
		EXPECT_EQ(ops.getExpr(roots[0].index)->operands, (vector<Operand>{x, y}));
		EXPECT_EQ(ops.getExpr(roots[2].index)->operands, (vector<Operand>{flag, roots[0]}));

		for (Value input : {Value::gnd(Value::INT), Value::U(Value::INT), Value::intOf(3),
				Value::intOf(4), Value::U(Value::INT), Value::gnd(Value::INT), Value::X(Value::INT)}) {
			State state(0, input);
			state.push_back(Value::intOf(3));
			EXPECT_TRUE(areSame(evaluate(reversed, reversed.top, state).val,
				evaluate(ops, roots[0], state).val));
		}
	}
}

TEST(Rewrite, ComparisonPatternsKeepRuleDirection) {
	Expression a = Expression::varOf(0), b = Expression::varOf(1);
	Expression eq = b == a, ne = b != a;
	RuleSet rules({eq > ne, ne < eq, eq == ne});
	ASSERT_EQ(rules.rules.size(), 3u);
	for (size_t i = 0; i < rules.rules.size(); ++i) {
		const Rule &rule = rules.rules[i];
		EXPECT_EQ(rule.directed, i != 2);
		EXPECT_EQ(rules.sub.getExpr(rule.left.index)->func, Operation::EQUAL);
		EXPECT_EQ(rules.sub.getExpr(rule.right.index)->func, Operation::NOT_EQUAL);
	}
}

TEST(Rewrite, SearchRespectsRuleDirections) {
	Expression a = Expression::varOf(0), b = Expression::varOf(1);
	Expression left = a < b, right = b > a;
	RuleSet directed({left > right});
	RuleSet reversible({left == right});

	for (bool fwd : {false, true}) {
		for (bool bwd : {false, true}) {
			SCOPED_TRACE(testing::Message() << "fwd=" << fwd << " bwd=" << bwd);
			EXPECT_EQ(arithmetic::search(left, {left.top}, directed, 0, fwd, bwd).size(), fwd ? 1u : 0u);
			EXPECT_TRUE(arithmetic::search(right, {right.top}, directed, 0, fwd, bwd).empty());
			EXPECT_EQ(arithmetic::search(left, {left.top}, reversible, 0, fwd, bwd).size(), fwd ? 1u : 0u);
			EXPECT_EQ(arithmetic::search(right, {right.top}, reversible, 0, fwd, bwd).size(), bwd ? 1u : 0u);
		}
	}

	EXPECT_EQ(arithmetic::search(left, {left.top}, directed).size(), 1u);
	EXPECT_TRUE(arithmetic::search(right, {right.top}, directed).empty());
	EXPECT_EQ(arithmetic::search(left, {left.top}, reversible).size(), 1u);
	EXPECT_EQ(arithmetic::search(right, {right.top}, reversible).size(), 1u);
}

TEST(Rewrite, TidyPreservesSubtractionOrder) {
	Operand x = Operand::varOf(0);
	Operand three = Operand::intOf(3), two = Operand::intOf(2);
	Expression original(Operation::SUBTRACT, vector<Operand>{x, three, two});
	Expression cleaned = original;
	cleaned.tidy();

	State state(0, Value::intOf(10));
	EXPECT_EQ(evaluate(original, original.top, state).val.ival, 5);
	EXPECT_EQ(evaluate(cleaned, cleaned.top, state).val.ival, 5);
	ASSERT_TRUE(cleaned.top.isExpr());
	EXPECT_EQ(cleaned.getExpr(cleaned.top.index)->operands.size(), 3u);

	for (Value input : {Value::gnd(Value::INT), Value::U(Value::INT), Value::intOf(10),
			Value::U(Value::INT), Value::gnd(Value::INT), Value::X(Value::INT)}) {
		State values(0, input);
		EXPECT_TRUE(areSame(evaluate(original, original.top, values).val,
			evaluate(cleaned, cleaned.top, values).val));
	}

	Expression nested = Expression(x) - (Expression(three) - Expression(two));
	nested.tidy();
	EXPECT_EQ(evaluate(nested, nested.top, state).val.ival, 9);
}

TEST(Rewrite, TidyFoldsConstantPrefixesAndAssociativeInputs) {
	Operand x = Operand::varOf(0), ten = Operand::intOf(10);
	Operand three = Operand::intOf(3), two = Operand::intOf(2);
	State state(0, Value::intOf(10));
	Expression prefix(Operation::SUBTRACT, vector<Operand>{ten, three, x});
	EXPECT_EQ(evaluate(prefix, prefix.top, state).val.ival, -3);
	prefix.tidy();
	ASSERT_TRUE(prefix.top.isExpr());
	const auto &args = prefix.getExpr(prefix.top.index)->operands;
	ASSERT_EQ(args.size(), 2u);
	EXPECT_TRUE(args[0] == Operand::intOf(7));
	EXPECT_TRUE(args[1] == x);
	EXPECT_EQ(evaluate(prefix, prefix.top, state).val.ival, -3);

	Expression constants(Operation::SUBTRACT, vector<Operand>{ten, three, two});
	EXPECT_EQ(evaluate(constants, constants.top, state).val.ival, 5);
	constants.tidy();
	EXPECT_TRUE(constants.top == Operand::intOf(5));

	Expression sum(Operation::ADD, vector<Operand>{x, three, two});
	EXPECT_EQ(evaluate(sum, sum.top, state).val.ival, 15);
	sum.tidy();
	ASSERT_TRUE(sum.top.isExpr());
	const auto &terms = sum.getExpr(sum.top.index)->operands;
	ASSERT_EQ(terms.size(), 2u);
	EXPECT_TRUE(terms[0] == Operand::intOf(5));
	EXPECT_TRUE(terms[1] == x);
	EXPECT_EQ(evaluate(sum, sum.top, state).val.ival, 15);
}
