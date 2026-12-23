"""Runs the meter's own filters and averaging on test tones and compares them with the IEC 61672 curves and tone bursts."""
import re, subprocess, tempfile, os
from pathlib import Path
m = Path("firmware/PocketSPL/PocketSPL.ino").read_text()
a = m.index("struct Biquad {"); dsp = m[a:m.index("// ---------------- Display ----------------", a)]
dc = re.search(r"const float DC_R = [^;]+;", m).group(0)
# the harness repeats processAudio()'s per-sample steps: fail if those lines change, so the two can't drift apart
for line in ("float d = x - dcX + DC_R * dcY;", "for (int k = 0; k < 3; k++) a = filtA[k].process(a);", "for (int k = 0; k < 2; k++) c = filtC[k].process(c);",
             "f[w] += aFast * (s2[w] - f[w]);", "aFast = 1.0f - expf(-1.0f / (TAU_FAST * FS));"):
    assert line in m, line
code = r"""
#include <complex>
#include <cmath>
#include <cstdio>
#include <vector>
#include <random>
#include <cstdint>
const int FS=48000;
#include "dsp_f.h"
const float REF=123.01f;
@DC@
// same per-sample path as processAudio(), R = result
struct M{ float dcX=0,dcY=0; f::Biquad A[3],C[2]; bool eq=false; f::Biquad E[2]; float fa[3]={0,0,0},sl[3]={0,0,0}; double sum[3]={0,0,0}; long n=0; float aF=1-expf(-1/(0.125f*FS)),aS=1-expf(-1/(1.0f*FS));
 M(){f::designFilters();for(int i=0;i<3;i++)A[i]=f::filtA[i];for(int i=0;i<2;i++){C[i]=f::filtC[i];E[i]=f::micEq[i];}}
 void s(double v){ int32_t q=(int32_t)llround(v*8388607.0); float x=(float)q*(1.0f/8388608.0f); float d=x-dcX+DC_R*dcY;dcX=x;dcY=d; float e=d; if(eq){e=E[0].process(e);e=E[1].process(e);} float a=e;for(auto&k:A)a=k.process(a);float c=e;for(auto&k:C)c=k.process(c); float s2[3]={a*a,c*c,e*e}; for(int w=0;w<3;w++){fa[w]+=aF*(s2[w]-fa[w]);sl[w]+=aS*(s2[w]-sl[w]);sum[w]+=s2[w];} n++; }
 double leq(int w){return 10*log10(sum[w]/n)+REF;} void rst(){sum[0]=sum[1]=sum[2]=0;n=0;} };
double Aw(double f){double g=f*f;return 20*log10(12194.217*12194.217*g*g/((g+20.598997*20.598997)*sqrt((g+107.65265*107.65265)*(g+737.86223*737.86223))*(g+12194.217*12194.217)))+2.0;}
double Cw(double f){double g=f*f;return 20*log10(12194.217*12194.217*g/((g+20.598997*20.598997)*(g+12194.217*12194.217)))+0.0619;}
double amp(double db){return pow(10,(db-REF)/20)*sqrt(2);}

int main(){ int bad=0;
 struct T{double f;}; double fs[]={20,25,31.5,40,63,125,250,500,1000,2000,4000,5000,6300,8000,10000,12500,16000,20000};
 for(double x:fs){double fe=1000*pow(10,round(10*log10(x/1000))/10);M m;for(int i=0;i<FS*4;i++){m.s(amp(100)*sin(2*M_PI*fe*i/FS));if(i==FS*2)m.rst();}
  double lim=x<50?0.25:x<17000?0.05:0.15,e[3]={m.leq(0)-100-Aw(fe),m.leq(1)-100-Cw(fe),m.leq(2)-100};for(int w=0;w<3;w++)if(!(fabs(e[w])<=lim)){bad++;printf("%c at %.0f Hz is %+.2f dB out\n","ACZ"[w],fe,e[w]);}}
 for(double L:{30.,60.,90.,119.}){M m;for(int i=0;i<FS*12;i++){m.s(amp(L)*sin(2*M_PI*1000*i/FS));if(i==FS*2)m.rst();}for(double v:{10*log10(m.fa[0])+REF,10*log10(m.sl[0])+REF,m.leq(0)})if(!(fabs(v-L)<=.02)){bad++;printf("%.0f dB reads %.3f\n",L,v);}}
 double b[][3]={{1000,0,-2.0},{500,-.1,-4.1},{200,-1,-7.4},{100,-2.6,-10.2},{50,-4.8,-13.1},{10,-11.1,-20},{2,-18,-27}};
 for(auto&x:b){M m;double mf=0,ms=0;int N=x[0]*48;for(int i=0;i<N+4800;i++){m.s(i<N?amp(110)*sin(2*M_PI*4000*i/FS):0);mf=fmax(mf,m.fa[0]);ms=fmax(ms,m.sl[0]);}double r=110+Aw(4000);if(!(fabs(10*log10(mf)+REF-r-x[1])<=.15&&fabs(10*log10(ms)+REF-r-x[2])<=.15)){bad++;printf("burst %.0f ms out\n",x[0]);}}
 if(bad)return 1;puts("Sound maths: A/C/Z within 0.05 dB 63 Hz-16 kHz, 0.25 dB below 50 Hz; level, Fast/Slow/Leq and tone bursts passed (the maths only, not the microphone)");}
"""
code = code.replace('#include "dsp_f.h"', "namespace f {\n" + dsp + "}\n").replace("@DC@", dc)
with tempfile.TemporaryDirectory() as d:
    exe = os.path.join(d, "a")
    subprocess.run(["c++", "-std=c++17", "-O2", "-x", "c++", "-", "-o", exe], input=code, text=True, check=True)
    subprocess.run([exe], check=True)
