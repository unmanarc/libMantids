#include <mdz_prg_service/application.h>

#include <cstdlib>
#include <fstream>
#include <stdexcept>

using namespace Mantids::Application;

/** @brief Keep service installation tests from invoking the host's service manager. */
extern "C" int system(const char *)
{
    return 0;
}

/** @brief Read the global arguments from a second translation unit. */
Arguments::GlobalArguments *serviceArguments();

/** @brief Exercise application callbacks in foreground and daemon processes. */
class ServiceFixture : public Application
{
public:
    /** @brief Mark completed shutdown so the harness can verify signal handling. */
    void _shutdown()
    {
        std::ofstream(directory+"/shutdown") << "shutdown";
    }

    /** @brief Register options and route all daemon files to the temporary test directory. */
    void _initvars(int, char *[], Arguments::GlobalArguments *arguments)
    {
        if (arguments != &globalArgs || arguments != serviceArguments())
        {
            throw std::runtime_error("global arguments differ between translation units");
        }
        const char *path = std::getenv("MANTIDS_TEST_DIR");
        if (!path)
        {
            throw std::runtime_error("missing test directory");
        }
        directory = path;
        // Resolve /var/{log,run,lock}/ prefixes back to this existing /tmp directory.
        arguments->setDaemonName("../../.."+directory);
        arguments->addCommandLineOption("Test",0,"wait","Wait for termination","0",Mantids::Memory::Abstract::Var::TYPE_BOOL);
        arguments->addCommandLineOption("Test",0,"config-fail","Fail configuration","0",Mantids::Memory::Abstract::Var::TYPE_BOOL);
    }

    /** @brief Select normal completion or background waiting. */
    bool _config(int, char *[], Arguments::GlobalArguments *arguments)
    {
        arguments->setInifiniteWaitAtEnd(arguments->getCommandLineOptionBooleanValue("wait"));
        return !arguments->getCommandLineOptionBooleanValue("config-fail");
    }

    /** @brief Mark successful startup and return a recognizable application status. */
    int _start(int, char *[], Arguments::GlobalArguments *)
    {
        std::ofstream(directory+"/started") << "started";
        return 7;
    }

private:
    std::string directory;
};

/** @brief Run the fixture or validate the application entry point's input guards. */
int main(int argc, char *argv[])
{
    ServiceFixture application;
    if (argc>1 && std::string(argv[1])=="invalid-input")
    {
        return StartApplication(0,nullptr,&application)==EXIT_FAILURE &&
               StartApplication(argc,argv,nullptr)==EXIT_FAILURE ? 0 : 1;
    }
    return StartApplication(argc,argv,&application);
}
