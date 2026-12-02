#ifndef GarbageCollector_H
#define GarbageCollector_H

#include "threaded.h"

#include <condition_variable>
#include <mutex>

namespace Mantids { namespace Threads {

class GarbageCollector
{
public:
    /** @brief Initialize an idle collector with a period in milliseconds. */
    GarbageCollector(const uint32_t &periodMS = 3000);
    /** @brief Start a non-null collector callback once, copying the thread name. */
    void startGC(void (*gcRunner)(void *obj), void *obj, const char * threadName = "GC:Generic");

    /** @brief Stop the loop and join its thread if started. */
    virtual ~GarbageCollector();

    /** @brief Run periodic collection until destruction requests termination. */
    void loopGC();
    /** @brief Set the period used by subsequent collection waits. */
    void setGCPeriodMS(const uint32_t & msecs);

protected:
    /** @brief Stop collection before a derived class destroys callback state. */
    void stopGC();

private:
    /** @brief Name the worker and enter the collection loop. */
    static void bgGCLoop(GarbageCollector * threadClass, const char * threadName);

    int gcThreadStatus;

    std::mutex mutex_endNotificationLoop;
    std::condition_variable cond_endNotification;

    void (*gcRunner)(void *obj);
    void * obj;

    bool gcFinished;
    std::thread xThreadGC;
    std::atomic<uint32_t> gcPeriodMS;


};
}}

#endif // GarbageCollector_H
