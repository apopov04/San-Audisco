#undef NDEBUG
#include "bridge/connection_audio.hpp"
#include <algorithm>
#include <cassert>
#include <cmath>
#include <iostream>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <thread>

namespace {
double amplitude(const std::vector<float>&pcm,double hz,std::size_t begin,std::size_t end){
 double re=0,im=0;for(auto i=begin;i<end;++i){auto phase=6.283185307179586*hz*i/48000.;re+=pcm[i*2]*std::cos(phase);im+=pcm[i*2]*std::sin(phase);}
 return 2*std::hypot(re,im)/(end-begin);
}
}
int main(){
 using namespace bridge;using namespace std::chrono;
 for(auto cue:{ConnectionCue::Disconnected,ConnectionCue::Connected}){
  auto pcm=connection_sound(cue);assert(pcm.size()==18720*2);
  for(std::size_t i=0;i<pcm.size();i+=2){assert(std::isfinite(pcm[i])&&std::abs(pcm[i])<=.14f);assert(pcm[i]==pcm[i+1]);}
  for(std::size_t i=0;i<1200*2;++i)assert(pcm[i]==0);
  for(std::size_t i=5760*2;i<8400*2;++i)assert(pcm[i]==0);
  for(std::size_t i=14880*2;i<pcm.size();++i)assert(pcm[i]==0);
  assert(amplitude(pcm,440,2000,4500)>.11);
  auto second=cue==ConnectionCue::Disconnected?220.:660.;
  assert(amplitude(pcm,second,9000,13000)>.11);
  assert(amplitude(pcm,cue==ConnectionCue::Disconnected?660.:220.,9000,13000)<.005);
 }
 ConnectionFeedback feedback;auto t=steady_clock::time_point{};
 auto step=[&](bool active,bool hub,bool ready,int ms){return feedback.update(active,hub,ready,t+milliseconds(ms));};
 assert(!step(true,true,false,0));assert(!step(true,true,true,10));
 assert(!step(true,true,true,259));assert(step(true,true,true,260)==ConnectionCue::Connected);
 assert(!step(true,true,true,500));assert(step(true,true,false,600)==ConnectionCue::Disconnected);
 assert(!step(true,true,false,900));assert(!step(true,true,true,1000));
 assert(!step(true,true,false,1100));assert(!step(true,true,true,1200));
 assert(step(true,true,true,1450)==ConnectionCue::Connected);
 assert(!step(false,true,false,1500)); // Explicit Stop is silent.
 assert(!step(true,false,true,2000));assert(!step(true,false,true,3000));
 assert(!step(true,true,true,4000));assert(step(true,true,true,4250)==ConnectionCue::Connected);
 assert(!step(true,false,false,4300)); // Handing output to the other device is silent.
 // Exercise the real notification player with synthetic hardware and inspect
 // its output. The only stream it opens is the explicitly selected headphones.
 auto log=std::filesystem::temp_directory_path()/("san-cues-"+std::to_string(steady_clock::now().time_since_epoch().count())+".jsonl");
#ifdef _WIN32
 _putenv_s("BRIDGE_FAKE_LOG",log.string().c_str());_putenv_s("BRIDGE_FAKE_METRICS","1");
#else
 setenv("BRIDGE_FAKE_LOG",log.string().c_str(),1);setenv("BRIDGE_FAKE_METRICS","1",1);
#endif
 {
  ConnectionAudio audio;
  for(auto cue:{ConnectionCue::Disconnected,ConnectionCue::Connected}){
   audio.play(cue,"win-headphones");auto until=steady_clock::now()+milliseconds(450);
   while(steady_clock::now()<until){audio.poll();std::this_thread::sleep_for(milliseconds(5));}
  }
  audio.play(ConnectionCue::Connected,"win-headphones");audio.stop();audio.poll();
 }
 std::ifstream input(log);std::string line;unsigned rows=0;
 while(std::getline(input,line)){
  assert(line.find("\"sink\":\"win-headphones\"")!=std::string::npos);
  auto at=line.find("\"rms\":");assert(at!=std::string::npos);
  if(std::stod(line.substr(at+6))>.02)++rows;
 }
 input.close();std::filesystem::remove(log);assert(rows>=4);
 std::cout<<"PASS actual cue PCM renders only to selected headphones and closes cleanly\n";
 std::cout<<"PASS two-beep pitch/envelopes, stable recovery, single disconnect, silent Stop and Satellite\n";
}
