#include "signature.h"

#include <common/message.h>
#include <cstdint>
#include <tuple>

namespace arithmetic {

Signature::Signature(Kind kind, int id, std::vector<int> bounds) : kind(kind), id(id), bounds(bounds) {
	if (id < 0 and isType() and kind != TYPE) {
		this->id = -1;
	} else if (id < 0) {
		this->kind = UNKNOWN;
	}
}

Signature::~Signature() {
}

bool Signature::empty() const {
	return kind == UNKNOWN or ((kind == TYPE or kind == TERM) and id < 0);
}

bool Signature::isType() const {
	return kind == TYPE or kind == INTEGER or kind == REAL or kind == BOOL or kind == WIRE;
}

bool Signature::isConcrete() const {
	return isType() and id >= 0;
}

bool Signature::isUnconstrained() const {
	return isType() and kind != TYPE and id < 0;
}

bool Signature::isScalar() const {
	return bounds.empty();
}

bool Signature::isNumeric() const {
	return kind == INTEGER or kind == REAL;
}

bool Signature::hasNumericEncoding() const {
	return isNumeric() and width > 0 and radix >= 2;
}

bool Signature::accommodates(const Signature &other) const {
	if (not isScalar() or not other.isScalar() or not hasNumericEncoding()
			or not other.hasNumericEncoding() or radix != other.radix) {
		return false;
	}
	if (offset > other.offset or (other.isSigned and not isSigned)) {
		return false;
	}

	// Align the source digits to this grid. A signed destination needs
	// one more digit to cover the entire unsigned range in any radix.
	int64_t required = int64_t(other.width) + other.offset - offset;
	if (isSigned and not other.isSigned) {
		++required;
	}
	return width >= required;
}

bool Signature::checkSubstitution(const Signature &replacement) const {
	if (empty()) {
		return true;
	}
	if (replacement.empty()) {
		internal("", "unchecked replacement for a typed operand", __FILE__, __LINE__);
		return false;
	}
	if (bounds != replacement.bounds) {
		internal("", "substitution changes operand array bounds", __FILE__, __LINE__);
		return false;
	}
	if (*this != replacement) {
		internal("", "substitution changes operand type from kind " + std::to_string(kind)
			+ " id " + std::to_string(id) + " to kind " + std::to_string(replacement.kind)
			+ " id " + std::to_string(replacement.id), __FILE__, __LINE__);
		return false;
	}
	return true;
}

static bool comparable(const Signature &a, const Signature &b) {
	if (a.empty() or b.empty()) {
		internal("", "comparison involving an empty signature", __FILE__, __LINE__);
		return false;
	}
	return true;
}

bool operator==(Signature a, Signature b) {
	return comparable(a, b) and std::tie(a.kind, a.id, a.bounds) == std::tie(b.kind, b.id, b.bounds);
}

bool operator!=(Signature a, Signature b) {
	return comparable(a, b) and std::tie(a.kind, a.id, a.bounds) != std::tie(b.kind, b.id, b.bounds);
}

bool operator<(Signature a, Signature b) {
	return comparable(a, b) and std::tie(a.kind, a.id, a.bounds) < std::tie(b.kind, b.id, b.bounds);
}

}
