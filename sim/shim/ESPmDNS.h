#pragma once
struct SimMDNS { bool begin(const char*) { return true; } void addService(const char*, const char*, int) {} };
extern SimMDNS MDNS;
