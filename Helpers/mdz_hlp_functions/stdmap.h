#ifndef HLP_STDMAP_H
#define HLP_STDMAP_H

#include <map>

namespace Mantids { namespace Helpers {

/** @brief Return whether a map contains the requested key. */
template <typename Y,typename T>
bool contains( const std::map<T,Y>& haystack, const T& needle )
{
  return haystack.find(needle) != haystack.end();
}
}}


#endif // HLP_STDMAP_H
