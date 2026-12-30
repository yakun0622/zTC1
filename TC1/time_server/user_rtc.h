
#ifndef __USER_RTC_H_
#define __USER_RTC_H_


#include <time.h>
#include "mico.h"
#include "micokit_ext.h"


extern OSStatus UserRtcInit(void);
extern time_t UserGetUtcTime(void);


#endif
