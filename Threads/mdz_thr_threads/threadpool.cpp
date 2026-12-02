#include "threadpool.h"

#include <mdz_hlp_functions/random.h>
#include <iostream>
#include <cmath>
#include <stdexcept>

using namespace Mantids::Threads::Pool;


ThreadPool::ThreadPool(uint32_t threadsCount, uint32_t taskQueues)
{
    if (taskQueues == 0)
    {
        throw std::invalid_argument("Thread pool requires at least one task queue");
    }
    std::random_device rd;
    lRand.seed(rd());

    setTasksByQueueLimit(100);

    terminate = false;
    queuedElements = 0;
    this->threadsCount = threadsCount;
    for (size_t i =0; i<taskQueues;i++)
    {
        queues[i].init = true;
    }
}

ThreadPool::~ThreadPool()
{
    stop();
    for (auto & i : threads)
    {
        if (i.second.joinable())
        {
            i.second.join();
        }
    }
}

void ThreadPool::start()
{
    std::unique_lock<std::mutex> lk(mutexQueues);
    // Starting twice must not replace joinable worker threads.
    if (terminate || !threads.empty())
    {
        return;
    }
    for (size_t i =0; i<threadsCount;i++)
    {
        threads[i] = std::thread(taskProcessor, this);
    }
}

void ThreadPool::stop()
{
    std::unique_lock<std::mutex> lk(mutexQueues);
    terminate = true;
    // Producers can be waiting on any of the individual queues.
    for (auto & i : queues)
    {
        i.second.cond_removedElement.notify_all();
    }
    lk.unlock();
    cond_insertedElement.notify_all();
}

bool ThreadPool::pushTask(void (*task)(void *), void *data, uint32_t timeoutMS,  const float &priority, const std::string &key)
{
    std::unique_lock<std::mutex> lk(mutexQueues);

    // Don't insert on termination...
    if (terminate || task == nullptr || !std::isfinite(priority))
    {
        return false;
    }

    size_t currentQueue = getRandomQueueByKey(key,priority);

    // A predicate preserves the timeout across notifications and checks shutdown.
    const auto available = [this, currentQueue]
    {
        return terminate || queues[currentQueue].tasks.size() < tasksByQueueLimit;
    };
    if (timeoutMS == static_cast<uint32_t>(-1))
    {
        queues[currentQueue].cond_removedElement.wait(lk, available);
    }
    else if (!queues[currentQueue].cond_removedElement.wait_for(lk, std::chrono::milliseconds(timeoutMS), available))
    {
        return false;
    }
    if (terminate)
    {
        return false;
    }

    // Now is not full, insert it.
    Task toInsert;
    toInsert.data = data;
    toInsert.task = task;
    queues[currentQueue].tasks.push( toInsert );

    // Notify that there is one element in one of the lists...
    lk.unlock();
    cond_insertedElement.notify_one();
    return true;
}

ThreadPool::Task ThreadPool::popTask()
{
#ifndef _WIN32
     pthread_setname_np(pthread_self(), "tp_poptask");
#endif

    // lock and wait for an incoming task
    std::unique_lock<std::mutex> lk(mutexQueues);

    TasksQueue * tq = getRandomTaskQueueWithElements();
    while ( tq == nullptr )
    {
        // Check shutdown before waiting: its notification may have already arrived.
        if (terminate)
        {
            Task r;
            return r;
        }
        cond_insertedElement.wait(lk);
        tq = getRandomTaskQueueWithElements();
    }

    Task r= tq->tasks.front();
    tq->tasks.pop();

    // Notify!
    lk.unlock();
    tq->cond_removedElement.notify_one();
    return r;
}

ThreadPool::TasksQueue *ThreadPool::getRandomTaskQueueWithElements()
{
    std::vector<size_t> fullVector;
    // Randomize the full vector
    for (size_t i=0; i<queues.size(); ++i)
    {
        fullVector.push_back(i);
    }
    std::uniform_int_distribution<size_t> dis;
    mutexRandom.lock();
    Mantids::Helpers::Random::safe_random_shuffle(fullVector.begin(), fullVector.end(),static_cast<size_t>(dis(lRand)));
    mutexRandom.unlock();

    // Iterate full Vector...
    for ( size_t i : fullVector )
    {
        if (!queues[i].tasks.empty())
        {
            return &(queues[i]);
        }
    }
    return nullptr;
}

size_t ThreadPool::getRandomQueueByKey(const std::string &key, const float &priority)
{
    size_t x;
    std::vector<size_t> reducedVector;
    std::vector<size_t> fullVector;

    // Convert priority in vector elements...
    // Clamp before converting to avoid out-of-range floating point conversions.
    size_t elements = queues.size();
    if (priority < 1.0f)
    {
        elements = priority > 0.0f ? static_cast<size_t>(queues.size()*priority) : 0;
        if (elements == 0)
        {
            elements = 1;
        }
    }

    // Randomize the full vector using the hash of key
    for (size_t i=0; i<queues.size(); ++i)
    {
        fullVector.push_back(i);
    }
    Mantids::Helpers::Random::safe_random_shuffle(fullVector.begin(), fullVector.end(), hash_fn(key));

    // Copy the first n-elements (based on priority)
    for (size_t i=0;i<elements;i++)
    {
        reducedVector.push_back(fullVector[i]);
    }

    // Get random element from the reduced vector:
    std::uniform_int_distribution<> dis(0, static_cast<int>(elements-1));
    mutexRandom.lock();
    x = reducedVector.at( static_cast<size_t>(dis(lRand)) );
    mutexRandom.unlock();

    return x;
}

uint32_t ThreadPool::getTasksByQueueLimit() const
{
    return tasksByQueueLimit;
}

void ThreadPool::setTasksByQueueLimit(const uint32_t &value)
{
    std::unique_lock<std::mutex> lk(mutexQueues);
    tasksByQueueLimit = value;
    for (auto & i : queues)
    {
        i.second.cond_removedElement.notify_all();
    }
}

void ThreadPool::taskProcessor(ThreadPool *tp)
{
    for (Task task = tp->popTask();
         !task.isNull();
         task = tp->popTask())
    {
        //std::cout << "ejecutando " << task.data << std::endl << std::flush;
        task.task(task.data);
    }
}
