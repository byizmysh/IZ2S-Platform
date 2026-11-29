#pragma once
#include <stdbool.h>
#include <kaihen/protocol.h>
typedef struct { int handle; } Service;
#define R_FAILED(r) ((r) != 0)
#define R_SUCCEEDED(r) ((r) == 0)
Result kaihenGetRoSession(Service *);
Result kaihenOpenHomebrewSession(Service *, Service *);
Result henGetStatus(Service *, HenStatus *);
Result henGetLayeredFsStatus(Service *, HenLayeredFsStatus *);
Result henGetApplicationLaunchStatus(Service *, HenApplicationLaunchStatus *);
void serviceClose(Service *);
