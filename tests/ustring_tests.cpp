#include <cassert>

#include "bax/ustring.hpp"

bax::UString create_str() {
	bax::UString ss("XY🍌");
	return ss;
}

int main() {
	const bax::UString str = create_str();
	const uint64_t distance = str.distance();
	assert(distance == 3);

	std::string res;
	str.asStdString(&res);

	const bool result = str.contains("Y🍌");
	assert(result);

	const bax::UString charArEmoji = str.itemAt(2);
	const auto eq = charArEmoji == "🍌";
	assert(eq);

	bax::UString xxx = "🍌";
	bax::UString yyy = std::move(xxx);


	return 0;
}
