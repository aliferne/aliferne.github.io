#include <stdio.h>
#include <math.h>
#include <time.h>

static struct timespec tnow = {0};
#define PROFILE_START() clock_gettime(CLOCK_MONOTONIC, &tnow)
#define PROFILE_END()                                       \
    do {                                                    \
        struct timespec t;                                  \
        clock_gettime(CLOCK_MONOTONIC, &t);                 \
        fprintf(stderr, "Execute time: %.5f\n",             \
                t.tv_sec - tnow.tv_sec +                    \
                (t.tv_nsec - tnow.tv_nsec) / 1E9f);         \
    } while (0)

// test the calc speed of log & log10
// !cc % -lm -o ~/desktop/test/c/test_log.out && ~/desktop/test/c/test_log.out
int main() 
{
   /*
    * test for natural logarithm ===========================>
    * Execute time: 0.77381
    * res: 8.0000
    * test for 10-based logarithm ===========================>
    * Execute time: 1.12291
    * res: 8.0000
    */

    int x = 1;
    size_t loop_times = 100000000;
    double res = 0.0f;
    printf("test for natural logarithm ===========================>\n");
    PROFILE_START();
    for (size_t i = 0; i < loop_times; ++i, ++x) {
        // natural logarithm
        res = log(x) / log(10); // faster than 10-based logarithm...
    }
    PROFILE_END();
    printf("res: %.4f\n", res); // actually we don't care about this

    x = 1;
    printf("test for 10-based logarithm ===========================>\n");
    PROFILE_START();
    for (size_t i = 0; i < loop_times; ++i, ++x) {
        // logarithm based 10
        res = log10(x);
    }
    PROFILE_END();
    printf("res: %.4f\n", res); // actually we don't care about this
    return 0;
}


