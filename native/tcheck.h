// tcheck.h - RetroCE's tests: the checks counted, a failed one printed with its line; main returns the failures.
#ifndef TCHECK_H
#define TCHECK_H

#include <stdio.h>
#include <math.h>

static int s_checks, s_failed;

#define CHECK(c) Check((c) ? 1 : 0, #c, __LINE__)
#define NEAR(a, b, eps) CheckNear((double)(a), (double)(b), (double)(eps), #a, __LINE__)

static void Check(int ok, const char* what, int line)
{
    s_checks++;
    if (!ok) {
        s_failed++;
        printf("FAIL line %d: %s\n", line, what);
    }
}

static void CheckNear(double a, double b, double eps, const char* what, int line)
{
    s_checks++;
    if (fabs(a - b) > eps) {
        s_failed++;
        printf("FAIL line %d: %s = %g, wanted %g (+-%g)\n", line, what, a, b, eps);
    }
}

static int Done(const char* name)
{
    printf("%s: %d checks, %d failed\n", name, s_checks, s_failed);
    return s_failed;
}

#endif
