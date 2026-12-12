#pragma once
#include "bridge/audio.hpp"
#include <atomic>
#include <chrono>
#include <optional>
#include <string>
#include <vector>

namespace bridge {
enum class ConnectionCue { Disconnected, Connected };
// Matches the approved previews: 440 -> 220 Hz down, 440 -> 660 Hz up.
// Stereo 48 kHz, with short attack/release envelopes to avoid clicks.
std::vector<float> connection_sound(ConnectionCue);

// Observes audio readiness, not just room pairing. Intentional Stop, Quit and
// handover reset the observer without sounding a disconnect. Only the Output
// Hub arms it; repeated offline polls produce one cue, not repeated beeps.
class ConnectionFeedback {
 using Clock=std::chrono::steady_clock;
 bool online_=false;
 std::optional<Clock::time_point> ready_since_;
public:
 void reset() noexcept {online_=false;ready_since_.reset();}
 std::optional<ConnectionCue> update(bool active,bool outputHub,bool ready,Clock::time_point now) noexcept {
  if(!active||!outputHub){reset();return {};}
  if(!ready){ready_since_.reset();if(online_){online_=false;return ConnectionCue::Disconnected;}return {};}
  if(online_)return {};
  if(!ready_since_)ready_since_=now;
  if(now-*ready_since_<std::chrono::milliseconds(250))return {};
  online_=true;return ConnectionCue::Connected;
 }
};

// A short, separate render stream addressed to the physical output by ID.
// It survives the media engine stopping and never feeds a virtual cable.
// All methods run on the agent thread; only the PCM callback touches position_.
class ConnectionAudio {
 std::vector<float> pcm_;
 std::size_t position_=0;
 std::atomic<bool> complete_{false};
 AudioStream output_;
 std::chrono::steady_clock::time_point deadline_{};
 bool active_=false;
public:
 ~ConnectionAudio(){stop();}
 void play(ConnectionCue,const std::string& physicalOutput);
 void poll() noexcept;
 void stop() noexcept;
};
}
