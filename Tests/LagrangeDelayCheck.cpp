#include "DspCommon.h"
#include <array>
#include <cmath>
#include <cstdio>
int main()
{
    int failures = 0;
    std::array<float, 1024> impulse {};
    impulse[0] = 1.f;
    for (float base : {1.f, 10.f, 80.f, 511.f})
        for (float fraction : {0.f, .001f, .25f, .5f, .75f, .999f})
        {
            const float desired = base + fraction;
            int integer = 0;
            float weights[4];
            fr::packLagrange3 (desired, integer, weights);
            double mass = 0, moment = 0;
            for (int n = 0; n < 800; ++n)
            {
                const double y = fr::applyLagrange3 (impulse.data(), 1023, n, integer, weights);
                mass += y;
                moment += n * y;
            }
            const double measured = moment / mass;
            if (std::abs (mass - 1.) > 1.e-6 || std::abs (measured - desired) > 1.e-4)
            {
                std::printf ("FAIL desired %.6f measured %.6f DC gain %.8f\n", desired, measured, mass);
                ++failures;
            }
        }
    // Positive read-coordinate helpers have the opposite coordinate convention
    // and must remain untouched by the delay-specific fix.
    std::array<float, 1024> ramp {};
    for (int i = 0; i < 1024; ++i) ramp[i] = (float) i;
    for (float pos : {80.001f, 80.25f, 80.75f, 80.999f, 81.001f})
        if (std::abs (fr::interpolateLagrange3 (ramp.data(), 1023, pos) - pos) > .0001f
            || std::abs (fr::interpolateLagrange3Wrapped (ramp.data(), 1024, pos) - pos) > .0001f)
        { std::printf ("FAIL unchanged read-coordinate interpolation %.6f\n", pos); ++failures; }
    std::printf ("Lagrange delay: %d failures\n", failures);
    return failures != 0;
}
