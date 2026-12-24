// SPDX-License-Identifier: AGPL-3.0-or-later
#include "race_action_latch.hpp"
#include <cstdio>
#include <stdexcept>
using rq::RaceActionLatch;
static void require(bool value){if(!value)throw std::runtime_error("Race action edge delivery failed");}
int main(){
    RaceActionLatch input;
    input.sample(true,true);require(!input.take()); // Held through focus gain.
    input.sample(false,true);input.sample(true,true);
    for(int step=0;step<6;++step)require(input.take()==(step==0));
    input.sample(true,true);require(!input.take());
    input.sample(false,true);input.sample(true,true);
    input.sample(true,true);input.sample(false,true);require(input.take()); // No physics step yet.
    require(!input.take());
    input.sample(true,true);input.sample(true,false);require(!input.take());
    input.sample(true,true);require(!input.take()); // Held through pause.
    input.sample(false,true);input.sample(true,true);require(input.take());
    input.suppress();input.sample(true,true);require(!input.take());
    input.sample(false,true);input.sample(true,true);require(input.take());
    std::puts("PASS once-per-press fixed-step delivery, pending edge retention, pause/focus/recovery suppression");
}
