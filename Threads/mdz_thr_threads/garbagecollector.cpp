#include "garbagecollector.h"
#include <errno.h>
#include <iostream>
#include <string>

using namespace Mantids::Threads;

using Ms = std::chrono::milliseconds;


GarbageCollector::GarbageCollector(const uint32_t &periodMS)
{
  //  std::cout << "setting GC to " << &gcRunner << std::endl << std::flush;
    gcFinished = false;
    gcThreadStatus = -1;
    gcPeriodMS = periodMS;
    gcRunner = nullptr;
    obj = nullptr;
}

void GarbageCollector::startGC(void (*gcRunner)(void *), void *obj, const char *threadName)
{
    std::unique_lock<std::mutex> lock(mutex_endNotificationLoop);
    if (xThreadGC.joinable() || gcFinished || gcRunner == nullptr)
    {
        return;
    }
    this->gcRunner = gcRunner;
    this->obj = obj;
    // The caller's thread name can disappear before the worker starts.
    const std::string name = threadName ? threadName : "GC:Generic";
    xThreadGC = std::thread([this, name]{ bgGCLoop(this, name.c_str()); });
}

GarbageCollector::~GarbageCollector()
{
    stopGC();
}

void GarbageCollector::stopGC()
{
    std::unique_lock<std::mutex> lock(mutex_endNotificationLoop);
    gcFinished = true;
    cond_endNotification.notify_one();
    lock.unlock();

    //std::cout << "finished and notified... GC " << &gcRunner << std::endl << std::flush;
    if (xThreadGC.joinable())
    {
        xThreadGC.join();
    }
    //std::cout << "deleting GC here." << std::endl << std::flush;
}

void GarbageCollector::loopGC()
{
    std::unique_lock<std::mutex> lock(mutex_endNotificationLoop);
  //  std::cout << "LOOPING gc" << std::endl << std::flush;

    while(!gcFinished)
    {
        if (!cond_endNotification.wait_for(lock,Ms(gcPeriodMS), [this]{ return gcFinished; }) && gcRunner != nullptr)
        {
           // std::cout << "running gc" << std::endl << std::flush;
            gcRunner(obj);
        }
        else
        {
         //   std::cout << "notified to terminate gc" << std::endl << std::flush;
        }
    }
}

void GarbageCollector::setGCPeriodMS(const uint32_t &msecs)
{
    gcPeriodMS = msecs;
}

void GarbageCollector::bgGCLoop(GarbageCollector *threadClass, const char * threadName)
{
#ifndef WIN32
    pthread_setname_np(pthread_self(), threadName);
#endif
    threadClass->loopGC();
}

