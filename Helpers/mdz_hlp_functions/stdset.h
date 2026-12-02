#ifndef HLP_STDSET_H
#define HLP_STDSET_H

#include <set>

namespace Mantids { namespace Helpers {

/** @brief Return whether a set contains the requested key. */
template <typename T>
bool contains( const std::set<T>& haystack, const T& needle )
{
  return haystack.find(needle) != haystack.end();
}


}}


#endif // HLP_STDSET_H
