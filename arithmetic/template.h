#pragma once

#include <vector>
#include <array>
#include <string>

#include "type.h"
#include "expression.h"
#include "value.h"

namespace arithmetic {

struct SignatureTemplate {
	SignatureTemplate(std::string name="", std::vector<Expression> params=std::vector<Expression>(), std::vector<Expression> bounds=std::vector<Expression>());
	SignatureTemplate(Expression target, std::vector<Expression> params={}, std::vector<Expression> bounds={});
	~SignatureTemplate();

	Expression target;
	std::vector<Expression> params;
	std::vector<Expression> bounds;

	bool isConst(TypeSet types=TypeSet()) const;
	Signature evaluate(const State &parameters, TypeSet types, CallerConstExpr caller=CallerConstExpr()) const;
};

struct InstanceTemplate {
	InstanceTemplate(std::string name="", SignatureTemplate type=SignatureTemplate(), Expression defaultValue=Expression::undef());
	~InstanceTemplate();

	std::string name;
	SignatureTemplate type;
	Expression defaultValue;

	bool isConst(TypeSet types=TypeSet()) const;
	Instance evaluate(const State &parameters, TypeSet types, CallerConstExpr caller=CallerConstExpr()) const;
};

struct TypeTemplate {
	TypeTemplate(std::string name="", std::vector<InstanceTemplate> params=std::vector<InstanceTemplate>(), std::vector<InstanceTemplate> members=std::vector<InstanceTemplate>());
	~TypeTemplate();

	std::string name;
	std::vector<InstanceTemplate> params;
	std::vector<InstanceTemplate> members;

	bool isConst(TypeSet types=TypeSet()) const;
	Type evaluate(const State &parameters, TypeSet types, CallerConstExpr caller=CallerConstExpr()) const;
};

// Bootstrapping
SignatureTemplate typeSignature();
TypeTemplate typeType();

SignatureTemplate chanSignature(Value type);
SignatureTemplate chanSignature(Expression type);
TypeTemplate chanType();

SignatureTemplate wireSignature();
TypeTemplate wireType();

SignatureTemplate boolSignature();
TypeTemplate boolType();

SignatureTemplate ufixedSignature(uint16_t width, int32_t offset=0, uint8_t radix=2);
SignatureTemplate fixedSignature(uint16_t width, int32_t offset=0, uint8_t radix=2);
SignatureTemplate ufixedSignature(Expression width, Expression offset=Expression::intOf(0), Expression radix=Expression::intOf(2));
SignatureTemplate fixedSignature(Expression width, Expression offset=Expression::intOf(0), Expression radix=Expression::intOf(2));
TypeTemplate ufixedType();
TypeTemplate fixedType();

// All nested values and identities must be concrete before lookup.
bool isConcreteParameter(const Value &value);
// Reject unsupported term values, including those nested in aggregates.
bool checkTemplateParameters(const std::vector<Value> &params);
// Bind a type use without mutating a shared declaration or repeating qualified lookup.
Signature resolveSignature(const Value &target, std::vector<Value> params, TypeSet types);
Value invoke(Value v0, std::vector<Value> params, TypeSet types);

}
