#pragma once

#include <string>
#include <type_traits>

//! Builds compact JSON with its members in the order of the calls. Keys are
//! written as they are.
class JsonWriter
{
public:
	JsonWriter &begin_object(const char *key = nullptr) { return open(key, '{'); }
	JsonWriter &end_object() { return close('}'); }
	JsonWriter &begin_array(const char *key = nullptr) { return open(key, '['); }
	JsonWriter &end_array() { return close(']'); }

	template <typename T>
	JsonWriter &value(const T &value, const char *key = nullptr)
	{
		separate(key);
		if constexpr (std::is_same_v<T, bool>)
			out += value ? "true" : "false";
		else if constexpr (std::is_integral_v<T>)
			out += std::to_string(value);
		else
			append_string(value);
		return *this;
	}

	template <typename T>
	JsonWriter &field(const char *key, const T &field_value)
	{
		return value(field_value, key);
	}

	const std::string &str() const { return out; }

private:
	JsonWriter &open(const char *key, char bracket);
	JsonWriter &close(char bracket);
	void separate(const char *key);
	void append_string(const std::string &value);

	std::string out;
};
