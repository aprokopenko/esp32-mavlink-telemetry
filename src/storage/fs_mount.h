#pragma once
// Two LittleFS partitions: "logs" (log files) and "www" (web files from data/, uploadfs).

#include <LittleFS.h>

extern fs::LittleFSFS logFS;
extern fs::LittleFSFS wwwFS;

// Mounts both partitions. "logs" is formatted when it cannot be mounted (first start).
// "www" is never formatted: an empty www means "run uploadfs".
bool fsMountAll();

// Prints the size and the used space of both partitions to Serial.
void fsPrintInfo();
