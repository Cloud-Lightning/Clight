#include "AppMain.hpp"
#include "ClightAppEntry.h"

void AppMain()
{
}

extern "C" void ClightAppMain(void)
{
    AppMain();
}
