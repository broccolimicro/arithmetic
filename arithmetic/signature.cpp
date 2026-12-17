#include "signature.h"

#include <common/message.h>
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
