#include "FdnReverb.h"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <memory>
#include <vector>
int main() {
 int failures=0;
 for (float fs: {44100.f,48000.f,96000.f}) {
  auto a=std::make_unique<fr::FdnReverb>(); auto b=std::make_unique<fr::FdnReverb>();
  a->prepare(fs);b->prepare(fs);
  fr::FdnConfig cfg;cfg.sampleRate=fs;cfg.modulation=.3f;cfg.lateWidth=1.f;
  a->setConfig(cfg);b->setConfig(cfg);
  const int count=(int)(fs*1.2f);std::vector<float>x(count),l(count),r(count),sl(count),sr(count);
  for(int i=0;i<(int)(fs*.12f);++i)x[i]=.02f*std::sin(6.283185307179586*2350.*i/fs);
  for(int pos=0;pos<count;pos+=127){int n=std::min(127,count-pos);a->process(x.data()+pos,l.data()+pos,r.data()+pos,n);b->processMidToSide(x.data()+pos,sl.data()+pos,sr.data()+pos,n);}
  double energy=0,err=0,fold=0;
  for(int i=0;i<count;++i){const float mid=.5f*(l[i]+r[i]);err=std::max(err,(double)std::abs(sl[i]-mid));fold=std::max(fold,(double)std::abs(sl[i]+sr[i]));if(i>fs*.3f)energy+=sl[i]*sl[i];}
  if(err!=0||fold!=0||energy<1e-12)++failures;
  std::cout<<"fs="<<fs<<" mid_error="<<err<<" fold="<<fold<<" postnote_energy="<<energy<<'\n';
  a->reset();b->reset();cfg.lateWidth=.5f;a->setConfig(cfg);b->setConfig(cfg);
  std::vector<float> silence((int)fs);
  a->process(silence.data(),l.data(),r.data(),(int)fs);
  b->processMidToSide(silence.data(),sl.data(),sr.data(),(int)fs);
  a->process(x.data(),l.data(),r.data(),count);b->processMidToSide(x.data(),sl.data(),sr.data(),count);
  double widthError=0;for(int i=0;i<count;++i)widthError=std::max(widthError,(double)std::abs(sl[i]-.25f*(l[i]+r[i])));
  if(widthError>1e-8)++failures;
  std::cout<<"width_half_error="<<widthError<<'\n';
 }
 std::cout<<"failures="<<failures<<'\n';return failures?1:0;
}
