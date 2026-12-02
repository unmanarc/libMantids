#ifndef THREADED_H
#define THREADED_H

#include <thread>
#include <atomic>

namespace Mantids { namespace Threads {

class Threaded
{
public:
    /** @brief Initialize an idle thread without callbacks. */
    Threaded();
    /** @brief Join the owned thread if it was started and is still attached. */
    virtual ~Threaded();

    // THREAD ASSOCIATED:
    /** @brief Start the configured runner once; ignore an absent runner. */
    void start();
    /** @brief Invoke the stopper when configured. */
    void stop();

    // STATUS:
    /** @brief Report whether the runner has started and has not returned. */
    bool isRunning() const;

    // Retained ownership setting; automatic deletion is not performed by this class.
    /** @brief Return the stored destroy-on-exit setting. */
    bool getDestroyOnExit() const;
    /** @brief Store the destroy-on-exit setting without changing object ownership. */
    void setDestroyOnExit(bool value);

    // CALLEABLE FROM THREAD:
    /** @brief Execute the configured runner and update its running status. */
    void execRun();
    /** @brief Detach an attached thread; the object must outlive the runner. */
    void detach();

    /** @brief Configure the runner before starting the thread. */
    void setThreadRunner(void (*thrRunner)(void *objRunner), void *objRunner);
    /** @brief Configure the optional stop callback before using the thread. */
    void setThreadStopper(void (*thrStopper)(void *objRunner), void *objRunner);

private:
    /** @brief Dispatch the background runner. */
    static void bgRunner(Threaded * t);

    /** @brief Join an attached thread from its owning thread. */
    void join();

    void (*thrRunner)(void *objRunner);
    void * objRunner;
    void (*thrStopper)(void *objRunner);
    void * objStopper;

    std::atomic<bool> running, destroyOnExit, detached;
    std::thread xThread;
    int threadRet;
};

}}

#endif // THREADED_H
