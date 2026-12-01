#pragma once
#include <Arduino.h>
#include "state.h"

namespace spotify {

void   begin();                       // load refresh token from NVS
bool   hasRefreshToken();
void   clearTokens();
String authorizeUrl(const String& state);

// Exchange an authorization code for tokens (stores refresh token in NVS).
bool exchangeCode(const String& code, String& err);

// Refresh the access token if missing/expiring. Returns false on failure;
// sets `revoked` if the refresh token is no longer valid (user must re-login).
bool ensureAccessToken(String& err, bool& revoked);

enum class PollResult { Playing, NothingPlaying, NotATrack, AuthExpired, RateLimited, Error };

struct Playback {
  TrackInfo track;
  bool      isPlaying = false;
  uint32_t  progressMs = 0;
  uint32_t  readAt = 0;          // millis() when response arrived
  uint32_t  retryAfterMs = 0;    // for RateLimited
};

PollResult poll(Playback& out, String& err);

}  // namespace spotify
