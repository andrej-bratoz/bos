#pragma once

namespace bax {

	template<typename T>
	struct api_in {
		api_in(T* data)
			: data_(data)
		{}
		api_in& operator=(T* param) {
			data_ = param;
			return *this;
		}
		const T* operator()() const {
			return data_;
		}
	private:
		T* data_;
	};

	template<typename T>
	struct api_out {
		api_out(T* data) : data_(data) {}
		api_out& operator=(T* param) {
			data_ = param;
			return *this;
		}

		T* operator()() {
			return data_;
		}

	private:
		T* data_;
	};
}
