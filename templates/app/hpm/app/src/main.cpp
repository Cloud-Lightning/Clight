extern "C" {
#include "board.h"
}

#include "AppMain.hpp"

int main(void)
{
    board_init();
    AppMain();

    while (true) {
        board_delay_ms(1000U);
    }
}
