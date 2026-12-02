#ifndef THREADPOOL_H
#define THREADPOOL_H

#include <atomic>
#include <string>
#include <random>
#include <thread>
#include <queue>
#include <map>
#include <condition_variable>
#include <cstdint>
#include <vector>

namespace Mantids { namespace Threads {

namespace Pool {


// TODO: statistics
/**
 * @brief Advanced Thread Pool.
 */
class ThreadPool
{
public:

    struct Task
    {
        /** @brief Create an empty task, used to signal shutdown to consumers. */
        Task()
        {
            task = nullptr;
            data = nullptr;
        }

        /** @brief Check for the empty shutdown task. */
        bool isNull()
        {
            return task == nullptr && data == nullptr;
        }

        void (*task) (void *);
        void * data;
    };

    struct TasksQueue
    {
        /** @brief Initialize an empty task queue. */
        TasksQueue()
        {
            init=true;
        }
        std::queue<Task> tasks;
        std::condition_variable cond_removedElement;
        bool init;
    };

    /**
     * @brief ThreadPool Initialize thread pool
     * @param threadsCount concurrent threads initialized
     * @param taskQueues available queues
     * @throws std::invalid_argument if taskQueues is zero.
     */
    ThreadPool(uint32_t threadsCount = 52, uint32_t taskQueues = 36);
    /** @brief Stop the pool and join all started workers after queued work finishes. */
    ~ThreadPool();
    /**
     * @brief start Start task consumer threads once, unless already stopped.
     */
    void start();
    /**
     * @brief stop Reject new tasks, wake waiters, and let consumers drain queued tasks.
     */
    void stop();
    /**
     * @brief addTask Add Task
     * @param task task function
     * @param data data passed to task
     * @param timeoutMS timeout if insertion queue is full
     * @param key key used to determine the priority schema
     * @param priority value between (0-1] to determine how many queues are available for insertion
     * @return true if inserted, false if timed out, stopped, or task/priority is invalid.
     */
    bool pushTask( void (*task)(void *), void * data , uint32_t timeoutMS = static_cast<uint32_t>(-1), const float & priority=0.5, const std::string & key = "");
    /**
     * @brief popTask function used by thread processor
     * @return task
     */
    Task popTask();
    /**
     * @brief getTasksByQueueLimit Get how many task will receive a queue
     * @return max task count
     */
    uint32_t getTasksByQueueLimit() const;
    /**
     * @brief getTasksByQueueLimit Set max tasks will receive a queue
     */
    void setTasksByQueueLimit(const uint32_t &value);

private:

    /** @brief Execute tasks until shutdown leaves no queued work. */
    static void taskProcessor(ThreadPool * tp);

    /** @brief Pick a queue under mutexQueues using the key and clamped priority. */
    size_t getRandomQueueByKey(const std::string & key, const float & priority);
    /** @brief Find a nonempty queue under mutexQueues, or return null. */
    TasksQueue * getRandomTaskQueueWithElements(  );

    // TERMINATION:
    bool terminate;

    // LIMITS:
    std::atomic<uint32_t> tasksByQueueLimit;

    // THREADS:
    std::map<size_t,std::thread> threads;
    uint32_t threadsCount;

    // QUEUE OPERATIONS/CONDITIONS:
    std::map<size_t,TasksQueue> queues;
    std::mutex mutexQueues;
    std::condition_variable cond_insertedElement;
    std::condition_variable empty;
    uint32_t queuedElements;

    // RANDOM:
    std::hash<std::string> hash_fn;
    std::mutex mutexRandom;
    std::minstd_rand0 lRand;
};

}

}}

#endif // THREADPOOL_H

// TODO: Failed task what to do?, using

