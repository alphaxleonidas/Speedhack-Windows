#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>

int main(void)
{
    LARGE_INTEGER f, a, b;
    ULONGLONG t0, t1;
    QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&a);
    t0 = GetTickCount64();
    for (;;) {
        Sleep(1000);
        QueryPerformanceCounter(&b);
        t1 = GetTickCount64();
        printf("qpc %.3fs  tick %llums\n",
               (double)(b.QuadPart - a.QuadPart) / (double)f.QuadPart,
               (unsigned long long)(t1 - t0));
        fflush(stdout);
    }
    return 0;
}
