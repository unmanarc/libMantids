#ifndef HLP_STDLIST_H
#define HLP_STDLIST_H

#include <algorithm>
#include <list>

namespace Mantids { namespace Helpers {

/** @brief Return whether a list contains the requested value. */
template <typename T>
bool contains( const std::list<T>& haystack, const T& needle )
{
  return std::find(haystack.begin(), haystack.end(), needle) != haystack.end();
}

}}


#endif // HLP_STDLIST_H
