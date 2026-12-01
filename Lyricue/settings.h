// Persistent user settings (NVS): Wi-Fi networks, Spotify app, setup passwords.
// secrets.h values are only *defaults*, copied in when they change (new flash).
#pragma once
#include <Arduino.h>
#include <vector>

namespace settings {

struct WifiNet {
  String ssid;
  String pass;
};
static const int MAX_WIFI = 4;

void begin();                          // load + seed secrets.h defaults if they changed

std::vector<WifiNet> wifi();
bool   addWifi(const String& ssid, const String& pass);   // replaces same SSID; newest first
bool   removeWifi(const String& ssid);

String clientId();
String clientSecret();
bool   hasSpotifyApp();
void   setSpotifyApp(const String& id, const String& secret);  // empty secret = keep current

String apPassword();                   // WPA2 password for the setup access point
String adminPassword();                // optional password for the setup page ("" = none)
void   setAdminPassword(const String& pw);

uint32_t version();                    // bumps whenever Wi-Fi settings change

// Erase every stored credential: Wi-Fi, Spotify app, Spotify sign-in,
// admin password. secrets.h defaults are NOT re-applied afterwards.
void factoryReset();

}  // namespace settings
