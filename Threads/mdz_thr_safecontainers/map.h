#ifndef XMAP_H
#define XMAP_H

#include <mutex>
#include <condition_variable>
#include <map>
#include <set>
#include <atomic>

#include <unistd.h>
#include <stdexcept>

#include "mapitem.h"

namespace Mantids { namespace Threads { namespace Safe {

template <class T>
class Map
{
public:
    /** @brief Create an empty map of owned items. */
    Map() {}

    /** @brief Return the keys currently stored in the map. */
    std::set<T> getKeys();

    /** @brief Check whether the key is present, including an item being removed. */
    bool checkElement( const T & key );
    /** @brief Insert a non-null item, taking ownership only on success. */
    bool addElement( const T & key, MapItem * element );
    /** @brief Acquire a reader reference unless the item is being removed. */
    MapItem * openElement(const T & key);
    /** @brief Release a previously acquired reader reference. */
    bool releaseElement(const T & key);
    /** @brief Stop readers, wait for their references, and destroy the item. */
    bool destroyElement(const T & key);

    /** @brief Wait until every item has been removed. */
    void waitForEmpty();

private:
    struct sMapElement
    {
        sMapElement()
        {
            readers = 0;
            rdElement = nullptr;
        }
        MapItem *rdElement;
        std::atomic<uint32_t> readers;
        std::condition_variable cond_zeroReaders;
    };

    std::map<T,sMapElement> xMap;
    std::condition_variable cond_zeroMaps;
    std::mutex mutex_xMap;
};


template<class T>
std::set<T> Map<T>::getKeys()
{
    std::unique_lock<std::mutex> lock(mutex_xMap);
    std::set<T> ret;
    for (const auto & i : xMap)
    {
        ret.insert(i.first);
    }
    return ret;
}

template<class T>
bool Map<T>::checkElement(const T &key)
{
    std::unique_lock<std::mutex> lock(mutex_xMap);
    return (xMap.find(key) != xMap.end());
}

template<class T>
bool Map<T>::addElement(const T &key, MapItem *element)
{
    std::unique_lock<std::mutex> lock(mutex_xMap);
    if (element != nullptr && xMap.find(key) == xMap.end())
    {
        xMap[key].rdElement = element;
        return true;
    }
    return false;
}

// FAST
template<class T>
MapItem *Map<T>::openElement(const T &key)
{
    std::unique_lock<std::mutex> lock(mutex_xMap);
    if (xMap.find(key) != xMap.end() && xMap[key].rdElement)
    {
        xMap[key].readers++;
        return xMap[key].rdElement;
    }
    return nullptr;
}

// FAST
template<class T>
bool Map<T>::releaseElement(const T &key)
{
    std::unique_lock<std::mutex> lock(mutex_xMap);

    if (xMap.find(key) != xMap.end())
    {
        if (xMap[key].readers==0)
        {
            throw std::runtime_error("Invalid close on Mutex MAP");
        }

        xMap[key].readers--;
        // if no more readers... emit the signal to notify it:
        if (xMap[key].readers == 0)
        {
            xMap[key].cond_zeroReaders.notify_one();
        }
        return true;
    }
    return false;
}

template<class T>
bool Map<T>::destroyElement(const T &key)
{
    std::unique_lock<std::mutex> lock(mutex_xMap);

    if (    xMap.find(key) != xMap.end()
            && xMap[key].rdElement != nullptr )
    {
        // No more open readers and destroy element.. (inaccesible for openElement and for destroyElement)
        MapItem * delElement = xMap[key].rdElement;
        xMap[key].rdElement = nullptr;

        if (xMap[key].readers != 0)
        {
            // Call user code without the map lock: it may release readers itself.
            lock.unlock();
            delElement->stopReaders();
            lock.lock();
            xMap[key].cond_zeroReaders.wait(lock, [this, &key]{ return xMap[key].readers == 0; });
        }

        // Destructors can also access the map. Keep the key reserved until done.
        lock.unlock();
        delete delElement;
        lock.lock();
        xMap.erase(key);
        if (xMap.empty())
        {
            cond_zeroMaps.notify_all();
        }
        return true;
    }
    return false;
}

template<class T>
void Map<T>::waitForEmpty()
{
    std::unique_lock<std::mutex> lock(mutex_xMap);
    cond_zeroMaps.wait(lock, [this]{ return xMap.empty(); });
}

}}}

#endif // XMAP_H
