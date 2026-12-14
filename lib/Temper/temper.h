#ifndef _TEMPER_H_
#define _TEMPER_H_

#include "math.h"

extern float currentTempC;
extern int64_t lastTempReadUs;

void taskReadTemperature(void *param);

#endif