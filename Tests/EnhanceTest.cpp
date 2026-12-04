#include "Enhancer.h"
#include "MotionStage.h"
#include "CharacterChain.h"
#include <cstdio>
#include <cmath>
using namespace clarity;
static double tone (const std::vector<float>& v, double f, double sr) {
    double c=0,s=0; size_t n0=v.size()/2; for (size_t i=n0;i<v.size();++i){double t=i/sr;c+=v[i]*std::cos(2*M_PI*f*t);s+=v[i]*std::sin(2*M_PI*f*t);}
    return 20*std::log10(std::sqrt(c*c+s*s)/(double)(v.size()-n0)*2+1e-12); }
static std::vector<float> run (double f, EnhanceParams p, double sr=48000) {
    Enhancer e; e.prepare (sr, 512, 1); std::vector<float> v ((size_t) sr*2);
    for (size_t i=0;i<v.size();++i) v[i]=(float)(0.3*std::sin(2*M_PI*f*i/sr));
    for (size_t pos=0;pos<v.size();pos+=512){ float* ch[1]={v.data()+pos}; e.process (ch,1,(int)std::min<size_t>(512,v.size()-pos),p);} return v; }
int main() {
    const double sr=48000; int fails=0;
    { EnhanceParams p; auto v=run(110,p); std::printf("off: 110Hz %.2f dB (expect -10.46)\n", tone(v,110,sr)); }
    { EnhanceParams p; p.sub=1; auto v=run(110,p); double s=tone(v,55,sr); std::printf("sub: 55Hz %.1f dB  110Hz %.1f dB %s\n", s, tone(v,110,sr), s>-30?"OK":"FAIL"); fails+= s>-30?0:1; }
    { EnhanceParams p; p.lowHarm=1; auto v=run(80,p); double h2=tone(v,160,sr),h3=tone(v,240,sr); std::printf("lowHarm: 2nd %.1f 3rd %.1f dB %s\n",h2,h3,(h2>-50||h3>-50)?"OK":"FAIL"); fails+=(h2>-50||h3>-50)?0:1; }
    { EnhanceParams p; p.midHarm=1; auto v=run(1000,p); double h2=tone(v,2000,sr),h3=tone(v,3000,sr); std::printf("midHarm: 2nd %.1f 3rd %.1f dB\n",h2,h3); }
    { EnhanceParams p; p.air=1; p.airFreq=9000; auto v=run(5000,p); double a=tone(v,10000,sr); std::printf("air: 10k from 5k tone %.1f dB %s\n",a,a>-45?"OK":"FAIL"); fails+=a>-45?0:1; }
    // ---- BandSplitter: every mode sums back to the (delayed / allpassed) input --------
    const char* mn[4] = { "MinPhase", "Analog", "Mixed", "Linear" };
    for (int mode = 0; mode < 4; ++mode) {
        double worst = 0, worstErr = 0;
        for (double f : { 40.0, 100.0, 300.0, 1000.0, 3000.0, 8000.0, 15000.0 }) {
            BandSplitter bs; bs.prepare (sr, 1, 3, 2048, 256);
            BandSplitter::Config c; c.mode = (XoverMode) mode; c.hz = { 120.0f, 1200.0f, 6000.0f }; bs.setConfig (c);
            const int D = bs.getLatency(); std::vector<float> x (48128), y (48128);
            for (size_t i = 0; i < x.size(); ++i) x[i] = (float) (0.3 * std::sin (2 * M_PI * f * i / sr));
            std::vector<std::vector<float>> b (4, std::vector<float> (256));
            for (size_t pos = 0; pos < x.size(); pos += 256) {
                const float* in[1] = { x.data() + pos }; float* bp[4][1] = { { b[0].data() }, { b[1].data() }, { b[2].data() }, { b[3].data() } };
                float* const* bpp[4] = { bp[0], bp[1], bp[2], bp[3] }; bs.process (in, 1, 256, bpp);
                for (int i = 0; i < 256; ++i) y[pos + i] = b[0][i] + b[1][i] + b[2][i] + b[3][i]; }
            worst = std::max (worst, std::abs (tone (y, f, sr) + 10.457));
            if (mode == 3) for (size_t i = (size_t) D + 1000; i < y.size(); ++i) worstErr = std::max (worstErr, (double) std::abs (y[i] - x[i - (size_t) D])); }
        const bool ok = worst < 0.05 && (mode != 3 || worstErr < 1e-4);
        std::printf ("split %-8s: sum flatness %.3f dB%s %s\n", mn[mode], worst, mode == 3 ? (" , exact-delay err " + std::to_string (worstErr)).c_str() : "", ok ? "OK" : "FAIL"); fails += ok ? 0 : 1; }
    // band isolation (linear phase, 24 dB): 3 kHz tone mostly in band 2 (1.2k..6k)
    { BandSplitter bs; bs.prepare (sr, 1, 3, 2048, 256); BandSplitter::Config c; c.mode = XoverMode::Linear; c.hz = { 120.0f, 1200.0f, 6000.0f }; bs.setConfig (c);
      std::vector<std::vector<float>> acc (4); std::vector<std::vector<float>> b (4, std::vector<float> (256));
      for (int blk = 0; blk < 200; ++blk) { std::vector<float> x (256); for (int i = 0; i < 256; ++i) x[i] = (float) (0.3 * std::sin (2 * M_PI * 3000 * (blk * 256 + i) / sr));
          const float* in[1] = { x.data() }; float* bp[4][1] = { { b[0].data() }, { b[1].data() }, { b[2].data() }, { b[3].data() } }; float* const* bpp[4] = { bp[0], bp[1], bp[2], bp[3] };
          bs.process (in, 1, 256, bpp); for (int k = 0; k < 4; ++k) acc[k].insert (acc[k].end(), b[k].begin(), b[k].end()); }
      std::printf ("linear split 3k tone per band: %.1f %.1f %.1f %.1f dB\n", tone (acc[0], 3000, sr), tone (acc[1], 3000, sr), tone (acc[2], 3000, sr), tone (acc[3], 3000, sr)); }
    // ---- Motion ----
    auto runM = [&] (double f, MotionParams mp, int nch) {
        MotionStage m; m.prepare (sr, 512, nch, 2048, 256); juce::AudioBuffer<float> buf (nch, 512);
        std::vector<float> L ((size_t) sr*2), R ((size_t) sr*2);
        for (size_t pos=0; pos<L.size(); pos+=512) {
            for (int i=0;i<512;++i){ float x=(float)(0.3*std::sin(2*M_PI*f*(pos+i)/sr)); for(int c=0;c<nch;++c) buf.setSample(c,i,x);}
            m.process (buf.getArrayOfWritePointers(), nch, 512, mp);
            for (int i=0;i<512 && pos+i<L.size();++i){ L[pos+i]=buf.getSample(0,i); R[pos+i]=buf.getSample(nch-1,i);} }
        return std::make_tuple (L, R, m.getLatency()); };
    { MotionParams mp; auto [L,R,lat]=runM(1000,mp,2);
      double err=0; for (size_t i=(size_t)lat+2000;i<L.size();++i){ double ref=0.3*std::sin(2*M_PI*1000*(double)(i-lat)/sr); err=std::max(err,std::abs(L[i]-ref)); }
      std::printf("motion neutral: latency %d, max err vs delayed input %.2e %s\n", lat, err, err<1e-5?"OK":"FAIL"); fails+=err<1e-5?0:1; }
    { MotionParams mp; for(auto& b:mp.band) b.motion=1.0f; mp.band[2].spread=1; auto [L,R,lat]=runM(2000,mp,2);
      double d=0,e=0; for(size_t i=L.size()/2;i<L.size();++i){ d+=(L[i]-R[i])*(L[i]-R[i]); e+=L[i]*L[i]; }
      double sideDb=10*std::log10(d/e+1e-20); double lvl=tone(L,2000,sr);
      const bool ok = sideDb>-30&&sideDb<-3&&std::abs(lvl+10.46)<2.5;
      std::printf("motion full: L/R difference %.1f dB rel, 2k level %.1f dB %s\n", sideDb, lvl, ok?"OK":"FAIL"); fails += ok?0:1; }
    { MotionParams mp; for(auto& b:mp.band) b.levelDb=-12; mp.band[1].on=false; auto L=std::get<0>(runM(500,mp,1)); double l=tone(L,500,sr);
      std::printf("motion band off (low-mid) ignores its -12 dB: %.1f dB %s\n", l, std::abs(l+10.46)<1.0?"OK":"FAIL"); fails += std::abs(l+10.46)<1.0?0:1; }
    for (int mode = 0; mode < 4; ++mode) { double worst=0; for (double f : {60.0,150.0,400.0,1200.0,3000.0,6000.0,12000.0}) { MotionParams mp; mp.filter.mode=(XoverMode)mode; mp.band[1].lean=0.002f; auto L=std::get<0>(runM(f,mp,2)); worst=std::max(worst,std::abs(tone(L,f,sr)+10.46)); }
      std::printf("motion band split %-8s flatness: %.3f dB %s\n", mn[mode], worst, worst<0.1?"OK":"FAIL"); fails += worst<0.1?0:1; }
    // ---- Shaper ----
    auto runS = [&] (double f, double amp, ShaperParams sp, int lane, int nch = 1, int secs = 2) {
        ShaperStage st; st.prepare (sr, 512, nch, 2048, 256); juce::AudioBuffer<float> buf (nch, 512); std::vector<float> out;
        for (int b = 0; b < (int) (secs * sr / 512); ++b) { for (int i=0;i<512;++i) for (int c=0;c<nch;++c) buf.setSample(c,i,(float)(amp*std::sin(2*M_PI*f*(b*512+i)/sr)));
            st.process (buf.getArrayOfWritePointers(), nch, 512, sp, lane); for (int i=0;i<512;++i) out.push_back (buf.getSample(0,i)); }
        return std::make_pair (out, st.getLatency()); };
    { ShaperParams sp; auto [o,lat]=runS(1000,0.3,sp,3); double err=0; for (size_t i=(size_t)lat+2000;i<o.size();++i) err=std::max(err,std::abs(o[i]-0.3*std::sin(2*M_PI*1000*(double)(i-lat)/sr)));
      std::printf("shaper off: latency %d, max err %.2e %s\n", lat, err, err<1e-6?"OK":"FAIL"); fails += err<1e-6?0:1; }
    { ShaperParams sp; sp.band[1].on=true; sp.band[1].curve=Curve::Linear; sp.band[1].h2=1; auto o=runS(1000,0.3,sp,2).first;
      double h2=tone(o,2000,sr)-tone(o,1000,sr), h3=tone(o,3000,sr)-tone(o,1000,sr);
      std::printf("shaper 2nd harmonic gen: 2nd %.1f dB 3rd %.1f dB rel %s\n", h2, h3, (h2>-10&&h3<-30)?"OK":"FAIL"); fails += (h2>-10&&h3<-30)?0:1; }
    { ShaperParams sp; sp.band[1].on=true; sp.band[1].curve=Curve::Linear; sp.band[1].h3=1; auto o=runS(1000,0.3,sp,2).first;
      double h2=tone(o,2000,sr)-tone(o,1000,sr), h3=tone(o,3000,sr)-tone(o,1000,sr);
      std::printf("shaper 3rd harmonic gen: 2nd %.1f dB 3rd %.1f dB rel %s\n", h2, h3, (h3>-10&&h2<-30)?"OK":"FAIL"); fails += (h3>-10&&h2<-30)?0:1; }
    { ShaperParams sp; sp.band[1].on=true; sp.band[1].curve=Curve::Tanh; sp.band[1].driveDb=12; auto o=runS(1000,0.3,sp,2).first;
      double h2=tone(o,2000,sr)-tone(o,1000,sr), h3=tone(o,3000,sr)-tone(o,1000,sr);
      std::printf("shaper tanh sym: 2nd %.1f 3rd %.1f dB rel %s\n", h2, h3, (h2<-50&&h3>-30)?"OK":"FAIL"); fails += (h2<-50&&h3>-30)?0:1;
      sp.band[1].asym=true; sp.band[1].asymAmt=0.8f; o=runS(1000,0.3,sp,2).first; double a2=tone(o,2000,sr)-tone(o,1000,sr);
      double dc=0; for (size_t i=o.size()/2;i<o.size();++i) dc+=o[i]; dc/= (double)(o.size()/2);
      std::printf("shaper tanh asym: 2nd %.1f dB rel, DC %.1e %s\n", a2, dc, (a2>-35&&std::abs(dc)<1e-3)?"OK":"FAIL"); fails += (a2>-35&&std::abs(dc)<1e-3)?0:1; }
    for (int lane : {0, 3}) for (int adaaCurve : {2}) {   // aliasing: hard clip of 9 kHz -> 3rd harmonic 27k aliases to 21k at 1x
        ShaperParams sp; sp.band[2].on=true; sp.band[2].curve=(Curve)adaaCurve; sp.band[2].driveDb=12; sp.xoverHz={150,2500};
        auto o=runS(9000,0.5,sp,lane).first; std::printf("hard clip alias @21 kHz, %dx (+ADAA): %.1f dB (fundamental %.1f)\n", 1<<lane, tone(o,21000,sr), tone(o,9000,sr)); }
    { ShaperParams sp; sp.clipOn=true; sp.clipMode=1; sp.clipDb=-6; sp.lookMs=1.5f; auto o=runS(200,0.9,sp,2).first; double pk=0; for (size_t i=o.size()/2;i<o.size();++i) pk=std::max(pk,(double)std::abs(o[i]));
      std::printf("look-ahead clip-limiter 1.5 ms: peak %.2f dBFS (ceiling -6) %s\n", 20*std::log10(pk), 20*std::log10(pk)<-5.9?"OK":"FAIL"); fails += 20*std::log10(pk)<-5.9?0:1; }
    // CharacterChain: every lane same latency, neutral pass-through
    for (int lane = 0; lane < 4; ++lane) {
        CharacterChain ch; ch.prepare (sr, 512, 2); juce::AudioBuffer<float> buf (2, 512); const int lat = ch.getLatencySamples();
        std::vector<float> out;
        for (int b = 0; b < 200; ++b) { for (int i=0;i<512;++i){ float x=(float)(0.3*std::sin(2*M_PI*1000*(b*512+i)/sr)); buf.setSample(0,i,x); buf.setSample(1,i,x);}
            ch.process (buf, 2, lane, EnhanceParams{}, true, MotionParams{}, ShaperParams{}, true); for (int i=0;i<512;++i) out.push_back (buf.getSample(0,i)); }
        double err=0; for (size_t i=(size_t)lat+4000;i<out.size();++i){ double ref=0.3*std::sin(2*M_PI*1000*(double)(i-lat)/sr); err=std::max(err,std::abs(out[i]-ref)); }
        std::printf("chain lane %dx: latency %d, max err %.4f %s\n", 1<<lane, lat, err, err<0.01?"OK":"FAIL"); fails += err<0.01?0:1; }
    std::printf(fails?"FAIL\n":"ENHANCE OK\n"); return fails; }
