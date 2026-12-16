#pragma once
// ESP-IDF log output (ESP_LOGx from the IDF drivers: WiFi, httpd, ...) to Serial = native USB.
// By default it goes to the UART0 console. In the SITL env UART0 is the FC link, and the log text
// would go into the MAVLink stream of SITL.
// Arduino log_x() goes to Serial already (Serial.setDebugOutput(true) in setup).

// Call after Serial.begin().
void logOutputToSerial();
