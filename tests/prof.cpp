#include "../src/voice_engine.h"
#include <chrono>
#include <cstdio>
using namespace kara;
double run(std::function<void(Params&)> cfg){ Params p; cfg(p); VoiceEngine e; e.prepare(48000,p);
 std::vector<float> in(48000*4), out(2*128); for(size_t i=0;i<in.size();++i) in[i]=0.2f*std::sin(i*0.03f)+0.05f*std::sin(i*0.11f);
 auto t0=std::chrono::steady_clock::now(); for(size_t o=0;o+128<=in.size();o+=128) e.process(in.data()+o,out.data(),128,p);
 return std::chrono::duration<double>(std::chrono::steady_clock::now()-t0).count()/4*100; }
int main(){
 printf("기본값 %.2f%%\n", run([](Params&){}));
 printf("리버브 끔 %.2f%%\n", run([](Params&p){p.reverbOn=false; p.reverbType=RV_CLASSIC;}));
 printf("대성당 %.2f%%\n", run([](Params&p){p.reverbType=RV_CATHEDRAL;}));
 printf("+키 변경 %.2f%%\n", run([](Params&p){p.keyShift=3;}));
 printf("+화음2 %.2f%%\n", run([](Params&p){p.harmOn=true;p.harm2On=true;}));
 printf("+코러스 %.2f%%\n", run([](Params&p){p.modMode=2;}));
 printf("+하울링 %.2f%%\n", run([](Params&p){p.howlOn=true;}));
 printf("컴프/디에서/EQ 끔 %.2f%%\n", run([](Params&p){p.compOn=false;p.deessOn=false;p.eqOn=false;}));
}
