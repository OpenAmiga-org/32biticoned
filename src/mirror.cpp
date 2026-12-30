#include "mirror.h"

/* One side's range and, when it is not joined to it, the other's. */
static int Ranges(int a, int b, int size, int sum, int r[2][2])
{
    int m0, m1;

    a = a < 0 ? 0 : a;
    b = b > size - 1 ? size - 1 : b;
    if (a > b)
        return 0;
    r[0][0] = a;
    r[0][1] = b;
    if (sum < 0)
        return 1;
    m0 = sum - b < 0 ? 0 : sum - b;
    m1 = sum - a > size - 1 ? size - 1 : sum - a;
    if (m0 > m1)
        return 1;
    if (m0 <= b + 1 && a <= m1 + 1)
    {
        r[0][0] = m0 < a ? m0 : a;
        r[0][1] = m1 > b ? m1 : b;
        return 1;
    }
    r[1][0] = m0;
    r[1][1] = m1;
    return 2;
}

int MirrorMask(unsigned char *mask, int stride, int w, int h, int sumx, int sumy, const int box[4], int out[4][4])
{
    int rx[2][2], ry[2][2], nx, ny, x, y, i, j, k, n = 0;

    nx = Ranges(box[0], box[2], w, sumx, rx);
    ny = Ranges(box[1], box[3], h, sumy, ry);
    if (nx == 0 || ny == 0)
        return 0;
    if (sumx >= 0 || sumy >= 0)
        for (y = box[1] < 0 ? 0 : box[1]; y <= box[3] && y < h; y++)
            for (x = box[0] < 0 ? 0 : box[0]; x <= box[2] && x < w; x++)
            {
                int xs[2] = {x, sumx - x}, ys[2] = {y, sumy - y};
                int mx = sumx >= 0 && xs[1] >= 0 && xs[1] < w ? 2 : 1, my = sumy >= 0 && ys[1] >= 0 && ys[1] < h ? 2 : 1;
                unsigned char v = 0, *p[4];

                for (k = 0, j = 0; j < my; j++)
                    for (i = 0; i < mx; i++, k++)
                    {
                        p[k] = mask + ys[j] * stride + xs[i];
                        if (*p[k] > v)
                            v = *p[k];
                    }
                if (v > 0)
                    while (k > 0)
                        *p[--k] = v;
            }
    for (j = 0; j < ny; j++)
        for (i = 0; i < nx; i++, n++)
        {
            out[n][0] = rx[i][0]; out[n][1] = ry[j][0];
            out[n][2] = rx[i][1]; out[n][3] = ry[j][1];
        }
    return n;
}

int MirrorPen(int sum, int at, int size)
{
    return sum - at - (size & 1 ? 0 : 1);
}

int MirrorAt(int half, int size)
{
    int sum = half - 1;

    return sum < 0 ? 0 : sum > 2 * size - 2 ? 2 * size - 2 : sum;
}
