#include <assert.h>
#include "../src/menu-route.h"

int main(void) {
    assert(iz_menu_route(true,true,true,true,0)==IZ_ROUTE_LAUNCHER);
    assert(iz_menu_route(true,false,true,true,0)==IZ_ROUTE_UPSTREAM);
    assert(iz_menu_route(true,true,false,true,0)==IZ_ROUTE_UPSTREAM);
    assert(iz_menu_route(true,false,false,false,0)==IZ_ROUTE_ERROR);
    assert(iz_menu_route(false,true,true,true,0)==IZ_ROUTE_ERROR);
    /* A failed original menu must not create an automatic retry loop. */
    assert(iz_menu_route(true,true,true,true,0xdead)==IZ_ROUTE_ERROR);
    assert(iz_menu_route(true,false,false,true,0xdead)==IZ_ROUTE_ERROR);
    assert(iz_menu_route(true,true,true,false,0)==IZ_ROUTE_LAUNCHER);
    assert(iz_menu_mode(NULL,0,true)==IZ_MODE_DUAL);
    assert(iz_menu_mode("iz2s\n",5,false)==IZ_MODE_IZ2S);
    assert(iz_menu_mode("dual\n",5,false)==IZ_MODE_DUAL);
    assert(iz_menu_mode("dual\ntrailing",13,false)==IZ_MODE_INVALID);
    assert(iz_menu_mode("future-mode",11,false)==IZ_MODE_INVALID);
    assert(iz_menu_mode("",0,false)==IZ_MODE_INVALID);
    assert(iz_menu_start(IZ_MODE_IZ2S,true,true,true,true,0)==IZ_ROUTE_LAUNCHER);
    assert(iz_menu_start(IZ_MODE_DUAL,true,true,true,true,0)==IZ_ROUTE_CHOOSE);
    assert(iz_menu_start(IZ_MODE_DUAL,true,false,false,true,0)==IZ_ROUTE_CHOOSE);
    assert(iz_menu_start(IZ_MODE_DUAL,true,true,true,false,0)==IZ_ROUTE_CHOOSE);
    assert(iz_menu_start(IZ_MODE_INVALID,true,true,true,true,0)==IZ_ROUTE_CHOOSE);
    assert(iz_menu_start(IZ_MODE_DUAL,true,true,true,true,1)==IZ_ROUTE_ERROR);
    assert(iz_menu_start(IZ_MODE_DUAL,false,true,true,true,0)==IZ_ROUTE_ERROR);
    assert(iz_menu_start(IZ_MODE_DUAL,true,false,false,false,0)==IZ_ROUTE_ERROR);
    assert(iz_menu_mode("kaihen\n",7,false)==IZ_MODE_KAIHEN);
    assert(iz_menu_start(IZ_MODE_KAIHEN,true,true,true,true,0)==IZ_ROUTE_UPSTREAM);
    assert(iz_menu_start(IZ_MODE_KAIHEN,true,true,true,false,0)==IZ_ROUTE_LAUNCHER);
    assert(iz_menu_start(IZ_MODE_KAIHEN,true,true,true,true,1)==IZ_ROUTE_ERROR);
    return 0;
}
