#include "gravity_engine.h"
#include "dsp.h"
#include <complex>
#include <cmath>
#include <cstdio>
using namespace gravity; 
static double bandDb(const AudioBuf&b,double f0,double f1){ size_t N=1;while(N<b.size())N<<=1; N<<=1; std::vector<dsp::cpx>x(N,dsp::cpx(0,0)); for(size_t i=0;i<b.size();++i)x[i]=dsp::cpx(b.l[i],0); dsp::FFT fft((int)N); fft.forward(x.data()); double e=0; for(size_t k=1;k<N/2;++k){double f=k*(double)b.sr/N; if(f>=f0&&f<f1)e+=std::norm(x[k]);} return 10*log10(e+1e-20);}
static AudioBuf kick(float sign){ AudioBuf b; b.sr=44100; b.resize(13230); for(size_t i=0;i<b.size();++i){float t=i/44100.f; float v=sign*0.8f*std::sin(2*3.14159265f*(55+90*std::exp(-t*40))*t)*std::exp(-t*12); b.l[i]=b.r[i]=v;} return b;}
int main(){ int bad=0; // pruebas objetivas de Sub Layer, 40 Hz y clipper
 for(float sg: {1.f,-1.f}){ AudioBuf k=kick(sg); LowEndParams p; p.subMix=0.5f; p.subFreq=48; p.subDecayMs=400; AudioBuf o=k; applyLowEnd(o,p);
  double b0=bandDb(k,35,70), b1=bandDb(o,35,70); printf("sub pol %+.0f: 35-70 Hz %.1f -> %.1f dB, len %zu->%zu, peak %.2f->%.2f\n",sg,b0,b1,k.size(),o.size(),0.8,*std::max_element(o.l.begin(),o.l.end())); if(b1<b0-3) {puts("  FALLA: el sub no suma"); bad++;} }
 { AudioBuf t; t.sr=44100; t.resize(44100); for(size_t i=0;i<t.size();++i) t.l[i]=t.r[i]=0.2f*std::sin(2*3.14159265f*40*i/44100.f); LowEndParams p; p.boostOn=true; p.boostGainDb=6; p.boostQ=1.2f; AudioBuf o=t; applyLowEnd(o,p);
  double g=bandDb(o,38,42)-bandDb(t,38,42); printf("boost 40 Hz +6 dB pedido: %.2f dB medido\n",g); if(std::fabs(g-6)>0.7){puts("  FALLA"); bad++;} }
 { AudioBuf t; t.sr=44100; t.resize(20000); for(size_t i=0;i<t.size();++i) t.l[i]=t.r[i]=0.9f*std::sin(2*3.14159265f*5000*i/44100.f); LowEndParams p; p.clip=1.f; p.ceilingDb=-3; p.drumMode=false; AudioBuf o=t; applyLowEnd(o,p);
  float pk=0; for(auto v:o.l) pk=std::max(pk,std::fabs(v)); printf("clipper pico %.2f dBFS (pedido -3.0)\n",20*log10(pk)); if(std::fabs(20*log10(pk)+3)>0.1){puts("  FALLA pico"); bad++;}
  // alias: la 5a armonica (25 kHz) rebota a 19.1 kHz
  double al=bandDb(o,18500,19700)-bandDb(o,4500,5500); printf("alias (19.1 kHz) frente al fundamental: %.1f dB\n",al); if(al>-40){puts("  AVISO: alias alto"); } }
 { AudioBuf o=kick(1); LowEndParams p; p.subMix=1; p.wtPos=1; p.boostOn=true; p.clip=1; applyLowEnd(o,p); for(auto v:o.l) if(!std::isfinite(v)||std::fabs(v)>1.01f){puts("FALLA: valor invalido"); bad++; break;} puts("extremos ok"); }
 printf("RESULTADO low-end: %d problema(s)\n",bad); return bad ? 1 : 0;}
