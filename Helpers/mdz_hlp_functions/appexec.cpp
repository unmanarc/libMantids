#include "appexec.h"

#ifdef _WIN32
#include <boost/algorithm/string/predicate.hpp>
#else
#include <unistd.h>
#include <sys/wait.h>
#endif

#include <string.h>
#include <stdexcept>
#include <sys/types.h>
#include <fcntl.h>
#include <cerrno>
#include <algorithm>

#ifdef _WIN32
#include <windows.h>

struct sAppPIPE {
    sAppPIPE()
    {
        hRead=INVALID_HANDLE_VALUE;
        hWrite=INVALID_HANDLE_VALUE;
    }
    ~sAppPIPE()
    {
        if (hRead!=INVALID_HANDLE_VALUE) CloseHandle(hRead);
        if (hWrite!=INVALID_HANDLE_VALUE) CloseHandle(hWrite);
    }

    SECURITY_ATTRIBUTES createInheritedSecAttribs()
    {
        SECURITY_ATTRIBUTES r;

        r.bInheritHandle = TRUE; // inherited pipe handles...
        r.lpSecurityDescriptor = nullptr;
        r.nLength = sizeof(SECURITY_ATTRIBUTES);

        return r;
    }
    int init()
    {
        SECURITY_ATTRIBUTES secAttribs = createInheritedSecAttribs();

        if (!CreatePipe(&hRead, &hWrite, &secAttribs, 0))
            return APPEXEC_ERR_CREATEPIPE;

        if (!SetHandleInformation(hRead, HANDLE_FLAG_INHERIT, 0))
            return APPEXEC_ERR_SETHANDLEINFORMATION;

        return 0;
    }

    HANDLE hRead,hWrite;
};
#endif

Mantids::Helpers::AppExec::sAppExecResult Mantids::Helpers::AppExec::blexec(const sAppExecCmd &cmd)
{
    sAppExecResult rt = {"",-1,APPEXEC_UNKNOWN};

#ifdef _WIN32
    ///////////////////////////////////////////////////////////////////////////////////
    // Variables definition
    STARTUPINFOA procInteractParams;
    PROCESS_INFORMATION runningProcInfo;
    sAppPIPE pipes;
    std::string sCmd;

    rt.output="";
    rt.result=-1;
    rt.error =APPEXEC_UNKNOWN;

    // Structs sanitization:
    memset(&runningProcInfo,0, sizeof(PROCESS_INFORMATION));
    memset(&procInteractParams,0, sizeof(STARTUPINFO));

    ///////////////////////////////////////////////////////////////////////////////////
    // create the execution path:
    sCmd+=cmd.arg0;
    for (size_t i=0;i<cmd.args.size();i++)
    {
        sCmd+=" " + cmd.args.at(i);
    }

    ///////////////////////////////////////////////////////////////////////////////////
    // Initialize the pipes for getting the process output:
    int err;
    if ((err=pipes.init())!=0)
        return {"",-1,err};

    procInteractParams.cb = sizeof(STARTUPINFO);
    procInteractParams.hStdInput = nullptr;
    procInteractParams.dwFlags |= STARTF_USESTDHANDLES;
    procInteractParams.hStdError = pipes.hWrite;
    procInteractParams.hStdOutput = pipes.hWrite;

    ///////////////////////////////////////////////////////////////////////////////////
    // Execute the process:
    if (!CreateProcessA(nullptr,(char *)sCmd.c_str(),nullptr,nullptr,TRUE,0,nullptr,nullptr,
                        &procInteractParams,  // STARTUPINFO process interaction
                        &runningProcInfo))
    {
        return {"",-1,APPEXEC_ERR_CREATEPROCESS};
    }

    CloseHandle(pipes.hWrite);
    pipes.hWrite = INVALID_HANDLE_VALUE;

    ///////////////////////////////////////////////////////////////////////////////////
    // Read the output:
    char buf[4096];
    for (;;)
    {
        DWORD bytesRead;
        if (    !ReadFile( pipes.hRead, buf, 4096, &bytesRead, nullptr)
                || bytesRead == 0 )
            break;
        rt.output += std::string(buf,0,bytesRead);
    }
    memset(buf,0,sizeof(buf));

    ///////////////////////////////////////////////////////////////////////////////////
    // Wait until program finishes:
    if (WaitForSingleObject(runningProcInfo.hProcess, INFINITE) == WAIT_FAILED)
    {
        CloseHandle(runningProcInfo.hThread);
        CloseHandle(runningProcInfo.hProcess);
        return {"",-1,APPEXEC_ERR_WAITFORSINGLEOBJECT};
    }

    DWORD lpExitCode;
    GetExitCodeProcess(runningProcInfo.hProcess, &lpExitCode);

    rt.result = lpExitCode;
    rt.error =APPEXEC_NOERR;

    CloseHandle(runningProcInfo.hThread);
    CloseHandle(runningProcInfo.hProcess);

#else
    // TODO:

#endif
    ///////////////////////////////////////////////////////////////////////////////////
    // Bye:
    return rt;
}


#ifndef _WIN32

Mantids::Helpers::AppSpawn::AppSpawn()
{
    child_pid = -1;
    piStdOut[0] = piStdOut[1] = -1;
    piStdErr[0] = piStdErr[1] = -1;
    attrp = nullptr;
    file_actionsp = &file_actions;

    if ((posix_spawn_file_actions_init (file_actionsp)) != 0)
    {
        throw std::runtime_error("Unable to create file actions in execution.");
    }

}

Mantids::Helpers::AppSpawn::~AppSpawn()
{
    if (file_actionsp)
    {
        posix_spawn_file_actions_destroy(file_actionsp);
    }
    for (int channel=0; channel<2; channel++)
    {
        int *channelPipe = channel == 0 ? piStdOut : piStdErr;
        for (int end=0; end<2; end++)
        {
            if (channelPipe[end] >= 0)
            {
                close(channelPipe[end]);
            }
        }
    }
}

bool Mantids::Helpers::AppSpawn::setExec(const std::string &path)
{
    if (
        #ifndef _WIN32
            !access(path.c_str(),X_OK)
        #else
            boost::iends_with(path,".exe") || boost::iends_with(path,".bat") || boost::iends_with(path,".com")
        #endif
            )
    {
        execPath = path;
        return true;
    }
    return false;
}

bool Mantids::Helpers::AppSpawn::addOpenFDToFile(const std::string &outFile, int fd)
{
    return file_actionsp && posix_spawn_file_actions_addopen (file_actionsp, fd, outFile.c_str(),
                                             O_WRONLY | O_CREAT | O_TRUNC, 0644)==0;
}

bool Mantids::Helpers::AppSpawn::redirectStdErrToStdOut()
{
    return file_actionsp && posix_spawn_file_actions_adddup2 (file_actionsp, STDOUT_FILENO, STDERR_FILENO)==0;
}

void Mantids::Helpers::AppSpawn::addArgument(const std::string &arg)
{
    arguments.push_back(arg);
}

void Mantids::Helpers::AppSpawn::addEnvironment(const std::string &env)
{
    environment.push_back(env);
}

bool Mantids::Helpers::AppSpawn::spawnProcess(bool pipeStdout, bool pipeStderr)
{
    if (!file_actionsp)
    {
        return false;
    }

    // Argument storage stays alive until posix_spawn has consumed the pointers.
    std::vector<char *> argv;
    argv.push_back(const_cast<char *>(execPath.c_str()));
    for (size_t i=0; i<arguments.size(); i++)
    {
        argv.push_back(const_cast<char *>(arguments[i].c_str()));
    }
    argv.push_back(nullptr);

    std::vector<std::string> _environment = environment;
    for (size_t i=0; environ[i]; i++)
    {
        _environment.push_back(environ[i]);
    }
    std::vector<char *> env;
    for (size_t i=0; i<_environment.size(); i++)
    {
        env.push_back(const_cast<char *>(_environment[i].c_str()));
    }
    env.push_back(nullptr);

    // Configure both channels identically and retain any setup error.
    int setupResult = 0;
    bool pipeCreationFailed = false;
    for (int channel=0; channel<2; channel++)
    {
        if ((channel == 0 && !pipeStdout) || (channel == 1 && !pipeStderr))
        {
            continue;
        }
        int *channelPipe = channel == 0 ? piStdOut : piStdErr;
        int destination = channel == 0 ? STDOUT_FILENO : STDERR_FILENO;
        if (pipe(channelPipe) != 0)
        {
            pipeCreationFailed = true;
            setupResult = errno;
            break;
        }
        // Move both ends away from standard descriptors, which may be closed.
        for (int end=0; end<2; end++)
        {
            if (channelPipe[end] <= STDERR_FILENO)
            {
                int descriptor = fcntl(channelPipe[end], F_DUPFD, STDERR_FILENO+1);
                if (descriptor < 0)
                {
                    setupResult = errno;
                    break;
                }
                close(channelPipe[end]);
                channelPipe[end] = descriptor;
            }
            if (fcntl(channelPipe[end], F_SETFD, FD_CLOEXEC) == -1)
            {
                setupResult = errno;
                break;
            }
        }
        if (setupResult != 0)
        {
            break;
        }
        setupResult = posix_spawn_file_actions_addclose(file_actionsp, channelPipe[0]);
        if (setupResult == 0)
        {
            setupResult = posix_spawn_file_actions_adddup2(file_actionsp, channelPipe[1], destination);
        }
        if (setupResult == 0)
        {
            setupResult = posix_spawn_file_actions_addclose(file_actionsp, channelPipe[1]);
        }
        if (setupResult != 0)
        {
            break;
        }
    }

    int spawnResult = setupResult;
    if (setupResult == 0)
    {
        spawnResult = posix_spawn(&child_pid, execPath.c_str(), file_actionsp, attrp,
                                 argv.data(), env.data());
    }
    if (spawnResult != 0)
    {
        child_pid = -1;
    }

    for (int channel=0; channel<2; channel++)
    {
        int *channelPipe = channel == 0 ? piStdOut : piStdErr;
        if (channelPipe[1] >= 0)
        {
            close(channelPipe[1]);
            channelPipe[1] = -1;
        }
        if (channelPipe[0] >= 0)
        {
            if (spawnResult == 0)
            {
                plist.push_back({channelPipe[0],POLLIN,0});
            }
            else
            {
                close(channelPipe[0]);
                channelPipe[0] = -1;
            }
        }
    }

    // Cleanup return values must never overwrite the process creation result.
    posix_spawn_file_actions_destroy(file_actionsp);
    file_actionsp = nullptr;
    if (pipeCreationFailed)
    {
        throw std::runtime_error("Unable to create pipes.");
    }
    return spawnResult == 0;
}

void Mantids::Helpers::AppSpawn::waitUntilProcessEnds()
{
    if (child_pid <= 0)
    {
        return;
    }
    int result;
    do
    {
        result = waitpid(child_pid, nullptr, 0);
    } while (result == -1 && errno == EINTR);
    if (result == child_pid || (result == -1 && errno == ECHILD))
    {
        child_pid = -1;
    }
}

std::set<int> Mantids::Helpers::AppSpawn::pollResponse()
{
    std::set<int> r;
    if (plist.empty())
    {
        return r;
    }
    int result;
    do
    {
        result = poll(plist.data(),plist.size(),-1);
    } while (result == -1 && errno == EINTR);
    if (result > 0)
    {
        for (size_t i=0; i<plist.size(); i++)
        {
            // A closed writer must be read once more to consume EOF and retire it.
            if ((plist[i].revents & (POLLIN | POLLHUP | POLLERR | POLLNVAL)) != 0)
            {
                if (plist[i].fd == piStdOut[0])
                {
                    r.insert(STDOUT_FILENO);
                }
                else if (plist[i].fd == piStdErr[0])
                {
                    r.insert(STDERR_FILENO);
                }
            }
        }
    }
    return r;
}

ssize_t Mantids::Helpers::AppSpawn::read(int fd, void *buf, size_t count)
{
    int *descriptor;
    if (fd == STDOUT_FILENO)
    {
        descriptor = &piStdOut[0];
    }
    else if (fd == STDERR_FILENO)
    {
        descriptor = &piStdErr[0];
    }
    else
    {
        throw std::runtime_error("AppSpawn: You should use stderr or stdout magic numbers in read function.");
    }
    ssize_t result;
    do
    {
        result = ::read(*descriptor,buf,count);
    } while (result == -1 && errno == EINTR);
    if (result == 0 && count != 0 && *descriptor >= 0)
    {
        // Remove exhausted pipes so one closed channel cannot hide another one.
        int closedDescriptor = *descriptor;
        close(closedDescriptor);
        *descriptor = -1;
        plist.erase(std::remove_if(plist.begin(),plist.end(),[closedDescriptor](const pollfd &entry) {
            return entry.fd == closedDescriptor;
        }),plist.end());
    }
    return result;
}
#endif
