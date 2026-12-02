#ifndef TS_QUEUE_H
#define TS_QUEUE_H

#include <queue>
#include <atomic>
#include <mutex>
#include <condition_variable>
#include <cstdint>

namespace Mantids { namespace Threads { namespace Safe {

/**
 * @brief The Thread Safe Queue class
 */
template <class T>
class Queue
{
public:
    /** @brief Create an owning queue with the default item limit. */
    Queue()
    {
        maxItems = &localMaxItems;
        localMaxItems = 0xFFFFFFFF;
    }
    /** @brief Delete remaining items after all queue users have finished. */
    ~Queue()
    {
        std::unique_lock<std::mutex> lock(mQueue);
        while (_queue.size())
        {
            delete _queue.front();
            _queue.pop();
        }
    }
    /**
     * @brief setMaxItemsAsExternalPointer Set Max Queue Items as External Pointer
     * @param maxItems Max Queue Items Pointer, or null to use the local limit.
     */
    void setMaxItemsAsExternalPointer(std::atomic<size_t> * maxItems);
    /**
     * @brief setMaxItems Set the value of the current max items object
     * @param maxItems value
     */
    void setMaxItems(const size_t & maxItems);
    /**
     * @brief getMaxItems Get max items allowed
     * @return integer with max items allowed.
     */
    size_t getMaxItems();
    /**
     * @brief push Push a new item
     * @param item item to be pushed to the queue
     * @param tmout_msecs Timeout in milliseconds if the queue is full (default: 100 seconds), or zero if you don't want to wait
     * @return
     */
    bool push(T * item ,const uint32_t & tmout_msecs = 100000);
    /**
     * @brief pop Pop an item, transferring ownership to the caller.
     * @param tmout_msecs Timeout in milliseconds if the queue is empty (default: 100 seconds), or zero if you don't want to wait
     * @return the first item in the queue
     */
    T * pop(const uint32_t & tmout_msecs = 100000);
    /**
     * @brief size Current Queue Size
     * @return size in size_t format...
     */
    size_t size();

private:
    std::atomic<size_t> * maxItems;
    std::atomic<size_t> localMaxItems;
    std::mutex mQueue;
    std::condition_variable condNotEmpty, condNotFull;
    std::queue<T *> _queue;
};



template<class T>
void Queue<T>::setMaxItemsAsExternalPointer(std::atomic<size_t> *maxItems)
{
    std::unique_lock<std::mutex> lock(mQueue);
    this->maxItems = maxItems ? maxItems : &localMaxItems;
    // Synchronize pointer changes with wait predicates and wake blocked producers.
    condNotFull.notify_all();
}

template<class T>
void Queue<T>::setMaxItems(const size_t &maxItems)
{
    std::unique_lock<std::mutex> lock(mQueue);
    (*this->maxItems) = maxItems;
    condNotFull.notify_all();
}

template<class T>
size_t Queue<T>::getMaxItems()
{
    std::unique_lock<std::mutex> lock(mQueue);
    return *maxItems;
}

template<class T>
bool Queue<T>::push(T *item, const uint32_t &tmout_msecs)
{
    std::unique_lock<std::mutex> lock(mQueue);
    // A predicate keeps one deadline even when notifications do not free space.
    if (!condNotFull.wait_for(lock, std::chrono::milliseconds(tmout_msecs), [this]{ return _queue.size() < *maxItems; }))
    {
        return false;
    }
    _queue.push(item);
    lock.unlock();
    condNotEmpty.notify_one();
    return true;
}

template<class T>
T *Queue<T>::pop(const uint32_t &tmout_msecs)
{
    std::unique_lock<std::mutex> lock(mQueue);
    if (!condNotEmpty.wait_for(lock, std::chrono::milliseconds(tmout_msecs), [this]{ return !_queue.empty(); }))
    {
        return nullptr;
    }
    T * r = _queue.front();
    _queue.pop();
    lock.unlock();
    condNotFull.notify_one();
    return r;
}

template<class T>
size_t Queue<T>::size()
{
    std::unique_lock<std::mutex> lock(mQueue);
    return _queue.size();
}

}}}

#endif // TS_QUEUE_H
