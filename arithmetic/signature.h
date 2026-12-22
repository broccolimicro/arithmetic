#pragma once

#include <vector>

namespace arithmetic {

class TypeSet;

struct Signature {
	enum Kind {
		UNKNOWN = -1,
		TYPE = 0,
		TERM = 1,
		INTEGER = 2,
		REAL = 3,
		BOOL = 4,
		WIRE = 5,
		ANONYMOUS = 6,
		TYPE_TEMPLATE = 7,
		OVERLOAD = 8,
	};

	Kind kind;
	// TYPE_TEMPLATE identifies a declaration and OVERLOAD a candidate set.
	// Concrete types and terms use specialization IDs.
	// Unconstrained built-ins use -1.
	int id;
	// Array dimensions, outermost first. Scalars have no bounds.
	std::vector<int> bounds;
	// Only ANONYMOUS carries a layout. Its ID is always -1.
	std::vector<Signature> members;

	// Numeric encoding for a concrete type or a specialization request. Width zero means unknown.
	// Encoding metadata is not part of identity.
	int width = 0;
	int offset = 0;
	int radix = 2;
	bool isSigned = false;

	Signature(Kind kind, int id=-1, std::vector<int> bounds=std::vector<int>());
	~Signature();

	bool empty() const;
	bool isType() const;
	bool isConcrete() const;
	bool isUnconstrained() const;
	int memberCount(TypeSet types) const;
	Signature memberType(int index, TypeSet types) const;
	bool isScalar() const;
	bool isNumeric() const;
	bool isNumericScalar() const;
	// Numeric kind with usable width and radix, even before registry lookup.
	bool hasNumericEncoding() const;
	// Can this same-radix scalar encoding represent every value of other?
	// Registry identity and nominal compatibility are checked separately.
	bool accommodates(const Signature &other) const;
	// Unchecked inputs permit symbolic substitution. Checked inputs require identity.
	bool checkSubstitution(const Signature &replacement) const;
};

// Both signatures must be nonempty. Unconstrained constant kinds compare without a registry.
bool operator==(const Signature &a, const Signature &b);
bool operator!=(const Signature &a, const Signature &b);
bool operator<(const Signature &a, const Signature &b);

}
