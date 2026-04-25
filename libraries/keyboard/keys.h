#pragma once

#include <string>
#include "types.h"

constexpr int KEY_NONE = -1;
constexpr int KEY_UNKNOWN = -2;

class Key
{
	int				m_Value;
	std::string		m_Name;
public:
	Key(int value = KEY_UNKNOWN, const std::string& name = "Unknown")
		: m_Value(value)
		, m_Name(name)
	{
	}
	int value() const { return m_Value; }
	const std::string& name() const { return m_Name; }

	bool is_valid() const { return m_Value != KEY_UNKNOWN && m_Value != KEY_NONE; }
};

inline bool operator==(const Key& key, int value)
{
	return key.value() == value;
}

inline bool operator==(int value, const Key& key)
{
	return key==value;
}

inline bool operator!=(const Key& key, int value)
{
	return !(key==value);
}

inline bool operator!=(int value, const Key& key)
{
	return !(key==value);
}

Key get_key(const std::string& name);
std::string get_key_name(int key_value);
