#pragma once

#include <vector>

namespace arithmetic {

struct Signature {
	enum Kind {
		UNKNOWN = -1,
		TYPE = 0,
		TERM = 1,
		INTEGER = 2,
		REAL = 3,
		BOOL = 4,
		WIRE = 5,
	};

	Kind kind;
	// Concrete types and terms have registry IDs. Unconstrained built-ins use -1.
	int id;
	// Array dimensions, outermost first. Scalars have no bounds.
	std::vector<int> bounds;

	// Numeric encoding for a concrete type or a specialization request. Width zero means unknown.
	// Identity remains kind, id and bounds.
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
	bool isScalar() const;
	bool isNumeric() const;
	// Numeric kind with usable width and radix, even before registry lookup.
	bool hasNumericEncoding() const;
	// Can this same-radix scalar encoding represent every value of other?
	// Registry identity and nominal compatibility are checked separately.
	bool accommodates(const Signature &other) const;
	// Unchecked inputs permit symbolic substitution. Checked inputs require identity.
	bool checkSubstitution(const Signature &replacement) const;
};

// Both signatures must be nonempty. Unconstrained constant kinds compare without a registry.
bool operator==(Signature a, Signature b);
bool operator!=(Signature a, Signature b);
bool operator<(Signature a, Signature b);

}
