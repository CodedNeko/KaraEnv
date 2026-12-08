#include "../src/voice_engine.h"
#include <chrono>
#include <cstdio>
#include <random>
using namespace kara;
double run(std::function<void(Params&)> cfg, bool noisy){ Params p; cfg(p); VoiceEngine e; e.prepare(48000,p);
 std::mt19937 rng(2); std::uniform_real_distribution<float> u(-1, 1);
 std::vector<float> in(48000*4), out(2*128); for(size_t i=0;i<in.size();++i) in[i]=0.2f*std::sin(i*0.03f)+(noisy?u(rng)*0.05f:0);
 auto t0=std::chrono::steady_clock::now(); for(size_t o=0;o+128<=in.size();o+=128) e.process(in.data()+o,out.data(),128,p);
 return std::chrono::duration<double>(std::chrono::steady_clock::now()-t0).count()/4*100; }
int main(){
 auto worst=[](Params&p){p.echoFeedback = 0.92f; p.echoMix = 1; p.reverbMix = 1; p.reverbDecay = 3; p.reverbType = RV_CATHEDRAL;
        p.inputGainDb = 18; p.harmOn = true; p.harm2On = true; p.autotuneOn = true; p.keyShift = 4; p.modMode = MOD_CHORUS; p.modMix = 1; p.howlOn = true;};
 printf("worst clean %.2f%%\n", run(worst,false));
 printf("worst noisy %.2f%%\n", run(worst,true));
 printf("worst noisy no-howl %.2f%%\n", run([&](Params&p){worst(p); p.howlOn=false;},true));
 printf("default noisy %.2f%%\n", run([](Params&p){},true));
 printf("default noisy gain18 %.2f%%\n", run([](Params&p){p.inputGainDb=18;},true));
}
