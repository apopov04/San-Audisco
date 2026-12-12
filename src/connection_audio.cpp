#include "bridge/connection_audio.hpp"
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace bridge {
std::vector<float> connection_sound(ConnectionCue cue){
 constexpr double rate=48000,pi=3.14159265358979323846;
 std::vector<float> result(1200*2,0.f);result.reserve(18720*2);
 const double frequencies[]={440,cue==ConnectionCue::Disconnected?220.:660.};
 const double durations[]={.095,.135};
 for(unsigned beep=0;beep<2;++beep){
  const auto frames=static_cast<std::size_t>(std::lround(rate*durations[beep]));
  for(std::size_t n=0;n<frames;++n){
   double t=n/rate;
   auto edge=std::clamp(std::min({1.,t/.009,(durations[beep]-t)/.025}),0.,1.);
   auto envelope=std::pow(std::sin(pi*.5*edge),2);
   auto phase=2*pi*frequencies[beep]*t;
   float value=static_cast<float>(.14*envelope*(std::sin(phase)+.08*std::sin(2*phase))/1.08);
   result.push_back(value);result.push_back(value);
  }
  if(!beep)result.resize(result.size()+2640*2,0.f);
 }
 result.resize(result.size()+3840*2,0.f);return result;
}
void ConnectionAudio::play(ConnectionCue cue,const std::string& physicalOutput){
 stop();if(physicalOutput.empty())throw std::runtime_error("Connection sound has no physical Output");
 pcm_=connection_sound(cue);position_=0;complete_=false;
 try{
  output_.open(physicalOutput,false,[this](float* data,std::size_t frames){
   auto samples=frames*2,n=std::min(samples,pcm_.size()-position_);
   std::copy_n(pcm_.data()+position_,n,data);std::fill(data+n,data+samples,0.f);
   position_+=n;if(position_==pcm_.size())complete_.store(true,std::memory_order_release);
  });
  output_.start();active_=true;deadline_=std::chrono::steady_clock::now()+std::chrono::seconds(2);
 }catch(...){stop();throw;}
}
void ConnectionAudio::poll() noexcept {
 if(active_&&(complete_.load(std::memory_order_acquire)||!output_.running()||std::chrono::steady_clock::now()>=deadline_))stop();
}
void ConnectionAudio::stop() noexcept {
 if(!active_&&pcm_.empty())return;
 output_.close();active_=false;pcm_.clear();position_=0;
}
}
