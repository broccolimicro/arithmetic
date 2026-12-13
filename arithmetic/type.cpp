#include "type.h"

#include "algorithm.h"

namespace arithmetic {

Signature::Signature(Kind kind, int id, std::vector<int> bounds) : id(id), bounds(bounds) {
	this->kind = id < 0 ? Signature::UNKNOWN : kind;
}

Signature::~Signature() {
}

bool Signature::empty() const {
	return id < 0 or kind < 0;
}

Instance::Instance(std::string name, Signature type, Value defaultValue) : name(name), type(type), defaultValue(defaultValue) {
}

Instance::~Instance() {
}

Type::Type(std::string name, std::vector<Instance> params, std::vector<Instance> members) : name(name), params(params), members(members) {
}

Type::~Type() {
}

}
