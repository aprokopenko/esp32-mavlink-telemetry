#pragma once
// The one include for MAVLink in this project: the ardupilotmega dialect.
// Include this file, not the MAVLink headers directly.

// The generated MAVLink headers take addresses of packed struct members.
// It is safe on ESP32 and x86, but GCC warns about it. Hide only this warning, only for these headers.
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Waddress-of-packed-member"
#include <MAVLink_ardupilotmega.h>
#pragma GCC diagnostic pop
