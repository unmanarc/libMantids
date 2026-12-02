#include <mdz_thr_threads/threaded.h>
#include <mdz_thr_threads/threadpool.h>
#include <mdz_thr_threads/garbagecollector.h>
#include <mdz_thr_safecontainers/queue.h>
#include <mdz_thr_safecontainers/map.h>
#include <mdz_thr_mutex/mutex.h>
#include <mdz_thr_mutex/lock_shared.h>

#include <chrono>
#include <future>
#include <iostream>
#include <limits>
#include <memory>
#include <stdexcept>
#include <vector>

using namespace Mantids::Threads;
using Ms = std::chrono::milliseconds;
using Clock = std::chrono::steady_clock;

namespace ThreadsTests {

/** @brief Fail regressions even when assertions are disabled. */
void require(bool result, const std::string &message)
{
    if (!result)
    {
        throw std::runtime_error(message);
    }
}

/** @brief Wait for asynchronous state with a bounded deadline. */
template<class Predicate>
void await(Predicate predicate, const std::string &message)
{
    const auto deadline = Clock::now() + Ms(2000);
    while (!predicate() && Clock::now() < deadline)
    {
        std::this_thread::sleep_for(Ms(1));
    }
    require(predicate(), message);
}

/** @brief Count callback invocations using caller-owned state. */
void increment(void *data)
{
    static_cast<std::atomic<unsigned> *>(data)->fetch_add(1);
}

/** @brief Provide a runner that cannot finish until explicitly released. */
struct BlockedRunner
{
    std::promise<void> entered;
    std::promise<void> release;
    std::shared_future<void> released;
    std::atomic<unsigned> calls;

    /** @brief Initialize the runner's synchronization state. */
    BlockedRunner() : released(release.get_future().share()), calls(0) {}

    /** @brief Announce entry and block until the test releases the runner. */
    static void run(void *data)
    {
        BlockedRunner *state = static_cast<BlockedRunner *>(data);
        state->calls++;
        state->entered.set_value();
        state->released.wait();
    }

    /** @brief Release the blocked runner through Threaded::stop. */
    static void stop(void *data)
    {
        static_cast<BlockedRunner *>(data)->release.set_value();
    }
};

/** @brief Cover unstarted, repeated-start, joined and detached thread lifetimes. */
void lifecycle()
{
    {
        Threaded idle;
        require(!idle.isRunning(), "new thread is idle");
        idle.stop();
        idle.detach();
        idle.start();
        idle.execRun();
        require(!idle.isRunning(), "absent runner remains idle");
        require(idle.getDestroyOnExit(), "default ownership setting is retained");
        idle.setDestroyOnExit(false);
        require(!idle.getDestroyOnExit(), "ownership setting can be updated");
        GarbageCollector idleGC;
        idleGC.startGC(nullptr, nullptr);
    }
    BlockedRunner state;
    {
        Threaded thread;
        thread.setThreadRunner(BlockedRunner::run, &state);
        thread.setThreadStopper(BlockedRunner::stop, &state);
        thread.start();
        require(thread.isRunning(), "start publishes running state");
        state.entered.get_future().wait();
        thread.start();
        thread.stop();
    }
    require(state.calls == 1, "repeated start does not duplicate a runner");
    std::atomic<unsigned> detachedCalls(0);
    {
        Threaded thread;
        thread.setThreadRunner(increment, &detachedCalls);
        thread.start();
        thread.detach();
        thread.detach();
        // Detachment transfers thread ownership; keep the object alive until exit.
        await([&]{ return !thread.isRunning(); }, "detached runner finished");
    }
    require(detachedCalls == 1, "detached runner executed once");
    std::atomic<unsigned> collections(0);
    {
        GarbageCollector gc(5);
        gc.startGC(increment, &collections, std::string("temporary-name").c_str());
        gc.startGC(increment, &collections);
        await([&]{ return collections.load() != 0; }, "periodic collector executes");
    }
    const unsigned stoppedCount = collections;
    std::this_thread::sleep_for(Ms(20));
    require(collections == stoppedCount, "collector joins before destruction returns");
}

/** @brief Verify exact queue capacity, invalid inputs and concurrent task draining. */
void pool()
{
    {
        Pool::ThreadPool unstarted;
    }
    bool rejected = false;
    try
    {
        Pool::ThreadPool invalid(1, 0);
    }
    catch (const std::invalid_argument &)
    {
        rejected = true;
    }
    require(rejected, "zero task queues fail deterministically");
    std::atomic<unsigned> count(0);
    {
        Pool::ThreadPool pool(0, 1);
        pool.setTasksByQueueLimit(1);
        require(pool.pushTask(increment, &count, 0), "first task fits");
        require(!pool.pushTask(increment, &count, 0), "queue respects its exact limit");
        require(!pool.pushTask(nullptr, &count, 0), "null callbacks are rejected");
        require(!pool.pushTask(increment, &count, 0, std::numeric_limits<float>::quiet_NaN()), "NaN priority is rejected");
        Pool::ThreadPool::Task task = pool.popTask();
        task.task(task.data);
        require(pool.pushTask(increment, &count, 0, -1.0f), "finite low priority is clamped");
        task = pool.popTask();
        task.task(task.data);
        require(pool.pushTask(increment, &count, 0, std::numeric_limits<float>::max()), "finite high priority is clamped");
        pool.stop();
        task = pool.popTask();
        task.task(task.data);
        require(pool.popTask().isNull(), "stopped empty pool never waits");
    }
    require(count == 3, "manual consumers drain accepted tasks");
    const unsigned taskCount = 1200;
    std::unique_ptr<std::atomic<unsigned>[]> executions(new std::atomic<unsigned>[taskCount]);
    for (unsigned i = 0; i < taskCount; ++i)
    {
        executions[i] = 0;
    }
    std::atomic<unsigned> failures(0);
    {
        Pool::ThreadPool pool(6, 5);
        pool.setTasksByQueueLimit(3);
        pool.start();
        pool.start();
        std::vector<std::thread> producers;
        for (unsigned producer = 0; producer < 4; ++producer)
        {
            producers.emplace_back([&, producer]
            {
                for (unsigned i = producer; i < taskCount; i += 4)
                {
                    if (!pool.pushTask(increment, &executions[i], 2000, 0.7f, std::to_string(producer)))
                    {
                        failures++;
                    }
                }
            });
        }
        for (auto &producer : producers)
        {
            producer.join();
        }
        pool.stop();
        require(!pool.pushTask(increment, &count, 0), "stopped pool rejects new tasks");
    }
    require(failures == 0, "all concurrent producers inserted their work");
    for (unsigned i = 0; i < taskCount; ++i)
    {
        require(executions[i] == 1, "accepted tasks run exactly once before destruction returns");
    }
}

/** @brief Verify shutdown wakes both producer and consumer waiters. */
void shutdown()
{
    std::atomic<unsigned> count(0);
    Pool::ThreadPool pool(0, 3);
    pool.setTasksByQueueLimit(0);
    std::vector<std::future<bool>> producers;
    for (unsigned i = 0; i < 6; ++i)
    {
        producers.emplace_back(std::async(std::launch::async, [&]{ return pool.pushTask(increment, &count); }));
    }
    for (auto &producer : producers)
    {
        require(producer.wait_for(Ms(10)) == std::future_status::timeout, "zero capacity blocks producers");
    }
    pool.stop();
    for (auto &producer : producers)
    {
        require(producer.wait_for(Ms(1000)) == std::future_status::ready, "stop wakes each producer");
        require(!producer.get(), "shutdown does not accept blocked tasks");
    }
    pool.start();
    require(pool.popTask().isNull(), "start after stop does not revive the pool");
    for (unsigned iteration = 0; iteration < 40; ++iteration)
    {
        Pool::ThreadPool consumerPool(4, 2);
        consumerPool.start();
        consumerPool.stop();
    }
    Pool::ThreadPool consumerPool(0, 1);
    auto consumer = std::async(std::launch::async, [&]{ return consumerPool.popTask().isNull(); });
    require(consumer.wait_for(Ms(20)) == std::future_status::timeout, "consumer waits on an empty pool");
    consumerPool.stop();
    require(consumer.wait_for(Ms(1000)) == std::future_status::ready && consumer.get(), "stop wakes a waiting consumer");
}

/** @brief Verify queue and pool timeouts remain bounded despite repeated notifications. */
void timeouts()
{
    std::atomic<unsigned> count(0);
    Pool::ThreadPool pool(0, 1);
    pool.setTasksByQueueLimit(0);
    Safe::Queue<int> queue;
    queue.setMaxItems(0);
    auto producer = std::async(std::launch::async, [&]{ return pool.pushTask(increment, &count, 80); });
    int item = 1;
    auto queueProducer = std::async(std::launch::async, [&]{ return queue.push(&item, 80); });
    // Keep waking producers without making their queue available.
    const auto deadline = Clock::now() + Ms(350);
    while (Clock::now() < deadline)
    {
        pool.setTasksByQueueLimit(0);
        queue.setMaxItems(0);
        std::this_thread::sleep_for(Ms(3));
    }
    require(producer.wait_for(Ms(0)) == std::future_status::ready, "pool notifications do not restart timeout");
    require(queueProducer.wait_for(Ms(0)) == std::future_status::ready, "queue notifications do not restart timeout");
    require(!producer.get() && !queueProducer.get(), "full queues report timeout");
    const auto started = Clock::now();
    require(queue.pop(30) == nullptr, "empty queue pop times out");
    require(Clock::now() - started >= Ms(20), "pop honors a nonzero wait");
}

/** @brief Verify FIFO ownership, producer wakeups and external capacity pointers. */
void queue()
{
    Safe::Queue<int> queue;
    queue.setMaxItems(1);
    require(queue.push(new int(1), 0), "first queue item fits");
    std::unique_ptr<int> second(new int(2));
    require(!queue.push(second.get(), 0), "full queue keeps caller ownership");
    auto producer = std::async(std::launch::async, [&]{ return queue.push(second.get(), 1000); });
    require(producer.wait_for(Ms(20)) == std::future_status::timeout, "producer waits for capacity");
    queue.setMaxItems(2);
    require(producer.wait_for(Ms(500)) == std::future_status::ready && producer.get(), "increasing capacity wakes producer");
    second.release();
    std::unique_ptr<int> first(queue.pop(0));
    second.reset(queue.pop(0));
    require(first && second && *first == 1 && *second == 2, "queue preserves FIFO ordering");
    require(queue.size() == 0 && queue.pop(0) == nullptr, "empty queue supports immediate pop");

    std::atomic<size_t> external(0);
    queue.setMaxItemsAsExternalPointer(&external);
    std::unique_ptr<int> third(new int(3));
    auto externalProducer = std::async(std::launch::async, [&]{ return queue.push(third.get(), 1000); });
    require(externalProducer.wait_for(Ms(20)) == std::future_status::timeout, "external zero limit blocks");
    queue.setMaxItemsAsExternalPointer(nullptr);
    require(queue.getMaxItems() == 2, "null external pointer restores local limit");
    require(externalProducer.wait_for(Ms(500)) == std::future_status::ready && externalProducer.get(), "pointer change wakes producer");
    third.release();
    third.reset(queue.pop(0));

    std::atomic<unsigned> produced(0), consumed(0);
    queue.setMaxItems(3);
    std::thread writer([&]
    {
        for (unsigned i = 0; i < 500; ++i)
        {
            std::unique_ptr<int> value(new int(static_cast<int>(i)));
            if (queue.push(value.get(), 1000))
            {
                value.release();
                produced++;
            }
        }
    });
    for (unsigned i = 0; i < 500; ++i)
    {
        std::unique_ptr<int> value(queue.pop(1000));
        if (value && *value == static_cast<int>(i))
        {
            consumed++;
        }
    }
    writer.join();
    require(produced == 500 && consumed == 500, "producer and consumer exchange all values in order");
}

/** @brief Exercise callbacks that reenter their owning map. */
class ReentrantItem : public Safe::MapItem
{
public:
    /** @brief Keep the map and destruction counter available to callbacks. */
    ReentrantItem(Safe::Map<int> &map, unsigned &destroyed) : map(map), destroyed(destroyed) {}
    /** @brief Verify item destruction can inspect the owning map. */
    ~ReentrantItem() override
    {
        map.getKeys();
        destroyed++;
    }
protected:
    /** @brief Release a reader synchronously, requiring an unlocked map mutex. */
    void stopSignal() override
    {
        require(xMapFinished, "stop flag is published before callback");
        require(!map.openElement(1), "removing item cannot acquire new readers");
        require(map.releaseElement(1), "stop callback can release the reader");
    }
private:
    Safe::Map<int> &map;
    unsigned &destroyed;
};

/** @brief Verify reader lifetimes, reentrant callbacks and all empty-map waiters. */
void map()
{
    Safe::Map<int> map;
    unsigned destroyed = 0;
    require(!map.addElement(0, nullptr), "null items cannot strand a key");
    require(map.addElement(1, new ReentrantItem(map, destroyed)), "map accepts a new item");
    require(map.openElement(1) != nullptr, "map opens a reader");
    require(map.destroyElement(1), "stop callback can synchronously release a reader");
    require(destroyed == 1 && map.getKeys().empty(), "item destructor can inspect the map");

    require(map.addElement(2, new Safe::MapItem), "map accepts another item");
    require(map.openElement(2) != nullptr, "second item has an active reader");
    auto destroyer = std::async(std::launch::async, [&]{ return map.destroyElement(2); });
    await([&]
    {
        if (map.openElement(2) != nullptr)
        {
            map.releaseElement(2);
            return false;
        }
        return true;
    }, "destroyer prevents new readers");
    require(destroyer.wait_for(Ms(20)) == std::future_status::timeout, "destruction waits for outstanding reader");
    require(map.releaseElement(2), "reader releases after destruction begins");
    require(destroyer.get(), "destruction completes after final reader");
    require(!map.destroyElement(2) && !map.releaseElement(2), "removed key remains absent");

    require(map.addElement(3, new Safe::MapItem), "empty waiters have an item to await");
    std::vector<std::future<void>> waiters;
    for (unsigned i = 0; i < 4; ++i)
    {
        waiters.emplace_back(std::async(std::launch::async, [&]{ map.waitForEmpty(); }));
    }
    for (auto &waiter : waiters)
    {
        require(waiter.wait_for(Ms(10)) == std::future_status::timeout, "nonempty map blocks waiters");
    }
    require(map.destroyElement(3), "last item is removed");
    for (auto &waiter : waiters)
    {
        require(waiter.wait_for(Ms(500)) == std::future_status::ready, "all empty-map waiters wake");
        waiter.get();
    }
    map.waitForEmpty();
}

/** @brief Verify C++11 mutex guards and shared/exclusive lock exclusion. */
void mutex()
{
    Sync::Mutex mutex;
    unsigned count = 0;
    std::vector<std::thread> workers;
    for (unsigned i = 0; i < 4; ++i)
    {
        workers.emplace_back([&]
        {
            for (unsigned j = 0; j < 1000; ++j)
            {
                Lock_Mutex(mutex);
                count++;
            }
        });
    }
    for (auto &worker : workers)
    {
        worker.join();
    }
    require(count == 4000, "mutex macro keeps a named C++11 guard until scope exit");

    Sync::Mutex_Shared shared;
    std::promise<void> release;
    auto released = release.get_future().share();
    std::promise<void> firstEntered, secondEntered;
    std::thread first([&]
    {
        Sync::Lock_RD lock(shared);
        firstEntered.set_value();
        released.wait();
    });
    std::thread second([&]
    {
        Sync::Lock_RD lock(shared);
        secondEntered.set_value();
        released.wait();
    });
    require(firstEntered.get_future().wait_for(Ms(500)) == std::future_status::ready, "first reader acquires lock");
    require(secondEntered.get_future().wait_for(Ms(500)) == std::future_status::ready, "second reader shares lock");
    auto writer = std::async(std::launch::async, [&]
    {
        Sync::Lock_RW lock(shared);
        return true;
    });
    require(writer.wait_for(Ms(20)) == std::future_status::timeout, "writer waits while readers hold lock");
    release.set_value();
    first.join();
    second.join();
    require(writer.get(), "writer acquires lock after readers finish");
    Sync::Lock_RW exclusive(shared);
    // Disabled guards must neither acquire nor release the underlying lock.
    Sync::Lock_RD disabledReader(shared, true);
    Sync::Lock_RW disabledWriter(shared, true);
}

}

/** @brief Run a named case so CTest can bound deadlock regressions individually. */
int main(int argc, char **argv)
{
    try
    {
        const std::string test = argc == 2 ? argv[1] : "";
        if (test == "lifecycle") { ThreadsTests::lifecycle(); }
        else if (test == "pool") { ThreadsTests::pool(); }
        else if (test == "shutdown") { ThreadsTests::shutdown(); }
        else if (test == "timeouts") { ThreadsTests::timeouts(); }
        else if (test == "queue") { ThreadsTests::queue(); }
        else if (test == "map") { ThreadsTests::map(); }
        else if (test == "mutex") { ThreadsTests::mutex(); }
        else { throw std::runtime_error("Unknown threads regression case"); }
    }
    catch (const std::exception &error)
    {
        std::cerr << error.what() << std::endl;
        return 1;
    }
    return 0;
}
