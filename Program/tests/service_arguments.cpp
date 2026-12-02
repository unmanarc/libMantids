#include <mdz_prg_service/application.h>

/** @brief Expose the global arguments from a second translation unit. */
Mantids::Application::Arguments::GlobalArguments *serviceArguments()
{
    return &globalArgs;
}
