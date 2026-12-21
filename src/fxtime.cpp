/* Times FxApply on the whole layer at 64, 128 and 256 pixels
   (step 3a of the live effects plan, done), and FxApplyRect for a stroke's step
   (an 8 x 8 change). Build: make fxtime. */
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <sys/time.h>
#include "effects.h"

static uint32_t src[256 * 256], dst[256 * 256];

static double now(void)
{
    struct timeval tv;
    gettimeofday(&tv, NULL);
    return tv.tv_sec * 1000.0 + tv.tv_usec / 1000.0;
}

int main(void)
{
    static const int sizes[] = {64, 128, 256};
    struct { const char *name; int bright, glow, sx, sy, soft, size; } cases[] =
    {
        {"none",                0, 0, 0, 0, 0, 100},
        {"brightness",        -40, 0, 0, 0, 0, 100},
        {"glow default",        0, -1, 0, 0, 0, 100},
        {"shadow sharp 4,4",    0, 0, 4, 4, 0, 100},
        {"shadow soft 4.0",     0, 0, 4, 4, 40, 100},
        {"bright+glow+shadow", -40, -1, 4, 4, 40, 100},
        {"size 90",             0, 0, 0, 0, 0, 90},
    };
    int si, ci;

    printf("fx_default_glow %d\n", fx_default_glow);
    for (si = 0; si < 3; si++)
    {
        int n = sizes[si], x, y;

        memset(src, 0, sizeof(src));
        /* A disc filling most of the icon, like a typical picture. */
        for (y = 0; y < n; y++)
            for (x = 0; x < n; x++)
            {
                int dx = 2 * x - n + 1, dy = 2 * y - n + 1;
                if (dx * dx + dy * dy < (int)(0.7 * n * 0.7 * n))
                    src[y * 256 + x] = 0xFF000000 | (x * 255 / n) << 16 | (y * 255 / n) << 8 | 0x80;
            }
        for (ci = 0; ci < (int)(sizeof(cases) / sizeof(cases[0])); ci++)
        {
            struct FxParams p;
            double t0, t;
            int runs = 0;

            FxReset(&p);
            p.brightness = cases[ci].bright;
            p.glow = cases[ci].glow < 0 ? fx_default_glow : cases[ci].glow;
            p.shadowx = cases[ci].sx;
            p.shadowy = cases[ci].sy;
            p.shadowsoft = cases[ci].soft;
            p.shadowcolor = 0;
            p.size = cases[ci].size;
            t0 = now();
            do
            {
                FxApply(src, dst, n, n, 256, &p);
                runs++;
                t = now() - t0;
            } while (t < 1500.0 && runs < 2000);
            printf("%3d x %-3d %-18s %8.2f ms  (%d runs)\n", n, n, cases[ci].name, t / runs, runs);
            fflush(stdout);
            if (p.size == 100 && FxReach(&p) > 0)
            {
                /* One stroke step: 8 x 8 pixels changed in the middle,
                   everything they reach worked out again. */
                int r = FxReach(&p), c = n / 2;

                runs = 0;
                t0 = now();
                do
                {
                    FxApplyRect(src, dst, n, n, 256, &p, c - 4 - r, c - 4 - r, c + 3 + r, c + 3 + r);
                    runs++;
                    t = now() - t0;
                } while (t < 1500.0 && runs < 2000);
                printf("%3d x %-3d %-18s %8.2f ms  one step (reach %d)\n", n, n, cases[ci].name, t / runs, r);
                fflush(stdout);
            }
        }
    }
    return 0;
}
