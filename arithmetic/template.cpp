#include "template.h"

#include "algorithm.h"
#include <algorithm>
#include <functional>

namespace arithmetic {

SignatureTemplate::SignatureTemplate(std::string name, std::vector<Expression> params, std::vector<Expression> bounds) : name(name), params(params), bounds(bounds) {
}

SignatureTemplate::~SignatureTemplate() {
}

bool SignatureTemplate::isConst(TypeSet types) const {
	for (const auto &param : params) {
		if (not param.isConstant(types)) {
			return false;
		}
	}
	for (const auto &bound : bounds) {
		if (not bound.isConstant(types)) {
			return false;
		}
	}
	return true;
}

static bool appendBound(Signature &result, const Value &size) {
	if (size.type != Value::INT or not size.isValid()) {
		error("", "type expected integer for array bound", __FILE__, __LINE__);
		return false;
	}
	if (size.ival < 0 or size.ival > std::numeric_limits<int>::max()) {
		error("", "array bound out of range", __FILE__, __LINE__);
		return false;
	}
	result.bounds.push_back(size.ival);
	return true;
}

bool isConcreteParameter(const Value &value) {
	return value.isConcreteParameter();
}

bool checkTemplateParameters(const vector<Value> &params) {
	if (any_of(params.begin(), params.end(), std::mem_fn(&Value::containsTerm))) {
		error("", "terms are not supported as template parameters", __FILE__, __LINE__);
		return false;
	}
	return true;
}

static string typeName(const string &name, const vector<Value> &params) {
	string invocation = name + "<";
	for (size_t i = 0; i < params.size(); ++i) {
		if (i != 0) {
			invocation += ", ";
		}
		invocation += params[i].to_string(false);
	}
	invocation += ">";
	return invocation;
}

// A temporary argument carries its literal kind. Registry keys use the
// same implicit representation as literals in the original declaration.
static Signature lookupType(const string &name, vector<Value> &params, TypeSet types) {
	for (Value &param : params) {
		if (param.signature.isUnconstrained() and param.signature.isScalar()) {
			param.signature = Signature(Signature::UNKNOWN);
		}
	}
	return types.resolveType(name, params);
}

static Signature resolveSignature(const string &name, vector<Value> &params, TypeSet types) {
	if (not checkTemplateParameters(params)) {
		return Signature(Signature::UNKNOWN);
	}
	Signature result = lookupType(name, params, types);
	if (not result.isConcrete()) {
		error("", "unable to resolve type '" + typeName(name, params) + "'", __FILE__, __LINE__);
		return Signature(Signature::UNKNOWN);
	}
	return result;
}

// Check a copy because folding rewrites the graph and its root.
static Value checkConstant(Expression expr, TypeSet types, CallerConstExpr caller, const string &context) {
	if (expr.top.isExpr() and checkTypes(expr, {}, types, caller).empty()) {
		return Value::undef();
	}
	if (not expr.top.isConst() or not expr.top.cnst.isConcreteParameter()) {
		error("", "expected a constant " + context, __FILE__, __LINE__);
		return Value::undef();
	}
	return expr.top.cnst;
}

Signature SignatureTemplate::evaluateConst(TypeSet types, CallerConstExpr caller) const {
	std::vector<Value> params;
	for (const auto &param : this->params) {
		params.push_back(checkConstant(param, types, caller, "template argument for " + name));
		if (params.back().isUndef()) {
			return Signature(Signature::UNKNOWN);
		}
	}

	Signature result = resolveSignature(name, params, types);
	if (result.empty()) {
		return result;
	}

	// Then resolve array bounds expressions
	for (const auto &bound : this->bounds) {
		Value sz = checkConstant(bound, types, caller, "array bound for " + name);
		if (sz.isUndef() or not appendBound(result, sz)) {
			return Signature(Signature::UNKNOWN);
		}
	}

	return result;
}

Signature SignatureTemplate::evaluate(State values, TypeSet types, Caller caller) const {
	// First evaluate the parameters
	std::vector<Value> params;
	for (const auto &param : this->params) {
		params.push_back(arithmetic::evaluate(param, param.top, values, types, caller).val);
		if (params.back().isUndef()) {
			return Signature(Signature::UNKNOWN);
		}
	}

	Signature result = resolveSignature(name, params, types);
	if (result.empty()) {
		return result;
	}

	// Then resolve array bounds expressions
	for (const auto &bound : this->bounds) {
		Value sz = arithmetic::evaluate(bound, bound.top, values, types, caller).val;
		if (sz.isUndef() or not appendBound(result, sz)) {
			return Signature(Signature::UNKNOWN);
		}
	}

	return result;
}

InstanceTemplate::InstanceTemplate(std::string name, SignatureTemplate type, Expression defaultValue) : name(name), type(type), defaultValue(defaultValue) {
}

InstanceTemplate::~InstanceTemplate() {
}

bool InstanceTemplate::isConst(TypeSet types) const {
	return type.isConst(types) and (defaultValue.isUndef() or defaultValue.isConstant(types));
}

Instance InstanceTemplate::evaluateConst(TypeSet types, CallerConstExpr caller) const {
	Instance result(name, type.evaluateConst(types, caller));
	if (result.type.empty() or defaultValue.isUndef()) {
		return result;
	}

	Value value = checkConstant(defaultValue, types, caller, "default for " + name);
	if (value.isUndef()) {
		return result;
	}

	// A type value carries the selected specialization's ID, not the ID of "type".
	if (type.name == "type" or value.type == Value::TYPE) {
		if (type.name != "type" or not result.type.isScalar() or value.type != Value::TYPE) {
			error("", "incompatible default for " + name, __FILE__, __LINE__);
			return result;
		}
	} else if (value.signature.empty() or value.signature.isUnconstrained()) {
		if (bindConstant(value, result.type, types).empty()) {
			return result;
		}
	} else if (value.signature != result.type) {
		error("", "incompatible default for " + name, __FILE__, __LINE__);
		return result;
	}
	result.defaultValue = std::move(value);
	return result;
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

bool TypeTemplate::isConst(TypeSet types) const {
	for (const auto &param : this->params) {
		if (not param.isConst(types)) {
			return false;
		}
	}
	for (const auto &member : this->members) {
		if (not member.isConst(types)) {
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
	if (not types.empty() and (v0.type == Value::TYPE or v0.type == Value::STRUCT)) {
		if (not checkTemplateParameters(params)) {
			return Value::undef();
		}
		Signature resolved = lookupType(v0.sval, params, types);
		if (resolved.isConcrete()) {
			resolved.bounds.insert(resolved.bounds.begin(), v0.signature.bounds.begin(), v0.signature.bounds.end());
			v0.signature = resolved;
			return v0;
		}

		internal("", "type not found " + typeName(v0.sval, params), __FILE__, __LINE__);
		return Value::undef();
	}
	error("", "template operator not defined for '" + v0.typeName() + "'", __FILE__, __LINE__);
	return Value::X();
}

}
