/* STLport 4.0's hash<string>, which the Windows build's hash_map/hash_set of
 * std::string keys use (the game's DebugLineSystem): libstdc++'s __gnu_cxx
 * has none. STLport hashes the characters with __stl_hash_string, the SGI
 * function that libstdc++'s backward/hash_fun.h has too: the same hash
 * value for the same string. Included by the compat <hash_map>, <hash_set>. */
#pragma once
#include <backward/hash_fun.h>
#include <string>
namespace __gnu_cxx {
template<> struct hash<std::string> {
	size_t operator()(const std::string& s) const { return __stl_hash_string(s.c_str()); }
};
}
