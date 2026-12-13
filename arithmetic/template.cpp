#include "template.h"

#include "algorithm.h"

namespace arithmetic {

SignatureTemplate::SignatureTemplate(std::string name, std::vector<Expression> params, std::vector<Expression> bounds) : name(name), params(params), bounds(bounds) {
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

Signature SignatureTemplate::evaluateConst(TypeSet types, CallerConstExpr caller) const {
	// First evaluate the parameters
	std::vector<Value> params;
	for (const auto &param : this->params) {
		params.push_back(arithmetic::evaluateConstExpr(param, param.top, types, caller));
	}

	// Then look up the type
	Signature result(Signature::TYPE, types.resolveType(name, params));
	if (result.empty()) {
		result = Signature(Signature::TERM, types.resolveTerm(name, params));
	}

	if (result.empty()) {
		std::string typeName = name + "<";
		for (size_t i = 0; i < params.size(); i++) {
			if (i != 0) {
				typeName += ",";
			}
			typeName += params[i].to_string(false);
		}
		typeName += ">";
		error("", "unable to resolve '" + typeName + "' to a type or term", __FILE__, __LINE__);
	}

	// Then resolve array bounds expressions
	for (const auto &bound : this->bounds) {
		Value sz = arithmetic::evaluateConstExpr(bound, bound.top, types, caller);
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
	// First evaluate the parameters
	std::vector<Value> params;
	for (const auto &param : this->params) {
		params.push_back(arithmetic::evaluate(param, param.top, values, types, caller).val);
	}

	// Then look up the type
	Signature result(Signature::TYPE, types.resolveType(name, params));
	if (result.empty()) {
		result = Signature(Signature::TERM, types.resolveTerm(name, params));
	}

	// Then resolve array bounds expressions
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

InstanceTemplate::~InstanceTemplate() {
}

bool InstanceTemplate::isConst() const {
	return type.isConst() and (defaultValue.isUndef() or defaultValue.isConstant());
}

Instance InstanceTemplate::evaluateConst(TypeSet types, CallerConstExpr caller) const {
	return Instance(name,
		type.evaluateConst(types, caller),
		defaultValue.isUndef() ? arithmetic::Value::undef() : arithmetic::evaluateConstExpr(defaultValue, defaultValue.top, types, caller));
}

Instance InstanceTemplate::evaluate(State values, TypeSet types, Caller caller) const {
	return Instance(name,
		type.evaluate(values, types, caller),
		defaultValue.isUndef() ? arithmetic::Value::undef() : arithmetic::evaluate(defaultValue, defaultValue.top, values, types, caller).val);
}

TypeTemplate::TypeTemplate(std::string name, std::vector<InstanceTemplate> params, std::vector<InstanceTemplate> members) : name(name), params(params), members(members) {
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

Type TypeTemplate::evaluateConst(TypeSet types, CallerConstExpr caller) const {
	Type result(name);
	for (const auto &param : this->params) {
		result.params.push_back(param.evaluateConst(types, caller));
	}
	for (const auto &member : this->members) {
		result.members.push_back(member.evaluateConst(types, caller));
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

SignatureTemplate typeSignature() {
	return SignatureTemplate("type");
}

TypeTemplate typeType() {
	return TypeTemplate("type");
}

SignatureTemplate chanSignature(Value type) {
	return SignatureTemplate("chan", {Expression(type)});
}

SignatureTemplate chanSignature(Expression type) {
	return SignatureTemplate("chan", {type});
}

TypeTemplate chanType() {
	TypeTemplate result("chan");
	result.params.push_back(InstanceTemplate("type", typeSignature()));
	return result;
}

SignatureTemplate wireSignature() {
	return SignatureTemplate("wire");
}

TypeTemplate wireType() {
	return TypeTemplate("wire");
}

SignatureTemplate boolSignature() {
	return SignatureTemplate("bool");
}

TypeTemplate boolType() {
	return TypeTemplate("bool");
}

SignatureTemplate ufixedSignature(uint16_t width, int32_t offset, uint8_t radix) {
	return SignatureTemplate("ufixed", {Expression::intOf(width), Expression::intOf(offset), Expression::intOf(radix)});
}

SignatureTemplate fixedSignature(uint16_t width, int32_t offset, uint8_t radix) {
	return SignatureTemplate("fixed", {Expression::intOf(width), Expression::intOf(offset), Expression::intOf(radix)});
}

SignatureTemplate ufixedSignature(Expression width, Expression offset, Expression radix) {
	return SignatureTemplate("ufixed", {width, offset, radix});
}

SignatureTemplate fixedSignature(Expression width, Expression offset, Expression radix) {
	return SignatureTemplate("fixed", {width, offset, radix});
}

TypeTemplate ufixedType() {
	TypeTemplate result("ufixed");
	result.params.push_back(InstanceTemplate("width", ufixedSignature(16)));
	result.params.push_back(InstanceTemplate("offset", fixedSignature(32), Expression::intOf(0)));
	result.params.push_back(InstanceTemplate("radix", ufixedSignature(8), Expression::intOf(2)));
	return result;
}

TypeTemplate fixedType() {
	TypeTemplate result("fixed");
	result.params.push_back(InstanceTemplate("width", ufixedSignature(16)));
	result.params.push_back(InstanceTemplate("offset", fixedSignature(32), Expression::intOf(0)));
	result.params.push_back(InstanceTemplate("radix", ufixedSignature(8), Expression::intOf(2)));
	return result;
}

Value invoke(Value v0, std::vector<Value> params, TypeSet types) {
	if ((v0.type == Value::TYPE or v0.type == Value::STRUCT) and not types.empty()) {
		v0.index = types.resolveType(v0.sval, params);
		if (v0.index < 0) {
			std::string typeName = v0.sval + "<";
			for (size_t i = 0; i < params.size(); i++) {
				if (i != 0) {
					typeName += ",";
				}
				typeName += params[i].typeName();
			}
			typeName += ">";
			error("", "type not found '" + typeName + "'", __FILE__, __LINE__);
		}
		return v0;
	} else if (v0.type == Value::TERM and not types.empty()) {
		v0.index = types.resolveTerm(v0.sval, params);
		if (v0.index < 0) {
			std::string typeName = v0.sval + "<";
			for (size_t i = 0; i < params.size(); i++) {
				if (i != 0) {
					typeName += ",";
				}
				typeName += params[i].typeName();
			}
			typeName += ">(...)";

			error("", "term not found '" + typeName + "'", __FILE__, __LINE__);
		}
		return v0;
	}
	error("", "template operator not defined for '" + v0.typeName() + "'", __FILE__, __LINE__);
	return Value::X();
}

}
