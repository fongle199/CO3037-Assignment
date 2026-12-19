#ifndef NETWORK_MANAGER_H
#define NETWORK_MANAGER_H

#include <Arduino.h>

void initNetworkManager();
void Task_NetworkAndGateway(void *pvParameters);
void getLocalIPString(char *buf, size_t len);
bool isStaConnected();

#endif // NETWORK_MANAGER_H
