#ifndef MUTEX_H
#define MUTEX_H

#include <mutex>

namespace Mantids { namespace Threads { namespace Sync {

typedef std::mutex Mutex;
// Give each guard a name and an explicit type for C++11 block lifetime locking.
#define MANTIDS_LOCK_MUTEX_NAME_INNER(x, y) x ## y
#define MANTIDS_LOCK_MUTEX_NAME(x, y) MANTIDS_LOCK_MUTEX_NAME_INNER(x, y)
#define Lock_Mutex(x) std::lock_guard<std::mutex> MANTIDS_LOCK_MUTEX_NAME(mantidsMutexLock, __LINE__)(x)

}}}

#endif // MUTEX_H
