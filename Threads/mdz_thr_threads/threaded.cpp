#include "threaded.h"
#include <iostream>

using namespace Mantids::Threads;

Threaded::Threaded()
{
    thrRunner = nullptr;
    objRunner = nullptr;
    thrStopper = nullptr;
    objStopper = nullptr;

    running = false;
    destroyOnExit = true;
    detached = false;
    threadRet = 0;
}

Threaded::~Threaded()
{
    join();
}

void Threaded::start()
{
    if (xThread.joinable() || detached || thrRunner == nullptr)
    {
        return;
    }
    // Publish the running state before the new thread can be observed.
    running = true;
    try
    {
        xThread = std::thread(Threaded::bgRunner, this);
    }
    catch (...)
    {
        running = false;
        throw;
    }
}

void Threaded::stop()
{
    if (thrStopper != nullptr)
    {
        thrStopper(objStopper);
    }
}

void Threaded::join()
{
    if (xThread.joinable())
    {
        xThread.join();
    }
}

void Threaded::detach()
{
    if (xThread.joinable())
    {
        xThread.detach();
        detached = true;
    }
}

void Threaded::setThreadRunner(void (*thrRunner)(void *), void *obj)
{
    this->thrRunner = thrRunner;
    this->objRunner = obj;
}

void Threaded::setThreadStopper(void (*thrStopper)(void *), void *obj)
{
    this->thrStopper = thrStopper;
    this->objStopper = obj;
}

void Threaded::bgRunner(Threaded *t)
{
    t->execRun();
}

void Threaded::execRun()
{
    running = true;
    if (thrRunner != nullptr)
    {
        thrRunner(objRunner);
    }
    running = false;
}

bool Threaded::isRunning() const
{
    return running;
}

bool Threaded::getDestroyOnExit() const
{
    return destroyOnExit;
}

void Threaded::setDestroyOnExit(bool value)
{
    destroyOnExit = value;
}
