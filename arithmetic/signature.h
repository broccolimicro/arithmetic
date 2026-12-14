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
	// Registry ID for TYPE or TERM. Unconstrained constant kinds use -1.
	int id;
	// Array dimensions, outermost first. Scalars have no bounds.
	std::vector<int> bounds;

	Signature(Kind kind, int id=-1, std::vector<int> bounds=std::vector<int>());
	~Signature();

	bool empty() const;
	bool isUnconstrained() const;
};

// Both signatures must be nonempty. Unconstrained constant kinds compare without a registry.
bool operator==(Signature a, Signature b);
bool operator!=(Signature a, Signature b);
bool operator<(Signature a, Signature b);

}
