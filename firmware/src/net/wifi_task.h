// Home WiFi, setup WiFi, time sync, network name and the BOOT button.
#pragma once
#include <stddef.h>

namespace wifi {

constexpr const char* HOST_NAME = "retro-display";

void startTask();

struct Network {
    char name[33];
    int dbm;
    bool open;
};
constexpr size_t MAX_NETWORKS = 20;

void requestScan();
// Copies the result of the last scan, strongest first. Returns how many there are.
size_t networks(Network (&out)[MAX_NETWORKS], bool& scanning);

}  // namespace wifi
