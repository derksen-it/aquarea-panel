#pragma once

#include <time.h>
#include <math.h>
#include <stdbool.h>

/* NOAA solar position approximation, Amsterdam, UTC (no DST conversion).
 * https://gml.noaa.gov/grad/solcalc/solareqns.PDF */
static inline bool panel_sun_down(time_t now)
{
    struct tm utc;
    if (!gmtime_r(&now, &utc) || utc.tm_year < 124) return false;
    const double rad = 0.017453292519943295;
    const double latitude = 52.3676 * rad, longitude = 4.9041;
    int year = utc.tm_year + 1900;
    int days = year % 4 == 0 && (year % 100 != 0 || year % 400 == 0) ? 366 : 365;
    double minutes = utc.tm_hour * 60 + utc.tm_min + utc.tm_sec / 60.0;
    double g = 360 * rad * (utc.tm_yday + minutes / 1440 - 0.5) / days;
    double equation = 229.18 * (0.000075 + 0.001868*cos(g) - 0.032077*sin(g)
                               - 0.014615*cos(2*g) - 0.040849*sin(2*g));
    double decl = 0.006918 - 0.399912*cos(g) + 0.070257*sin(g) - 0.006758*cos(2*g)
                  + 0.000907*sin(2*g) - 0.002697*cos(3*g) + 0.00148*sin(3*g);
    double angle = ((minutes + equation) / 4 + longitude - 180) * rad;
    return sin(latitude)*sin(decl) + cos(latitude)*cos(decl)*cos(angle) < cos(90.833 * rad);
}
