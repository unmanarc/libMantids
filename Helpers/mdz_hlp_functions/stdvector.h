#ifndef HLP_STDVECTOR_H
#define HLP_STDVECTOR_H

#include <algorithm>
#include <vector>

namespace Mantids { namespace Helpers {

/** @brief Return whether a vector contains the requested value. */
template <typename T>
bool contains( const std::vector<T>& haystack, const T& needle )
{
  return std::find(haystack.begin(), haystack.end(), needle) != haystack.end();
}


}}


#endif // HLP_STDVECTOR_H
