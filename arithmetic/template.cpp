#include "template.h"

#include "algorithm.h"
#include <algorithm>
#include <functional>

namespace arithmetic {

SignatureTemplate::SignatureTemplate(std::string name, std::vector<Expression> params, std::vector<Expression> bounds)
	: SignatureTemplate(Expression(Value::typeOf(name)), std::move(params), std::move(bounds)) {
}

SignatureTemplate::SignatureTemplate(Expression target, std::vector<Expression> params, std::vector<Expression> bounds)
	: target(std::move(target)), params(std::move(params)), bounds(std::move(bounds)) {
}

SignatureTemplate::~SignatureTemplate() {
}

bool SignatureTemplate::isConst(TypeSet types) const {
	if (not target.isConstant(types)) return false;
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
	if (not all_of(params.begin(), params.end(), std::mem_fn(&Value::isConcreteParameter))) {
		error("", "expected concrete template arguments", __FILE__, __LINE__);
		return false;
	}
	if (any_of(params.begin(), params.end(), std::mem_fn(&Value::containsTerm))) {
		error("", "terms are not supported as template parameters", __FILE__, __LINE__);
		return false;
	}
	return true;
}

// A temporary argument carries its literal kind. Registry keys use the
// same implicit representation as literals in the original declaration.
static void normalizeTypeParameters(vector<Value> &params) {
	for (Value &param : params) {
		if (param.signature.isUnconstrained() and param.signature.isScalar()) {
			param.signature = Signature(Signature::UNKNOWN);
		}
	}
}

Signature resolveSignature(const Value &target, vector<Value> params, TypeSet types) {
	Signature failed(Signature::UNKNOWN);
	if (types.empty()) {
		internal("", "missing type registry", __FILE__, __LINE__);
		return failed;
	}
	if (not checkTemplateParameters(params)) return failed;

	Signature result = target.signature;
	if (result.empty()) {
		Member member = types.resolveMember(-1, target.sval);
		if (member.type.empty()) return failed;
		if (member.index >= 0) {
			error("", "expected a type, found field '" + target.sval + "'", __FILE__, __LINE__);
			return failed;
		}
		result = member.type;
	}
	if (result.kind == Signature::TYPE_TEMPLATE) {
		normalizeTypeParameters(params);
		Signature specialized = types.specializeType(result.id, std::move(params));
		if (specialized.empty()) return failed;
		specialized.bounds.insert(specialized.bounds.begin(), result.bounds.begin(), result.bounds.end());
		result = std::move(specialized);
	} else if (not params.empty()) {
		error("", "'" + target.sval + "' is not a type template", __FILE__, __LINE__);
		return failed;
	}
	if (not result.isConcrete()) {
		error("", "expected a concrete type for '" + target.sval + "'", __FILE__, __LINE__);
		return failed;
	}
	if (target.signature.empty()) {
		result.bounds.insert(result.bounds.begin(), target.signature.bounds.begin(), target.signature.bounds.end());
	}
	return result;
}

// Check a copy because folding rewrites the graph and its root.
static Value checkConstant(Expression expr, const State &parameters, TypeSet types, CallerConstExpr caller, const string &context) {
	bool bound = expr.top.isVar() and expr.top.index < parameters.size() and not parameters.values[expr.top.index].isUndef();
	if ((expr.top.isExpr() or bound) and checkTypes(expr, {}, types, caller, parameters).empty()) {
		return Value::undef();
	}
	if (not expr.top.isConst() or not expr.top.cnst.isConcreteParameter()) {
		error("", "expected a constant " + context, __FILE__, __LINE__);
		return Value::undef();
	}
	return expr.top.cnst;
}

Signature SignatureTemplate::evaluate(const State &parameters, TypeSet types, CallerConstExpr caller) const {
	const string name = target.top.isConst() ? target.top.cnst.sval : target.to_string();
	std::vector<Value> params;
	for (const auto &param : this->params) {
		params.push_back(checkConstant(param, parameters, types, caller, "template argument for " + name));
		if (params.back().isUndef()) {
			return Signature(Signature::UNKNOWN);
		}
	}

	// Unlike an argument, the target may still identify an unspecialized template.
	Expression selected = target;
	if (not selected.top.isConst() and checkTypes(selected, {}, types, caller, parameters).empty()) {
		return Signature(Signature::UNKNOWN);
	}
	if (not selected.top.isConst() or selected.top.cnst.type != Value::TYPE) {
		error("", "expected a type in declaration", __FILE__, __LINE__);
		return Signature(Signature::UNKNOWN);
	}
	Signature result = resolveSignature(selected.top.cnst, std::move(params), types);
	if (result.empty()) {
		return result;
	}

	// Then resolve array bounds expressions
	for (const auto &bound : this->bounds) {
		Value sz = checkConstant(bound, parameters, types, caller, "array bound for " + name);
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

Instance InstanceTemplate::evaluate(const State &parameters, TypeSet types, CallerConstExpr caller) const {
	Instance result(name, type.evaluate(parameters, types, caller));
	if (result.type.empty() or defaultValue.isUndef()) {
		return result;
	}

	Value value = checkConstant(defaultValue, parameters, types, caller, "default for " + name);
	if (value.isUndef()) {
		return result;
	}

	// A type value carries the selected specialization's ID, not the ID of "type".
	const Operand &target = type.target.top;
	bool typeParameter = target.isConst() and target.cnst.type == Value::TYPE
		and target.cnst.signature.empty() and target.cnst.sval == "type";
	if (typeParameter or value.type == Value::TYPE) {
		if (not typeParameter or not result.type.isScalar() or value.type != Value::TYPE) {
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

Type TypeTemplate::evaluate(const State &parameters, TypeSet types, CallerConstExpr caller) const {
	Type result(name);
	for (const auto &param : this->params) {
		result.params.push_back(param.evaluate(parameters, types, caller));
	}
	for (const auto &member : this->members) {
		result.members.push_back(member.evaluate(parameters, types, caller));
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
		if (v0.signature.empty() and v0.sval.empty()) {
			internal("", "type invocation has no name or declaration", __FILE__, __LINE__);
			return Value::undef();
		}
		Signature resolved = resolveSignature(v0, std::move(params), types);
		if (resolved.empty()) return Value::undef();
		v0.signature = resolved;
		return v0;
	}
	error("", "template operator not defined for '" + v0.typeName() + "'", __FILE__, __LINE__);
	return Value::X();
}

}
