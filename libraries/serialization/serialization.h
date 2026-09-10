#pragma once

#include <iostream>
#include <fstream>
#include <sstream>
#include <boost/archive/xml_oarchive.hpp>
#include <boost/archive/xml_iarchive.hpp>
#include <boost/serialization/nvp.hpp>
#include <boost/serialization/shared_ptr.hpp>
#include <boost/serialization/vector.hpp>
#include <boost/serialization/string.hpp>
#include "xstring.h"

#define SERIALIZE_THIS\
	template<class Archive>\
	void serialize(Archive& ar, const unsigned int)

#define SERIALIZE(member) ar & BOOST_SERIALIZATION_NVP(member)



template<typename T>
inline xstring serialize_to_string(const T& obj)
{
	std::ostringstream os;
	{
		boost::archive::xml_oarchive ar(os);
		ar & BOOST_SERIALIZATION_NVP(obj);
	}
	return xstring(os.str());
}

template<typename T>
inline T deserialize_from_string(const xstring& str)
{
	T obj;
	std::istringstream is(str);
	boost::archive::xml_iarchive ar(is);
	ar & BOOST_SERIALIZATION_NVP(obj);
	return obj;
}

template<typename T>
inline void serialize_to_file(const xstring& filename, const T& obj)
{
	std::ofstream os(filename.c_str());
	boost::archive::xml_oarchive ar(os);
	ar & BOOST_SERIALIZATION_NVP(obj);
}

template<typename T>
inline T deserialize_from_file(const xstring& filename)
{
	T obj;
	std::ifstream is(filename.c_str());
	if (is.fail()) return obj;
	boost::archive::xml_iarchive ar(is);
	ar & BOOST_SERIALIZATION_NVP(obj);
	return obj;
}
