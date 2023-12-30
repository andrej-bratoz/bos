
#include <bax/ustring.hpp>
#include <bax/utils.hpp>
#include <external/utfcpp/source/utf8.h>

namespace
{
	const char* chr_array_copy_P(const char* root) {
		const uint64_t len = strlen(root) + sizeof(char);
		char* data = new char[len];
		memset(data, 0, len);
		memcpy(data, root, len);
		return data;
	}
}

namespace bax
{
	class UString::UStringPvt {
	public:
		UStringPvt() : data_utf8_("\0") {}
		~UStringPvt() {
			delete [] data_utf8_;
			data_utf8_ = nullptr;
		}
		const char* dataUtf8() const {
			return data_utf8_;
		}
		void setUtf8Data(const char* bfr) {
			data_utf8_ = bfr;
		}
		//
		void asU16String(std::u16string& s) const {
			s.assign(utf8::utf8to16(std::u8string(reinterpret_cast<const char8_t*>(dataUtf8()))));
		}

		void asU32String(std::u32string& result) const {
			result.assign(utf8::utf8to32(std::u8string(reinterpret_cast<const char8_t*>(dataUtf8()))));
		}

		void asStdString(std::string& result) const {
			result.assign(dataUtf8());
		}

		bool contains(const UString& substr) const {
			std::u32string subs;
			substr.asU32String(&subs);

			std::u32string str;
			asU32String(str);

			if (subs.length() > str.length()) return false;
			return str.find(subs) != std::u32string::npos;
		}

		UString itemAt(uint64_t pos) const {
			std::u32string str;
			asU32String(str);
			const auto char_at = new char32_t[2];
			char_at[0] = str[pos];
			char_at[1] = 0;
			std::u32string new_string(char_at);
			auto result = fromU32String(&new_string);
			delete[] char_at;
			return result;
		}

		bool equals(const UString& str) const {
			if (str.distance() != distance()) return false;
			//
			for (uint64_t i = 0; i < str.distance(); i++) {
				if (dataUtf8()[i] != str.p_->dataUtf8()[i]) return false;
			}
			//
			return true;
		}

		//
		[[nodiscard]]
		uint64_t distance() const {
			const static auto dist = [this]() -> size_t {return utf8::distance(data_utf8_, data_utf8_ + strlen(data_utf8_));}();
			return dist;
		}
	private:
		const char* data_utf8_;
	};

	UString UString::fromUtf8(const char* utf8) {
		return {utf8};
	}

	UString UString::fromStdString(api_in<std::string> param) {
		return { param()->data() };
	}

	UString UString::fromU32String(api_in<std::u32string> param) {
		return { utf8::utf32to8(*param()).data() };
	}

	UString::UString(const char* utf8) {
		p_ = std::make_unique<UStringPvt>();
		p_->setUtf8Data(chr_array_copy_P(utf8));

	}

	UString::UString(const UString& orig) {
		p_ = std::make_unique<UStringPvt>();
		p_->setUtf8Data(orig.p_->dataUtf8());
	}

	UString::UString(UString&& orig) noexcept : p_(std::move(orig.p_)) {
		orig.p_.reset();
	}

	bool UString::contains(const UString& substr) const {
		return p_->contains(substr);
	}

	UString UString::itemAt(uint64_t pos) const {
		return p_->itemAt(pos);
	}

	const char* UString::raw() const {
		return p_->dataUtf8();
	}

	void UString::asU16String(api_out<std::u16string> result) const {
		p_->asU16String(*(result()));
	}

	void UString::asU32String(api_out<std::u32string> result) const {
		p_->asU32String(*(result()));
	}

	void UString::asStdString(api_out<std::string> result) const {
		p_->asStdString(*(result()));
	}

	bool UString::equals(const UString& str) const {
		return p_->equals(str);
	}

	bool UString::operator==(const UString& other) const {
		return p_->equals(other);
	}

	UString& UString::operator=(const UString& str) {
		p_.reset();
		p_ = std::make_unique<UStringPvt>();
		p_->setUtf8Data(str.raw());
		return *this;
	}

	UString& UString::operator=(UString&& str) noexcept {
		p_.reset();
		p_ = std::move(str.p_);
		//
		str.p_.reset();
		//
		return *this;
	}

	uint64_t UString::distance() const {
		return p_->distance();
	}

	UString::~UString() {
		p_.reset();
	}
}
