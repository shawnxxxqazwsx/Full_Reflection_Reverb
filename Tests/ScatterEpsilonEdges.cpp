// Isolate the removed arrival and last-order 1e-8 guards, without relying on
// the changed first-order boost. Order-2 taps receive no first-order push.
#include "ImageSourceEngine.h"
#include "ScatterSmear.h"
#include <cmath>
#include <cstdio>
#include <limits>
int main()
{
    int failures=0;
    fr::IsmConfig c;c.order=2;c.src={2.5f,1.f,1.6f};c.lis={3.f,3.f,1.6f};
    c.randomize=false;c.airAbsorption=0;c.applyMakeup=false;c.ceilingFocus=.5f;c.ceilingAim=.4f;
    std::puts("scatter,wall_arrival_fraction,order2_diff_power,order2_late_power");
    for(float s:{0.f,1e-10f,std::nextafter(1e-8f,0.f),1e-8f,
                 std::nextafter(1e-8f,std::numeric_limits<float>::infinity()),1.43e-8f,2e-8f,1e-6f})
    {
        c.scatter=s;auto b=fr::ImageSourceEngine::buildTaps(c);double diff=0,late=0;
        for(int i=0;i<b.count;++i)if(b.taps[i].order==2)
        {
            const auto& t=b.taps[i];diff+=double(t.diffGainL)*t.diffGainL+double(t.diffGainR)*t.diffGainR;
            late+=double(t.lateGainL)*t.lateGainL+double(t.lateGainR)*t.lateGainR;
        }
        const float arrival=fr::scatterForArrival(s,0.f);
        if(s==0.f){if(arrival!=0.f||diff!=0||late!=0)++failures;}
        else {if(!(arrival>0.f&&diff>0&&late>0))++failures;}
        std::printf("%.9g,%.12g,%.12g,%.12g\n",s,arrival,diff,late);
    }
    std::fprintf(stderr,"ScatterEpsilonEdges failures=%d\n",failures);
    return failures?1:0;
}
