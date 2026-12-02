#include "../menu-idle.h"

#include <assert.h>
#include <stdio.h>
#include <math.h>

int main(void)
{
    enum { HZ = 60000, POLL = HZ / 60 };
    Iz2MenuIdle idle = {0};
    for (uint64_t tick = 0; tick < HZ * IZ2_MENU_IDLE_SECONDS; tick += POLL)
        assert(iz2_menu_draw(&idle, tick, HZ, true, false, false));

    unsigned draws = 0;
    const uint64_t quiet_at = HZ * IZ2_MENU_IDLE_SECONDS;
    for (uint64_t tick = quiet_at; tick < quiet_at + 10 * HZ; tick += POLL)
        draws += iz2_menu_draw(&idle, tick, HZ, true, false, false);
    assert(draws == 10 * IZ2_MENU_IDLE_HZ);
    assert(HZ / IZ2_MENU_IDLE_HZ + POLL < HZ / 2);

    const uint64_t changed_at = quiet_at + 10 * HZ - POLL;
    assert(iz2_menu_draw(&idle, changed_at, HZ, true, false, true));
    assert(!iz2_menu_draw(&idle, changed_at + POLL, HZ, true, false, false));

    int32_t axes[4] = {0, -700, 0, 500};
    assert(!iz2_menu_input_active(0, 0, axes));
    const uint64_t wake_at = idle.last_draw + POLL;
    assert(!iz2_menu_draw(&idle, wake_at, HZ, true, false, false));
    assert(iz2_menu_draw(&idle, wake_at, HZ, true, iz2_menu_input_active(1, 0, axes), false));
    assert(iz2_menu_draw(&idle, wake_at + POLL, HZ, true, false, false));

    assert(iz2_menu_input_active(0, 1, axes));
    axes[2] = 32767;
    assert(!iz2_menu_input_active(0, 0, axes));
    axes[1] = -9500;
    assert(!iz2_menu_input_active(0, 0, axes));
    axes[0] = 8000;
    axes[1] = -8000;
    assert(iz2_menu_input_active(0, 0, axes));
    assert(iz2_menu_draw(&idle, wake_at + 2 * HZ, HZ, false, false, false));
    assert(iz2_menu_draw(&idle, wake_at + 3 * HZ, HZ, true, false, false));
    assert(iz2_menu_draw(&idle, 1, HZ, true, false, false));
    const uint32_t styles[] = {1, 4, 8, 16};
    assert(iz2_menu_player_sources(7,0,styles)==0);
    assert(iz2_menu_player_sources(0,1,styles)==UINT64_C(2));
    assert(iz2_menu_player_sources(7,16,styles)==(UINT64_C(1)<<32));
    assert(iz2_menu_player_sources(2,4|8,styles)==(UINT64_C(6)<<9));
    assert(iz2_menu_player_sources(4,1u<<29,styles)==(UINT64_C(15)<<17));
    /* Poll jitter must not progressively reduce a 30 Hz target to 20 Hz. */
    idle=(Iz2MenuIdle){0};
    iz2_menu_draw(&idle,0,HZ,true,false,false);
    draws=0;
    for(uint64_t tick=quiet_at;tick<quiet_at+10*HZ;tick+=POLL+17)
        draws+=iz2_menu_draw(&idle,tick,HZ,true,false,false);
    assert(draws>=299&&draws<=301);
    assert(iz2_menu_draw(&idle,quiet_at+30*HZ,HZ,true,false,false));
    assert(!iz2_menu_draw(&idle,quiet_at+30*HZ+POLL,HZ,true,false,false));

    assert(iz2_menu_wave_seconds(0,0,0)==0);
    assert(iz2_menu_wave_seconds(4,5,HZ)==0);
    const uint64_t origin=123456;
    for(unsigned rate=30;rate<=60;rate+=30){
        for(unsigned second=1;second<=10;second++){
            uint64_t tick=origin+(uint64_t)second*rate*(HZ/rate);
            assert(fabsf(iz2_menu_wave_seconds(tick,origin,HZ)-second)<.0001f);
        }
    }
    const uint64_t period=(uint64_t)(HZ*628.3185307179586);
    float end=iz2_menu_wave_seconds(origin+period-1,origin,HZ);
    float start=iz2_menu_wave_seconds(origin+period+1,origin,HZ);
    assert(fabsf(sinf(end*.65f)-sinf(start*.65f))<.0001f);
    assert(fabsf(sinf(end*.76f)-sinf(start*.76f))<.0001f);

    Iz2CardPulse pulse = {0};
    assert(iz2_menu_card_age(&pulse, origin, HZ, 1) == 0.0f);
    assert(fabsf(iz2_menu_card_age(&pulse, origin + 31 * HZ / 100, HZ, 1) - .31f) < .0001f);
    assert(iz2_menu_card_age(&pulse, origin + HZ, HZ, 1) == .62f);
    assert(fabsf(iz2_menu_card_age(&pulse, origin + 335 * HZ / 200, HZ, 1) - .31f) < .0001f);
    assert(iz2_menu_card_age(&pulse, origin + 2 * HZ, HZ, 1) == 0.0f);
    assert(iz2_menu_card_age(&pulse, origin + 30 * HZ, HZ, 1) == 0.0f);
    const uint64_t next_card = origin + 31 * HZ;
    assert(iz2_menu_card_age(&pulse, next_card, HZ, 2) == 0.0f);
    assert(iz2_menu_card_age(&pulse, next_card + HZ, HZ, 2) == .62f);
    assert(iz2_menu_card_age(&pulse, next_card - 1, HZ, 2) == 0.0f);
    assert(iz2_menu_card_age(&pulse, next_card + HZ, HZ, 2) == 0.0f);
    assert(iz2_menu_card_age(&pulse, next_card, HZ, 1) == 0.0f);
    assert(iz2_menu_card_age(&pulse, next_card + HZ, HZ, 1) == .62f);
    puts("PASS: one card pulse, stable idle, selection changes, and clock reset");
    puts("PASS: 30 Hz idle with poll jitter, immediate input redraw, controller fallback, elapsed-time wave at 30/60 Hz and seamless wrap");
}
