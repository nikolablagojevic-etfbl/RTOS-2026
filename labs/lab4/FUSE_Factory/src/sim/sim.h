#ifndef SIM_H
#define SIM_H

#include "model/plant.h"

int sim_start(Plant *plant);
void sim_stop(Plant *plant);

void sim_step(Controller *c);

#endif
