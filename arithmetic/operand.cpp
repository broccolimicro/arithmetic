#include "operand.h"

#include "operation_set.h"

#include <common/message.h>
#include <common/text.h>

namespace arithmetic {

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

ValRef Operand::get(const State &values, const vector<ValRef> &expressions) const {
	switch (type)
	{
	case CONST:
		return getConst();
	case VAR: {
		ValRef result(index < values.size() ? values[index] : Value::undef(), index);
		// Unchecked template parameters may themselves hold a resolved type.
		if (not cnst.signature.empty()) {
			result.val.signature = cnst.signature;
		}
		return result;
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
	case CONST: {
		Value result = cnst;
		result.signature = signature();
		return result;
	}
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
	return signature(ConstOperationSet());
}

Signature Operand::signature(ConstOperationSet operations) const {
	if (isExpr()) {
		const Operation *producer = operations.empty() ? nullptr : operations.getExpr(index);
		if (producer == nullptr) {
			internal("", "missing producer for expression " + std::to_string(index), __FILE__, __LINE__);
			return Signature(Signature::UNKNOWN);
		}
		return producer->signature;
	}
	// Unbound literals keep their implicit kind so checking preserves constant identity.
	if (isConst() and cnst.signature.empty() and (cnst.type == Value::INT or cnst.type == Value::REAL
			or cnst.type == Value::BOOL or cnst.type == Value::WIRE)) {
		return scalarLiteral(cnst);
	}
	return cnst.signature;
}

void Operand::cacheSignature(const Signature &signature) {
	if (isVar()) {
		cnst.signature = signature;
	}
}

Signature Operand::getSignature(const vector<Signature> &variables, const vector<Signature> &expressions) const {
	switch (type) {
	case CONST:
		if (cnst.type == Value::STRUCT and (not cnst.signature.isConcrete()
				or cnst.signature.kind != (cnst.sval.empty() ? Signature::ANONYMOUS : Signature::TYPE))) {
			internal("", "expected a resolved structure", __FILE__, __LINE__);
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

Operand &Operand::renumberVars(const Mapping<size_t> &m) {
	if (isVar()) {
		index = m.map(index);
		if (index == m.undef) {
			type = UNDEF;
			cnst.signature = Signature(Signature::UNKNOWN);
		}
	}
	return *this;
}

Operand &Operand::renumberExprs(const Mapping<size_t> &m) {
	if (isExpr()) {
		index = m.map(index);
		if (index == m.undef) {
			type = UNDEF;
			cnst.signature = Signature(Signature::UNKNOWN);
		}
	}
	return *this;
}

Operand &Operand::renumberVars(const Mapping<int> &m) {
	if (isVar()) {
		index = m.map(index);
		if ((int)index == m.undef) {
			type = UNDEF;
			cnst.signature = Signature(Signature::UNKNOWN);
		}
	}
	return *this;
}

Operand &Operand::renumberExprs(const Mapping<int> &m) {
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

}
