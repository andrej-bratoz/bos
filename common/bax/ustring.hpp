#pragma once

#include <bax/macro.hpp>
#include <bax/utils.hpp>
//
#include <memory>
#include <string>

namespace bax {
	struct UString {
		class UStringPvt;
		BAX_API static UString fromUtf8(const char* utf8);
		BAX_API static UString fromStdString(api_in<std::string> param);
		BAX_API static UString fromU32String(api_in<std::u32string> param);
		//
		BAX_API UString(const char* utf8);
		BAX_API UString(const UString& orig);
		BAX_API UString(UString&& orig) noexcept;
		//
		BAX_API bool contains(const UString& substr) const;
		BAX_API UString itemAt(uint64_t pos) const;
		BAX_API uint64_t distance() const;
		BAX_API const char* raw() const;
		BAX_API void asU16String(api_out<std::u16string> result) const;
		BAX_API void asU32String(api_out<std::u32string> result) const;
		BAX_API void asStdString(api_out<std::string> result) const;
		//
		BAX_API bool equals(const UString& str) const;
		BAX_API bool operator==(const UString&) const;
		//
		BAX_API UString& operator=(const UString& str);
		BAX_API UString& operator=(UString&& str) noexcept;
		BAX_API virtual ~UString();

	private:
		std::unique_ptr<UStringPvt> p_;
	};


}
