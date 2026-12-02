#include "application.h"

// STD:
#include <stdio.h>
#include <signal.h>

#ifndef _WIN32
#include <syslog.h>
#include <linux/limits.h>
#include <poll.h>
#else
#include <windows.h>
#include <mdz_mem_vars/w32compat.h>
#endif

#include <fcntl.h>
// STL:
#include <iostream>
#include <fstream>
// SYS:
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/time.h>

#include <string.h>
#include <unistd.h>

#include <mdz_mem_vars/a_var.h>
#include <mdz_hlp_functions/mem.h>

using namespace std;

Mantids::Application::Arguments::GlobalArguments globalArgs;

void catch_sigterm();

#ifndef _WIN32
// LOCK:
static int lockfd = -1;
static string pidFile;

static void daemonize();
/** @brief Release the daemon's process lock if it is held. */
static void free_lock();
void pidCheck();
[[noreturn]] void exitRoutine(int, siginfo_t *, void *);

#else

#define	LOG_PID		0x01
#define	LOG_LOCAL5	(21<<3)
#define	LOG_EMERG	0
#define	LOG_ALERT	1
#define	LOG_CRIT	2
#define	LOG_ERR		3
#define	LOG_WARNING	4
#define	LOG_NOTICE	5
#define	LOG_INFO	6
#define	LOG_DEBUG	7

// TODO: IMPLEMENT THIS FUNCTIONS IN WIN32...
void openlog(const char *ident, int option, int facility) {}
int syslog(int type, char *bufp) { return -1; }
int syslog(int type, char *bufp, int len) { return -1; }
void closelog() {}

#endif

using namespace Mantids::Application;

static Application *appPTR = nullptr;

int StartApplication(int argc, char *argv[], Application *_app)
{
    if (!_app || argc <= 0 || !argv || !argv[0])
    {
        return EXIT_FAILURE;
    }
#ifdef _WIN32
    setvbuf(stdout, NULL, _IONBF, 0);
    setvbuf(stderr, NULL, _IONBF, 0);
#endif

#ifndef _WIN32
    pthread_setname_np(pthread_self(), "APP:Start");
#endif
    appPTR = _app;
    // Get program name from program path.
    globalArgs.initProgramName(argv[0]);
#ifndef _WIN32
    globalArgs.setGid(getgid());
    globalArgs.setUid(getuid());
#endif
    // Local default cmd options...
#ifndef _WIN32
    globalArgs.addCommandLineOption("Service Options",   0, "daemon" , "Run as daemon."         , "0", Mantids::Memory::Abstract::Var::TYPE_BOOL );
#endif

    // be careful to sanitize install parameters, because it can affect the security.
    globalArgs.addCommandLineOption("Service Options",   0, "install" , "Install this program with systemd file/service name", "", Mantids::Memory::Abstract::Var::TYPE_STRING );
    globalArgs.addCommandLineOption("Service Options",   0, "reinstall" , "Reinstall this program if it's already installed", "0", Mantids::Memory::Abstract::Var::TYPE_BOOL );
    globalArgs.addCommandLineOption("Service Options",   0, "uninstall" , "Uninstall this program with systemd file/service name", "", Mantids::Memory::Abstract::Var::TYPE_STRING );

    globalArgs.addCommandLineOption("Other Options",     0, "debugparams" , "Debug parameters and exit."         , "0", Mantids::Memory::Abstract::Var::TYPE_BOOL );
    globalArgs.addCommandLineOption("Other Options"  ,   0, "verbose", "Set verbosity level."   , "0", Mantids::Memory::Abstract::Var::TYPE_UINT8 );
    globalArgs.addCommandLineOption("Other Options"  ,  'h', "help"   , "Show information usage.", "0", Mantids::Memory::Abstract::Var::TYPE_BOOL  );

    /////////////////////////
    struct timeval time;
    gettimeofday(&time,nullptr);
    srand(((time.tv_sec * 1000) + (time.tv_usec / 1000))*getpid());

    // Init vars...
    appPTR->_initvars(argc,argv, &globalArgs);
    // Print program description:
    globalArgs.printProgramHeader();
    // Parse program options.
    if (!globalArgs.parseCommandLineOptions(argc,argv))
    {
        cout << "# ERR: Failed to Load CMD Line Parameters." << endl << flush;
        return -2;
    }

    // Check if it's a help program:
    if (globalArgs.getCommandLineOptionBooleanValue(globalArgs.getDefaultHelpOption()))
    {
        globalArgs.printHelp();
        return 0;
    }

    if (globalArgs.getCommandLineOptionBooleanValue("debugparams"))
    {
        globalArgs.printCurrentProgramOptionsValues();
        return 0;
    }

    if (    globalArgs.getCommandLineOptionValue("install")->toString() != "" ||
            globalArgs.getCommandLineOptionValue("uninstall")->toString() != ""
            )
    {
        // :)
#ifdef _WIN32

        // TODO: windows service or something like?
        fprintf(stderr,"Not supported yet.\n");

#else
        bool uninstall = false;
        std::string serviceName = globalArgs.getCommandLineOptionValue("install")->toString();
        if (serviceName.empty())
        {
            serviceName = globalArgs.getCommandLineOptionValue("uninstall")->toString();
            uninstall = true;
        }

        // Linux? -> systemd
        std::ofstream outfile;
        std::string serviceFilePath = "/etc/systemd/system/"  +  serviceName  +  ".service";
        if (getuid()!=0)
        {
            char *homedir = getenv("HOME");
            if (homedir == nullptr)
            {
                fprintf(stderr,"# ERR: Undefined HOME directory...\n");
                return -7;
            }
            serviceFilePath = std::string(homedir) + "/.config/systemd/user/"  +  serviceName  +  ".service";
        }

        if (uninstall)
        {
            if (access(serviceFilePath.c_str(), F_OK))
            {
                fprintf(stderr,"# ERR: Can't uninstall service '%s' not installed here\n", serviceName.c_str());
                return -10;
            }

            system( getuid()!=0 ? ("/usr/bin/systemctl --user disable --now " + serviceName).c_str() : ("/usr/bin/systemctl disable --now " + serviceName).c_str());
            unlink(serviceFilePath.c_str());
            system( getuid()!=0 ? "/usr/bin/systemctl --user daemon-reload" : "/usr/bin/systemctl daemon-reload");

            fprintf(stderr,"# Uninstalled systemd service '%s'...\n", serviceName.c_str());
        }
        else
        {
            if (!access(serviceFilePath.c_str(), F_OK) && !globalArgs.getCommandLineOptionBooleanValue("reinstall") )
            {
                fprintf(stderr,"# ERR: Service already exists, try using --reinstall=1...\n");
                return -9;
            }

            char cwd[PATH_MAX];
            if (getcwd(cwd, sizeof(cwd)) == NULL)
            {
                fprintf(stderr,"# ERR: Error getting CWD...\n");
                return -11;
            }
            // argv[0] may be a bare command found through PATH rather than a local file.
            char executablePath[PATH_MAX];
            if (!realpath("/proc/self/exe", executablePath) && !realpath(argv[0], executablePath))
            {
                fprintf(stderr,"# ERR: Error resolving executable path...\n");
                return -11;
            }
            outfile.open(serviceFilePath, std::ios_base::out);

            if (outfile.is_open())
            {

                std::string envs;

                char *ldlibrarypath = getenv("LD_LIBRARY_PATH");
                if (ldlibrarypath != nullptr)
                {
                    envs=std::string("LD_LIBRARY_PATH=") + ldlibrarypath;
                }

                outfile  <<   "[Unit]\n"
                              "Description=" << globalArgs.getDescription() << "\n"
                              "After=network.target\n"
                              "\n"
                              "[Service]\n"
                              "Type=simple\n"
                              "Restart=always\n"
                              "RestartSec=5\n"
                              "WorkingDirectory=" <<  cwd <<  "\n"
                              "ExecStart=" << executablePath << " "  << globalArgs.getCurrentProgramOptionsValuesAsBashLine(true) << "\n"
                              "Environment=" << envs << "\n"
                              "\n"
                              "[Install]\n"
                              "WantedBy=" << (getuid()==0?"multi-user.target":"default.target") << "\n";
                outfile.close();
                if (!outfile)
                {
                    fprintf(stderr,"# ERR: Failed to write into '%s'...\n", serviceFilePath.c_str());
                    return -8;
                }
                system( getuid()!=0 ? "/usr/bin/systemctl --user daemon-reload" : "/usr/bin/systemctl daemon-reload");
                fprintf(stderr,"# Installed as systemd service '%s'...\n", serviceName.c_str());
                fprintf(stderr,"# you can activate it now using: systemctl %senable --now %s\n", getuid()==0?"":"--user ", serviceName.c_str());
            }
            else
            {
                fprintf(stderr,"# ERR: Failed to write into '%s'...\n", serviceFilePath.c_str());
                return -8;
            }
        }
#endif
        return 0;
    }

    // Load/Prepare the configuration based in command line arguments.
    if (!appPTR->_config(argc,argv,&globalArgs))
    {
        cout << "# ERR: Failed to Load Configuration." << endl << flush;
        return -1;
    }

#ifndef _WIN32
    // UID/GID change...
    if (getgid() != globalArgs.getGid() || getuid() != globalArgs.getUid())
    {
        // Drop privileges and act like user process:
        if (getgid() != globalArgs.getGid())
        {
            if (setgid(globalArgs.getGid()))
            {
                cout << "# ERR: Failed to drop privileged to group" << globalArgs.getGid() << endl << flush;
                return -3;
            }
        }
        if (getuid() != globalArgs.getUid())
        {
            if (setuid(globalArgs.getUid()))
            {
                cout << "# ERR: Failed to drop privileged to user" << globalArgs.getUid() << endl << flush;
                return -4;
            }
        }
        // Now change EUID/EGID...
        if (setegid(globalArgs.getGid()) != 0)
        {
            cout << "# ERR: Failed to drop extended privileged to group" << globalArgs.getGid() << endl << flush;
            return -5;
        }
        if (seteuid(globalArgs.getUid()) != 0)
        {
            cout << "# ERR: Failed to drop extended privileged to user" << globalArgs.getUid() << endl << flush;
            return -6;
        }
    }
#endif

    int r = 0;

#ifndef _WIN32
    if (!globalArgs.getCommandLineOptionBooleanValue(globalArgs.getDefaultDaemonOption()))
    {
#endif
        // Allow this application to be killed and setup an exit routine.
        catch_sigterm();

        r = appPTR->_start(argc,argv,&globalArgs);
        if (!globalArgs.isInifiniteWaitAtEnd())
            return r;
        else
        {
            cout<< "# "  << "> This program is running with background threads, press CTRL-C to exit..." << endl << flush;
#ifndef WIN32
            pthread_setname_np(pthread_self(), "Main:LoopWait");
#endif
            for (;;) { sleep(3600); }
        }
#ifndef _WIN32
    }
    else
    {
        // Initialize the logging interface
        openlog( globalArgs.getDaemonName().c_str(), LOG_PID, LOG_LOCAL5);
        syslog( LOG_INFO, "Initiating as service...");

        // Daemonize:
        daemonize();

        r = appPTR->_start(argc,argv,&globalArgs);

        if (!globalArgs.isInifiniteWaitAtEnd())
        {
            // Finish up.
            if (!pidFile.empty())
            {
                remove(pidFile.c_str());
                pidFile.clear();
            }
            free_lock();
            syslog( LOG_NOTICE, "terminated (%d) by program execution", r);
            closelog();
            return r;
        }
        else
        {
            syslog( LOG_NOTICE, "This program (%d) is running with background threads, send kill signal to terminate it.", getpid());
            for (;;) { sleep(3600); }
        }
    }
#endif
}


#ifndef _WIN32
/** @brief Acquire the daemon lock, closing the descriptor if locking fails. */
static int get_lock()
{
    struct flock lplock;

    string lockFile = "/var/lock/" + globalArgs.getDaemonName() + "/state.lock";

    if ((lockfd = open(lockFile.c_str(), O_CREAT | O_RDWR, 0700)) < 0)
    {
        return 0;
    }

    ZeroBStruct(lplock);

    lplock.l_type = F_WRLCK;
    lplock.l_pid = getpid();

    // Lock this file to my PID.
    if (fcntl(lockfd, F_SETLK, &lplock) < 0)
    {
        close(lockfd);
        lockfd = -1;
        return 0;
    }

    return 1;
}

static void free_lock(void)
{
    if (lockfd >= 0)
    {
        (void) close(lockfd);
        lockfd = -1;
    }
}

/** @brief Detach and report success only after lock, streams and PID file are ready. */
static void daemonize()
{
    int startupWrite = -1;
    if (getppid() != 1)
    {
        // A pipe preserves startup confirmation even if the child exits immediately.
        int startupPipe[2];
        if (pipe(startupPipe) != 0)
        {
            _exit(EXIT_FAILURE);
        }

        fflush(stdout);
        fflush(stderr);
        pid_t pid = fork();
        if (pid < 0)
        {
            close(startupPipe[0]);
            close(startupPipe[1]);
            syslog(LOG_ERR, "unable to fork daemon, code=%d", errno);
            _exit(EXIT_FAILURE);
        }

        if (pid > 0)
        {
            close(startupPipe[1]);
            struct pollfd ready = { startupPipe[0], POLLIN, 0 };
            int status;
            do
            {
                status = poll(&ready, 1, 2000);
            }
            while (status < 0 && errno == EINTR);
            char confirmation = 0;
            bool started = status > 0 && read(startupPipe[0], &confirmation, 1) == 1 && confirmation == '1';
            close(startupPipe[0]);
            _exit(started ? EXIT_SUCCESS : EXIT_FAILURE);
        }

        close(startupPipe[0]);
        startupWrite = startupPipe[1];
        signal(SIGCHLD, SIG_DFL);
        if (setsid() < 0)
        {
            syslog(LOG_ERR, "unable to create a new session, code=%d", errno);
            _exit(EXIT_FAILURE);
        }
    }

    // disable some signals:
    signal(SIGTSTP, SIG_IGN); // TTY signals
    signal(SIGTTOU, SIG_IGN);
    signal(SIGTTIN, SIG_IGN);
    signal(SIGHUP, SIG_IGN);  // Ignore soft termination
    signal(SIGTERM, SIG_DFL); // die on hard terminate signal

    umask(0); // Change the mask

    // Create the lock file as the current proccess, and if it does not work get out of here.
    if (get_lock() == 0)
    {
        cerr << "ERR: " << globalArgs.getDaemonName() << " unable to create lock file..." << endl << flush;
        fflush(stdout);
        syslog( LOG_ERR, "unable to create lock file.");
        _exit(EXIT_FAILURE);
    }

    // Redirect standard files to /dev/null and log files.
    string logFile_out = "/var/log/" + globalArgs.getDaemonName() + "/stdout.log";
    string logFile_err = "/var/log/" + globalArgs.getDaemonName() + "/stderr.log";
    if (!freopen("/dev/null", "r", stdin) ||
        !freopen(logFile_out.c_str(), "w", stdout) ||
        !freopen(logFile_err.c_str(), "w", stderr))
    {
        syslog(LOG_ERR, "unable to redirect daemon streams");
        _exit(EXIT_FAILURE);
    }
    pidCheck();
    catch_sigterm();
    if (startupWrite >= 0)
    {
        // Report readiness only after every daemon startup step has succeeded.
        const char confirmation = '1';
        ssize_t written;
        do
        {
            written = write(startupWrite, &confirmation, 1);
        }
        while (written < 0 && errno == EINTR);
        close(startupWrite);
        if (written != 1)
        {
            remove(pidFile.c_str());
            _exit(EXIT_FAILURE);
        }
    }
}

/** @brief Write the daemon PID or fail startup when it cannot be recorded. */
void pidCheck()
{
    pidFile = "/var/run/" + globalArgs.getDaemonName() + "/pid";

    if (!access(pidFile.c_str(), F_OK)) remove(pidFile.c_str());

    ofstream runFile;
    runFile.open(pidFile.c_str());
    runFile << to_string(getpid());
    runFile.close();
    if (!runFile)
    {
        syslog(LOG_ERR, "unable to write daemon PID file");
        _exit(EXIT_FAILURE);
    }
}

void exitRoutine(int , siginfo_t *, void *)
{
    fprintf(stderr, "Receiving termination signal for (%s) - pid %d.\n", globalArgs.getDaemonName().c_str(), getpid());
    if (appPTR)
        appPTR->_shutdown();
    fprintf(stderr, "Finalizing (%s) - pid %d.\n", globalArgs.getDaemonName().c_str(), getpid());
    fflush(stderr);
    fflush(stdout);

    if (!pidFile.empty())
        remove(pidFile.c_str());
    free_lock();

    _exit(0);
}
#endif


#ifdef _WIN32

BOOL WINAPI CtrlHandler(DWORD fdwCtrlType)
{
    switch (fdwCtrlType)
    {
    case CTRL_C_EVENT:
    case CTRL_BREAK_EVENT:
    case CTRL_CLOSE_EVENT:
    case CTRL_LOGOFF_EVENT:
    case CTRL_SHUTDOWN_EVENT:
    default:
        // All termination events:

        fprintf(stderr, "Receiving termination signal for (%s) - pid %d, event %ld.\n",
                globalArgs.getDaemonName().c_str(), getpid(), fdwCtrlType);
        if (appPTR)
            appPTR->_shutdown();
        fprintf(stderr, "Finalizing (%s) - pid %d.\n", globalArgs.getDaemonName().c_str(), getpid());
        fflush(stdout);
        fflush(stderr);

        return FALSE;
    }
}

//void exitHandler(int s)
//{
//    switch (s) {
//    case SIGTERM:
//    case SIGABRT:
//    case SIGINT:
//        fprintf(stderr, "Receiving termination signal for (%s) - pid %d.\n", globalArgs.getDaemonName().c_str(), getpid());
//        _shutdown();
//        fprintf(stderr, "Finalizing (%s) - pid %d.\n", globalArgs.getDaemonName().c_str(), getpid());
//        break;
//    }
//}
#endif

void catch_sigterm()
{
#ifdef _WIN32
    SetConsoleCtrlHandler( CtrlHandler, TRUE );
    //    signal(SIGINT, exitHandler);
    //    signal(SIGTERM, exitHandler);
    //    signal(SIGABRT, exitHandler);
#else
    static struct sigaction _sigact;

    ZeroBStruct(_sigact);

    _sigact.sa_sigaction = exitRoutine;
    _sigact.sa_flags = SA_SIGINFO;

    sigaction(SIGTERM, &_sigact, nullptr);
    sigaction(SIGKILL, &_sigact, nullptr);
    sigaction(SIGINT, &_sigact, nullptr);
    sigaction(SIGHUP, &_sigact, nullptr);
#endif
}


