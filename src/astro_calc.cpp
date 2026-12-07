#include "astro_calc.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

namespace AstroCalc {

namespace {

constexpr double kDeg2Rad = 3.14159265358979323846 / 180.0;
constexpr double kRad2Deg = 180.0 / 3.14159265358979323846;

double deg2rad(double d) { return d * kDeg2Rad; }
double rad2deg(double r) { return r * kRad2Deg; }

double norm360(double d) {
    double r = fmod(d, 360.0);
    return (r < 0.0) ? (r + 360.0) : r;
}

double jdFromEpoch(double epochSec) {
    return epochSec / 86400.0 + 2440587.5;
}

// Computes local UTC offset in hours at the given epoch (handles PST/PDT automatically).
double localTzOffsetHours(time_t epoch) {
    struct tm lt = {};
    struct tm gt = {};
    localtime_r(&epoch, &lt);
    gmtime_r(&epoch, &gt);
    int dayDiff = lt.tm_yday - gt.tm_yday;
    if (dayDiff > 1) dayDiff = -1;
    if (dayDiff < -1) dayDiff = 1;
    return (double)dayDiff * 24.0 + (double)(lt.tm_hour - gt.tm_hour) + (double)(lt.tm_min - gt.tm_min) / 60.0;
}

// ============================================================================
// 1. NOAA Solar Calculation (Sunrise / Sunset)
// Based on NOAA Global Monitoring Laboratory / Jean Meeus Ch. 25.
// Standard zenith 90.833 deg accounts for atmospheric refraction (0.567 deg)
// and solar semidiameter (0.266 deg).
// ============================================================================
bool noaaSunMinutes(double jd, double latDeg, double lonDeg, double tzOffsetHr,
                    double& outRiseMin, double& outSetMin) {
    const double T = (jd - 2451545.0) / 36525.0;

    // Geometric mean longitude & anomaly of the Sun (deg)
    const double L0 = norm360(280.46646 + T * (36000.76983 + 0.0003032 * T));
    const double M  = 357.52911 + T * (35999.05029 - 0.0001537 * T);
    const double e  = 0.016708634 - T * (0.000042037 + 0.0000001267 * T);
    const double Mrad = deg2rad(M);

    // Sun equation of center (deg)
    const double C = sin(Mrad) * (1.914602 - T * (0.004817 + 0.000014 * T))
                   + sin(2.0 * Mrad) * (0.019993 - 0.000101 * T)
                   + sin(3.0 * Mrad) * 0.000289;

    // Apparent solar longitude (deg)
    const double sunTrueLon = L0 + C;
    const double omega      = 125.04 - 1934.136 * T;
    const double appLon     = sunTrueLon - 0.00569 - 0.00478 * sin(deg2rad(omega));

    // Mean & corrected obliquity of the ecliptic (deg)
    const double eps0 = 23.0 + (26.0 + (21.448 - T * (46.815 + T * (0.00059 - 0.001813 * T))) / 60.0) / 60.0;
    const double eps  = eps0 + 0.00256 * cos(deg2rad(omega));

    // Solar declination (rad)
    const double decl = asin(sin(deg2rad(eps)) * sin(deg2rad(appLon)));

    // Equation of Time (minutes)
    const double tanHalfEps = tan(deg2rad(eps * 0.5));
    const double y          = tanHalfEps * tanHalfEps;
    const double L0rad      = deg2rad(L0);
    const double eqTime = 4.0 * rad2deg(
        y * sin(2.0 * L0rad)
        - 2.0 * e * sin(Mrad)
        + 4.0 * e * y * sin(Mrad) * cos(2.0 * L0rad)
        - 0.5 * y * y * sin(4.0 * L0rad)
        - 1.25 * e * e * sin(2.0 * Mrad)
    );

    // Sunrise/sunset hour angle at standard 90.833 deg zenith
    const double latRad = deg2rad(latDeg);
    const double cosHa  = (cos(deg2rad(90.833)) / (cos(latRad) * cos(decl)))
                        - tan(latRad) * tan(decl);
    if (cosHa > 1.0 || cosHa < -1.0) {
        return false; // Polar day or polar night
    }
    const double haDeg = rad2deg(acos(cosHa));

    const double solarNoonMin = 720.0 - 4.0 * lonDeg - eqTime + 60.0 * tzOffsetHr;
    outRiseMin = solarNoonMin - 4.0 * haDeg;
    outSetMin  = solarNoonMin + 4.0 * haDeg;
    return true;
}

// ============================================================================
// 2. Lunar Position & Phase (Jean Meeus Ch. 47-48 / Montenbruck-Pfleger)
// ============================================================================
struct MoonPos {
    double raDeg;
    double decRad;
    double illumFrac;
    double phaseFrac; // 0=New, 0.25=First Q, 0.5=Full, 0.75=Last Q
};

MoonPos computeMoonPos(double jd) {
    const double T = (jd - 2451545.0) / 36525.0;

    const double L0    = norm360(218.3164477 + 481267.88123421 * T);
    const double lDeg  = norm360(134.9633964 + 477198.8675055 * T + 0.0087414 * T * T);
    const double lpDeg = norm360(357.5291092 + 35999.0502909 * T - 0.0001536 * T * T);
    const double dDeg  = norm360(297.8501921 + 445267.1114034 * T - 0.0018819 * T * T);
    const double fDeg  = norm360(93.2720950  + 483202.0175233 * T);

    const double l  = deg2rad(lDeg);
    const double lp = deg2rad(lpDeg);
    const double D  = deg2rad(dDeg);
    const double F  = deg2rad(fDeg);

    // Main ELP-2000/82 periodic terms for geocentric ecliptic longitude & latitude (deg)
    const double lam = L0
        + 6.289 * sin(l)
        + 1.274 * sin(2.0 * D - l)
        + 0.658 * sin(2.0 * D)
        + 0.214 * sin(2.0 * l)
        - 0.186 * sin(lp)
        - 0.114 * sin(2.0 * F)
        + 0.059 * sin(2.0 * D - 2.0 * l)
        + 0.057 * sin(2.0 * D - lp - l)
        + 0.053 * sin(2.0 * D + l)
        + 0.046 * sin(2.0 * D - lp)
        - 0.041 * sin(lp - l)
        - 0.035 * sin(D)
        - 0.030 * sin(lp + l);

    const double beta =
          5.128 * sin(F)
        + 0.281 * sin(l + F)
        + 0.278 * sin(l - F)
        + 0.173 * sin(2.0 * D - F)
        + 0.055 * sin(2.0 * D - l + F)
        + 0.046 * sin(2.0 * D - l - F)
        + 0.033 * sin(2.0 * D + F)
        + 0.017 * sin(2.0 * l + F);

    const double eps   = deg2rad(23.439291 - 0.0130042 * T);
    const double lamR  = deg2rad(lam);
    const double betaR = deg2rad(beta);

    const double sinDec = sin(betaR) * cos(eps) + cos(betaR) * sin(eps) * sin(lamR);
    const double decRad = asin(sinDec);
    const double raDeg  = norm360(rad2deg(atan2(
        sin(lamR) * cos(eps) - tan(betaR) * sin(eps),
        cos(lamR)
    )));

    // True solar-lunar elongation for continuous waxing/waning phase fraction [0, 1)
    const double sunL0  = norm360(280.46646 + 36000.76983 * T);
    const double sunLam = norm360(sunL0 + 1.914602 * sin(lp) + 0.019993 * sin(2.0 * lp));
    const double elong  = norm360(lam - sunLam);

    // Meeus Eq. 48.4 phase angle & illuminated fraction
    const double iDeg = 180.0 - dDeg
        - 6.289 * sin(l)
        + 2.100 * sin(lp)
        - 1.274 * sin(2.0 * D - l)
        - 0.658 * sin(2.0 * D)
        - 0.214 * sin(2.0 * l)
        - 0.110 * sin(D);
    const double illumFrac = 0.5 * (1.0 + cos(deg2rad(iDeg)));

    MoonPos out;
    out.raDeg     = raDeg;
    out.decRad    = decRad;
    out.illumFrac = illumFrac;
    out.phaseFrac = elong / 360.0;
    return out;
}

// Returns sin(moon_altitude) - sin(+0.125 deg) where +0.125 deg combines
// atmospheric refraction (-0.567 deg), lunar semidiameter (-0.258 deg),
// and horizontal parallax (+0.950 deg).
double moonHorizonResidual(double epochSec, double latDeg, double lonDeg) {
    const double jd = jdFromEpoch(epochSec);
    const MoonPos mp = computeMoonPos(jd);
    const double T = (jd - 2451545.0) / 36525.0;
    const double gmst = norm360(280.46061837 + 360.98564736629 * (jd - 2451545.0) + 0.000387933 * T * T);
    const double haRad  = deg2rad(norm360(gmst + lonDeg - mp.raDeg));
    const double latRad = deg2rad(latDeg);
    const double sinAlt = sin(latRad) * sin(mp.decRad) + cos(latRad) * cos(mp.decRad) * cos(haRad);
    return sinAlt - sin(deg2rad(0.125));
}

const char* phaseNameFromFrac(double phaseFrac) {
    double p = fmod(phaseFrac, 1.0);
    if (p < 0.0) p += 1.0;
    if (p < 0.03 || p >= 0.97) return "New Moon";
    if (p < 0.22) return "Waxing Crescent";
    if (p < 0.28) return "First Quarter";
    if (p < 0.47) return "Waxing Gibbous";
    if (p < 0.53) return "Full Moon";
    if (p < 0.72) return "Waning Gibbous";
    if (p < 0.78) return "Last Quarter";
    return "Waning Crescent";
}

} // namespace

bool compute(time_t nowEpoch, double latDeg, double lonDeg, AstroData& out) {
    memset(&out, 0, sizeof(out));
    if (nowEpoch <= 0) {
        return false;
    }

    // Local calendar midnight for today & tomorrow (DST-safe via mktime)
    struct tm localTm = {};
    localtime_r(&nowEpoch, &localTm);
    localTm.tm_hour  = 0;
    localTm.tm_min   = 0;
    localTm.tm_sec   = 0;
    localTm.tm_isdst = -1;
    const time_t midnightEpoch = mktime(&localTm);

    struct tm nextDayTm = localTm;
    nextDayTm.tm_mday += 1;
    nextDayTm.tm_isdst = -1;
    const time_t nextMidnightEpoch = mktime(&nextDayTm);

    const double tzOffsetHr    = localTzOffsetHours(midnightEpoch + 12 * 3600);

    // 1. Sunrise & Sunset (NOAA Solar, with one refinement iteration at estimated rise/set)
    double srMin = 0.0, ssMin = 0.0;
    if (noaaSunMinutes(jdFromEpoch((double)midnightEpoch + 12.0 * 3600.0),
                       latDeg, lonDeg, tzOffsetHr, srMin, ssMin)) {
        double srRef = srMin, dummySet = 0.0;
        double dummyRise = 0.0, ssRef = ssMin;
        if (noaaSunMinutes(jdFromEpoch((double)midnightEpoch + srMin * 60.0),
                           latDeg, lonDeg, tzOffsetHr, srRef, dummySet)) {
            srMin = srRef;
        }
        if (noaaSunMinutes(jdFromEpoch((double)midnightEpoch + ssMin * 60.0),
                           latDeg, lonDeg, tzOffsetHr, dummyRise, ssRef)) {
            ssMin = ssRef;
        }
        out.hasSunrise   = true;
        out.hasSunset    = true;
        out.sunriseEpoch = (uint32_t)llround((double)midnightEpoch + srMin * 60.0);
        out.sunsetEpoch  = (uint32_t)llround((double)midnightEpoch + ssMin * 60.0);
    }

    // 2. Moon Phase & Illumination at `nowEpoch`
    const MoonPos mpNow = computeMoonPos(jdFromEpoch((double)nowEpoch));
    out.moonPhaseFrac = (float)mpNow.phaseFrac;
    out.moonIllumFrac = (float)mpNow.illumFrac;
    strlcpy(out.moonPhaseName, phaseNameFromFrac(mpNow.phaseFrac), sizeof(out.moonPhaseName));

    // 3. Moonrise & Moonset over today, extending into tomorrow if either skips today
    //    (lunar day is ~24h 50m, so ~once per month moonrise or moonset occurs past midnight)
    double ym = moonHorizonResidual((double)midnightEpoch, latDeg, lonDeg);
    for (int h = 1; h <= 47 && !(out.hasMoonrise && out.hasMoonset); h += 2) {
        const double y0 = moonHorizonResidual((double)midnightEpoch + h * 3600.0, latDeg, lonDeg);
        const double yp = moonHorizonResidual((double)midnightEpoch + (h + 1) * 3600.0, latDeg, lonDeg);

        const double a = 0.5 * (yp + ym) - y0;
        const double b = 0.5 * (yp - ym);
        const double c = y0;

        double roots[2];
        int numRoots = 0;

        if (fabs(a) > 1e-12) {
            const double disc = b * b - 4.0 * a * c;
            if (disc >= 0.0) {
                const double xe = -b / (2.0 * a);
                const double dx = 0.5 * sqrt(disc) / fabs(a);
                const double r1 = xe - dx;
                const double r2 = xe + dx;
                if (r1 >= -1.0 && r1 <= 1.0) roots[numRoots++] = r1;
                if (r2 >= -1.0 && r2 <= 1.0 && fabs(r2 - r1) > 1e-6) roots[numRoots++] = r2;
            }
        } else if (fabs(b) > 1e-12) {
            const double r1 = -c / b;
            if (r1 >= -1.0 && r1 <= 1.0) roots[numRoots++] = r1;
        }

        // Process roots in chronological order
        if (numRoots == 2 && roots[0] > roots[1]) {
            double tmp = roots[0];
            roots[0] = roots[1];
            roots[1] = tmp;
        }

        for (int i = 0; i < numRoots; ++i) {
            const double rt    = roots[i];
            const double slope = 2.0 * a * rt + b;
            const uint32_t ep  = (uint32_t)llround((double)midnightEpoch + (h + rt) * 3600.0);
            const bool isNextDay = ((time_t)ep >= nextMidnightEpoch);
            if (slope > 0.0 && !out.hasMoonrise) {
                out.hasMoonrise     = true;
                out.moonriseNextDay = isNextDay;
                out.moonriseEpoch   = ep;
            } else if (slope < 0.0 && !out.hasMoonset) {
                out.hasMoonset     = true;
                out.moonsetNextDay = isNextDay;
                out.moonsetEpoch   = ep;
            }
        }
        ym = yp;
    }

    out.valid = true;
    return true;
}

} // namespace AstroCalc
