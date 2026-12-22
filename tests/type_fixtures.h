#pragma once

#include <gtest/gtest.h>
#include <limits>

#include <arithmetic/algorithm.h>
#include <arithmetic/template.h>
#include <common/message.h>

namespace arithmetic_test {

using namespace arithmetic;

inline void expectInteger(const Value &value, int64_t expected) {
	ASSERT_EQ(value.type, Value::INT);
	EXPECT_EQ(value.ival, expected);
}

inline Signature numeric(Signature::Kind kind, int width, int offset = 0, int radix = 2, bool sign = false, int id = 0) {
	Signature result(kind, id);
	result.width = width;
	result.offset = offset;
	result.radix = radix;
	result.isSigned = sign;
	return result;
}

struct ArithmeticType : testing::Test {
	struct Lookup {
		string name;
		vector<Value> params;
	};

	mutable vector<Lookup> lookups;
	mutable vector<string> declarations;

	virtual Signature resolveType(string name, vector<Value> params) {
		if (name.empty()) {
			return Signature(Signature::UNKNOWN);
		}
		lookups.push_back({name, params});
		int id = (int)lookups.size() - 1;
		if (name == "fixed" or name == "ufixed") {
			return numeric(Signature::REAL, params.empty() ? 0 : (int)params[0].ival,
				params.size() < 2 ? 0 : (int)params[1].ival,
				params.size() < 3 ? 2 : (int)params[2].ival, name == "fixed", id);
		}
		return Signature(name == "bool" ? Signature::BOOL : name == "wire" ? Signature::WIRE : Signature::TYPE, id);
	}

	Signature specializeType(int id, vector<Value> params) {
		return resolveType(declarations.at(id), std::move(params));
	}
	Signature resolveNumeric(int, Signature) const { return Signature(Signature::UNKNOWN); }

	int resolveConstructor(int) const {
		ADD_FAILURE() << "unexpected constructor lookup";
		return -1;
	}
	int specializeTerm(int, bool, vector<Value>, vector<Signature>) {
		ADD_FAILURE() << "unexpected overload set specialization";
		return -1;
	}
	int resolveTerm(Signature, string, vector<Value>, vector<Signature>) {
		ADD_FAILURE() << "type resolution must not look up terms";
		return -1;
	}
	int memberCount(int) const { return 0; }
	Member resolveMember(int type, string name) const {
		if (type == -1 and not name.empty()) {
			auto pos = std::find(declarations.begin(), declarations.end(), name);
			int id = pos - declarations.begin();
			if (pos == declarations.end()) declarations.push_back(name);
			return {Signature(Signature::TYPE_TEMPLATE, id)};
		}
		if (type == -2 and (name == "bool" or name == "wire")) {
			lookups.push_back({name, {}});
			return {Signature(name == "bool" ? Signature::BOOL : Signature::WIRE, lookups.size()-1)};
		}
		error("", "type " + std::to_string(type) + " has no member '" + name + "'", __FILE__, __LINE__);
		return {};
	}
	Signature memberType(int, int) const { return Signature(Signature::UNKNOWN); }
	enum { SignedInteger = 30, UnsignedInteger, Fixed, UFixed, Real };
	Signature sample(int id) const {
		switch (id) {
		case SignedInteger: return numeric(Signature::INTEGER, 32, 0, 2, true, id);
		case UnsignedInteger: return numeric(Signature::INTEGER, 16, 0, 2, false, id);
		case Fixed: return numeric(Signature::REAL, 8, -2, 2, true, id);
		case UFixed: return numeric(Signature::REAL, 6, -1, 10, false, id);
		case Real: return Signature(Signature::REAL, id);
		default: return Signature(Signature::UNKNOWN);
		}
	}
	bool isConstExpr(int) const { return false; }
	vector<Signature> termInputs(int) const {
		ADD_FAILURE() << "unexpected term input query";
		return {};
	}
	vector<Signature> termOutputs(int) const {
		ADD_FAILURE() << "unexpected term output query";
		return {};
	}

	void expectSignature(const Signature &signature, string name, vector<Value> params = {}, vector<int> bounds = {}) {
		ASSERT_TRUE(signature.isConcrete());
		ASSERT_GE(signature.id, 0);
		ASSERT_LT((size_t)signature.id, lookups.size());
		const Lookup &lookup = lookups[signature.id];
		EXPECT_EQ(lookup.name, name);
		EXPECT_EQ(signature.bounds, bounds);
		ASSERT_EQ(lookup.params.size(), params.size());
		for (size_t i = 0; i < params.size(); ++i) {
			EXPECT_TRUE(areSame(lookup.params[i], params[i])) << "argument " << i;
		}
	}

	void expectFixedSignature(const Signature &signature, string name, int width, int offset, int radix) {
		expectSignature(signature, name, {Value::intOf(width), Value::intOf(offset), Value::intOf(radix)});
	}
};

struct TermRegistry : ArithmeticType {
	const Signature integer = numeric(Signature::INTEGER, 32, 0, 2, true, 44);
	const Signature freeCall{Signature::UNKNOWN};
	const Signature flag{Signature::TYPE, 1};
	const Signature word{Signature::REAL, Fixed};
	const Signature channel{Signature::TYPE, 2};
	const Signature port{Signature::TYPE, 3};

	struct Entry {
		int id;
		Signature receiver;
		string name;
		vector<Value> params;
		vector<Signature> args;
		vector<Signature> outputs;
	};

	int selections = 0;
	mutable vector<int> queries;
	vector<Entry> entries = {
		{7, freeCall, "increment", {}, {{Signature::INTEGER}}, {word}},
		{8, word, "twice", {}, {}, {word}},
		{10, freeCall, "ready", {}, {}, {flag}},
		{11, freeCall, "test", {}, {{Signature::INTEGER}}, {flag}},
		{17, freeCall, "foo", {Value::intOf(8)}, {flag}, {flag}},
		{23, freeCall, "foo", {Value::intOf(8)}, {word}, {word, flag}},
		{24, freeCall, "foo", {Value::intOf(16)}, {flag}, {flag}},
		{31, channel, "send", {Value::intOf(8)}, {word}, {}},
		{32, port, "send", {Value::intOf(8)}, {word}, {flag}},
		{33, port, "select", {Value::intOf(8)}, {word}, {word}},
	};

	Signature resolveType(string name, vector<Value> params) {
		if (name == "Word" and params.empty()) {
			return word;
		}
		return ArithmeticType::resolveType(name, params);
	}

	Member resolveMember(int owner, string name) const {
		for (size_t i = 0; i < entries.size(); ++i) {
			const Entry &entry = entries[i];
			if ((entry.receiver.empty() ? -1 : entry.receiver.id) == owner and entry.name == name) {
				return {Signature(Signature::OVERLOAD, i)};
			}
		}
		return ArithmeticType::resolveMember(owner, name);
	}

	int specializeTerm(int set, bool hasReceiver, vector<Value> params, vector<Signature> args) {
		const Entry &entry = entries.at(set);
		EXPECT_EQ(hasReceiver, not entry.receiver.empty());
		int id = resolveTerm(entry.receiver, entry.name, params, args);
		if (id < 0) error("", "no matching overload", __FILE__, __LINE__);
		return id;
	}

	int resolveTerm(Signature receiver, string name, vector<Value> params, vector<Signature> args) {
		++selections;
		for (const Entry &entry : entries) {
			if (receiver.empty() != entry.receiver.empty() or (not receiver.empty() and receiver != entry.receiver)) {
				continue;
			}
			if (name == entry.name and args == entry.args
				and std::equal(params.begin(), params.end(), entry.params.begin(), entry.params.end(),
					[](const Value &a, const Value &b) { return areSame(a, b); })) {
				return entry.id;
			}
		}
		return -1;
	}

	bool isConstExpr(int id) const {
		return id == 7 or id == 8 or id == 10 or id == 17;
	}

	vector<Signature> termInputs(int id) const {
		for (const Entry &entry : entries) {
			if (entry.id == id) {
				// Lookup accepts an open literal. The selected parameter is concrete.
				vector<Signature> inputs = entry.args;
				for (Signature &input : inputs) {
					if (input.isUnconstrained() and input.kind == Signature::INTEGER) {
						input = integer;
					}
				}
				if (not entry.receiver.empty()) {
					inputs.insert(inputs.begin(), entry.receiver);
				}
				return inputs;
			}
		}
		ADD_FAILURE() << "unknown term ID " << id;
		return {};
	}

	vector<Signature> termOutputs(int id) const {
		queries.push_back(id);
		for (const Entry &entry : entries) {
			if (entry.id == id) {
				return entry.outputs;
			}
		}
		ADD_FAILURE() << "unknown term ID " << id;
		return {};
	}
};

struct BooleanTyping : ArithmeticType {
	int boolId = 42;
	int wireId = 43;

	Member resolveMember(int type, string name) const {
		if (type == -2 and name == "bool") return {Signature(Signature::BOOL, boolId)};
		if (type == -2 and name == "wire") return {Signature(Signature::WIRE, wireId)};
		return ArithmeticType::resolveMember(type, name);
	}

	Signature resolveType(string name, vector<Value> params) {
		if (name == "bool" and params.empty()) {
			return Signature(Signature::BOOL, boolId);
		}
		if (name == "wire" and params.empty()) {
			return Signature(Signature::WIRE, wireId);
		}
		return ArithmeticType::resolveType(name, params);
	}

	void expectFailure(Signature result, bool compilerError) {
		EXPECT_TRUE(result.empty());
		EXPECT_FALSE(is_clean());
		if (compilerError) {
			flag_errors(-1);
		} else {
			flag_internal(-1);
		}
		EXPECT_TRUE(is_clean());
	}
};

struct ArithmeticRegistry : BooleanTyping {
	mutable vector<pair<int, Signature>> requests;
	mutable vector<pair<int, Signature>> specializations;

	Signature resolveNumeric(int family, Signature encoding) const {
		requests.emplace_back(family, encoding);
		constexpr int first = 101;
		if (family >= first) {
			family = specializations.at(family - first).first;
		}
		for (const auto &[owner, result] : specializations) {
			if (owner == family and result.kind == encoding.kind and result.width == encoding.width
					and result.offset == encoding.offset and result.radix == encoding.radix
					and result.isSigned == encoding.isSigned) {
				return result;
			}
		}
		encoding.id = first + specializations.size();
		specializations.emplace_back(family, encoding);
		return encoding;
	}
};

struct RecordingCaller {
	vector<int> calls;

	Value evaluateCallConstExpr(int id, vector<Value> args) {
		calls.push_back(id);
		if (id == 10 and args.empty()) {
			return Value::boolOf(true);
		}
		if (args.size() == 1) {
			if (id == 7) {
				return args[0] + Value::intOf(1);
			}
			if (id == 8) {
				return args[0] * Value::intOf(2);
			}
			if (id == 17 or id == 24) {
				return args[0];
			}
		}
		ADD_FAILURE() << "unexpected call to " << id;
		return Value::undef();
	}

	ValRef evaluateCall(int id, vector<ValRef> args) {
		if (id == 33 and args.size() == 2) {
			calls.push_back(id);
			expectInteger(args[0].val, 9);
			expectInteger(args[1].val, 4);
			// Even a host-supplied location must not escape through a return.
			return ValRef(args[1].val, Reference(1));
		}
		vector<Value> values;
		for (const ValRef &arg : args) {
			values.push_back(arg.val);
		}
		return evaluateCallConstExpr(id, values);
	}
};

}
