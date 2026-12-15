#pragma once

#include "app.h"

#define SERVER_BASE_PORT 10000
#define PORT_TRIES 1000

int startServer(int *fd, int *port);
void flushServer(App *app);
