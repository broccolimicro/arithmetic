#include "type.h"

#include "algorithm.h"

namespace arithmetic {

Signature::Signature(std::string name, std::vector<Value> params, std::vector<int> bounds) : name(name), params(params), bounds(bounds) {
}

Signature::~Signature() {
}

Instance::Instance(std::string name, Signature type, Value defaultValue) : name(name), type(type), defaultValue(defaultValue) {
}

Instance::~Instance() {
}

Type::Type(std::string name, std::vector<Instance> params, std::vector<Instance> members) : name(name), params(params), members(members) {
}

Type::~Type() {
}

SignatureTemplate::SignatureTemplate(std::string name, std::vector<Expression> params, std::vector<Expression> bounds) : name(name), params(params), bounds(bounds) {
}

SignatureTemplate::SignatureTemplate(Signature sig) : name(sig.name) {
	for (const auto &param : sig.params) {
		params.push_back(arithmetic::Expression(param));
	}
	for (const auto &bound : sig.bounds) {
		bounds.push_back(arithmetic::Expression(bound));
	}
}

SignatureTemplate::~SignatureTemplate() {
}

bool SignatureTemplate::isConst() const {
	for (const auto &param : params) {
		if (not param.isConstant()) {
			return false;
		}
	}
	for (const auto &bound : bounds) {
		if (not bound.isConstant()) {
			return false;
		}
	}
	return true;
}

Signature SignatureTemplate::evaluateConst() const {
	Signature result(name);
	for (const auto &param : this->params) {
		result.params.push_back(arithmetic::evaluateConstExpr(param, param.top));
	}
	for (const auto &bound : this->bounds) {
		Value sz = arithmetic::evaluateConstExpr(bound, bound.top);
		if (sz.type != Value::INT or not sz.isValid()) {
			error("", "type expected integer for array bound", __FILE__, __LINE__);
			result.bounds.push_back(-1);
		} else if (sz.ival < std::numeric_limits<int>::min() or sz.ival > std::numeric_limits<int>::max()) {
			error("", "array bound out of range", __FILE__, __LINE__);
			result.bounds.push_back(-1);
		} else {
			result.bounds.push_back(sz.ival);
		}
	}
	return result;
}

Signature SignatureTemplate::evaluate(State values, TypeSet types, Caller caller) const {
	Signature result(name);
	for (const auto &param : this->params) {
		result.params.push_back(arithmetic::evaluate(param, param.top, values, types, caller).val);
	}
	for (const auto &bound : this->bounds) {
		Value sz = arithmetic::evaluate(bound, bound.top, values, types, caller).val;
		if (sz.type != Value::INT or not sz.isValid()) {
			error("", "type expected integer for array bound", __FILE__, __LINE__);
			result.bounds.push_back(-1);
		} else if (sz.ival < std::numeric_limits<int>::min() or sz.ival > std::numeric_limits<int>::max()) {
			error("", "array bound out of range", __FILE__, __LINE__);
			result.bounds.push_back(-1);
		} else {
			result.bounds.push_back(sz.ival);
		}
	}
	return result;
}

InstanceTemplate::InstanceTemplate(std::string name, SignatureTemplate type, Expression defaultValue) : name(name), type(type), defaultValue(defaultValue) {
}

InstanceTemplate::InstanceTemplate(Instance inst) : name(inst.name), type(inst.type), defaultValue(inst.defaultValue) {
}

InstanceTemplate::~InstanceTemplate() {
}

bool InstanceTemplate::isConst() const {
	return type.isConst() and defaultValue.isConstant();
}

Instance InstanceTemplate::evaluateConst() const {
	return Instance(name,
		type.evaluateConst(),
		defaultValue.isUndef() ? arithmetic::Value::undef() : arithmetic::evaluateConstExpr(defaultValue, defaultValue.top));
}

Instance InstanceTemplate::evaluate(State values, TypeSet types, Caller caller) const {
	return Instance(name,
		type.evaluate(values, types, caller),
		defaultValue.isUndef() ? arithmetic::Value::undef() : arithmetic::evaluate(defaultValue, defaultValue.top, values, types, caller).val);
}

TypeTemplate::TypeTemplate(std::string name, std::vector<InstanceTemplate> params, std::vector<InstanceTemplate> members) : name(name), params(params), members(members) {
}

TypeTemplate::TypeTemplate(Type type) : name(type.name) {
	for (const auto &param : type.params) {
		params.push_back(InstanceTemplate(param));
	}
	for (const auto &member : type.members) {
		members.push_back(InstanceTemplate(member));
	}
}

TypeTemplate::~TypeTemplate() {
}

bool TypeTemplate::isConst() const {
	for (const auto &param : this->params) {
		if (not param.isConst()) {
			return false;
		}
	}
	for (const auto &member : this->members) {
		if (not member.isConst()) {
			return false;
		}
	}
	return true;
}

Type TypeTemplate::evaluateConst() const {
	Type result(name);
	for (const auto &param : this->params) {
		result.params.push_back(param.evaluateConst());
	}
	for (const auto &member : this->members) {
		result.members.push_back(member.evaluateConst());
	}
	return result;

}

Type TypeTemplate::evaluate(State values, TypeSet types, Caller caller) const {
	Type result(name);
	for (const auto &param : this->params) {
		result.params.push_back(param.evaluate(values, types, caller));
	}
	for (const auto &member : this->members) {
		result.members.push_back(member.evaluate(values, types, caller));
	}
	return result;
}

Signature typeSig() {
	return Signature("type");
}

SignatureTemplate typeTemplate() {
	return SignatureTemplate("type");
}

TypeTemplate typeType() {
	return TypeTemplate("type");
}

Signature chanSig(Value type) {
	return Signature("chan", {type});
}

SignatureTemplate chanTemplate(Expression type) {
	return SignatureTemplate("chan", {type});
}

TypeTemplate chanType() {
	TypeTemplate result("chan");
	result.params.push_back(InstanceTemplate("type", typeSig()));
	return result;
}

Signature wireSig() {
	return Signature("wire");
}

SignatureTemplate wireTemplate() {
	return SignatureTemplate("wire");
}

TypeTemplate wireType() {
	return TypeTemplate("wire");
}

Signature boolSig() {
	return Signature("bool");
}

SignatureTemplate boolTemplate() {
	return SignatureTemplate("bool");
}

TypeTemplate boolType() {
	return TypeTemplate("bool");
}

Signature ufixedSig(uint16_t width, int32_t offset, uint8_t radix) {
	return Signature("ufixed", {Value::intOf(width), Value::intOf(offset), Value::intOf(radix)});
}

Signature fixedSig(uint16_t width, int32_t offset, uint8_t radix) {
	return Signature("fixed", {Value::intOf(width), Value::intOf(offset), Value::intOf(radix)});
}

SignatureTemplate ufixedTemplate(Expression width, Expression offset, Expression radix) {
	return SignatureTemplate("ufixed", {width, offset, radix});
}

SignatureTemplate fixedTemplate(Expression width, Expression offset, Expression radix) {
	return SignatureTemplate("fixed", {width, offset, radix});
}

TypeTemplate ufixedType() {
	TypeTemplate result("ufixed");
	result.params.push_back(InstanceTemplate("width", ufixedSig(16)));
	result.params.push_back(InstanceTemplate("offset", fixedSig(32), Expression::intOf(0)));
	result.params.push_back(InstanceTemplate("radix", ufixedSig(8), Expression::intOf(2)));
	return result;
}

TypeTemplate fixedType() {
	TypeTemplate result("fixed");
	result.params.push_back(InstanceTemplate("width", ufixedSig(16)));
	result.params.push_back(InstanceTemplate("offset", fixedSig(32), Expression::intOf(0)));
	result.params.push_back(InstanceTemplate("radix", ufixedSig(8), Expression::intOf(2)));
	return result;
}

}
