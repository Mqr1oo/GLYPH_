// glyph_orbit_core.h - where a satellite is, from its orbital elements. Pure:
// no Arduino, so the native tests (test/test_main.cpp) run exactly this code.
//
// Mean elements (the ones in a TLE), moved on by the Earth's flattening (J2)
// and by drag, with J2's largest wobbles put back. Against SGP4, on the low
// orbits GLYPH follows, it stays within 25 km for a week: pass times are right
// to about 5 s, 16 s at worst, which is all a pass list and a sky plot need.
#pragma once

#include <math.h>
#include <stdint.h>

struct OrbitElements {
    double epoch;       // Unix seconds
    double incl, raan, ecc, argp, ma;      // degrees, ecc as is
    double n;           // revolutions a day
    double ndot;        // half its change, rev/day^2, as the TLE prints it
};

struct OrbitLook {
    float az, el;       // degrees
    float rangeKm;
    float lat, lon;     // the point below it
};

static const double ORB_PI = 3.14159265358979323846;
static const double ORB_RAD = ORB_PI / 180.0;
static const double ORB_MU = 398600.8;       // the WGS-72 figures TLEs are made with
static const double ORB_RE = 6378.135;
static const double ORB_J2 = 1.082616e-3;

inline double orbWrap(double a) { a = fmod(a, 2 * ORB_PI); return a < 0 ? a + 2 * ORB_PI : a; }

// Greenwich sidereal angle, radians.
inline double orbGmst(double unixTime) {
    const double d = unixTime / 86400.0 - 10957.5;       // days since J2000
    return orbWrap((280.46061837 + 360.98564736629 * d) * ORB_RAD);
}

inline bool orbValid(const OrbitElements &e) {
    return e.epoch > 1.6e9 && e.n > 10.0 && e.n < 17.0 && e.ecc >= 0 && e.ecc < 0.1
        && e.incl >= 0 && e.incl <= 180;
}

// Position in km, turning with the Earth (x through Greenwich).
inline void orbPosition(const OrbitElements &e, double t, double p[3]) {
    const double dt = t - e.epoch, day = dt / 86400.0;
    const double i = e.incl * ORB_RAD, ci = cos(i), si = sin(i), ec = e.ecc;
    const double nk = e.n * 2 * ORB_PI / 86400.0;
    // The TLE's mean motion is Kozai's; the axis comes from Brouwer's.
    const double a1 = cbrt(ORB_MU / (nk * nk)), beta2 = 1 - ec * ec;
    const double k = 0.75 * ORB_J2 * (ORB_RE / a1) * (ORB_RE / a1) * (3 * ci * ci - 1) / (beta2 * sqrt(beta2));
    const double a0 = a1 * (1 - k / 3 - k * k - 134.0 / 81 * k * k * k);
    const double k0 = k * (a1 / a0) * (a1 / a0);
    const double n0 = nk / (1 + k0);
    const double a = cbrt(ORB_MU / (n0 * n0)) * (1 - 4.0 / 3 * e.ndot * day / e.n);
    const double pr = ORB_RE / (a * beta2), q = 1.5 * ORB_J2 * pr * pr * n0;

    const double raan = e.raan * ORB_RAD - q * ci * dt;
    const double argp = e.argp * ORB_RAD + q * (2 - 2.5 * si * si) * dt;
    const double M = orbWrap(e.ma * ORB_RAD + nk * dt + 2 * ORB_PI * e.ndot * day * day);

    double E = M;
    for (int it = 0; it < 6; it++) E -= (E - ec * sin(E) - M) / (1 - ec * cos(E));
    double r = a * (1 - ec * cos(E));
    double u = argp + atan2(sqrt(beta2) * sin(E), cos(E) - ec);

    // J2's short-period wobble, as in SGP4.
    const double h = 0.5 * ORB_J2 * pr * pr, c2u = cos(2 * u), s2u = sin(2 * u);
    const double con41 = 3 * ci * ci - 1, x1mth2 = 1 - ci * ci, x7thm1 = 7 * ci * ci - 1;
    r = r * (1 - 1.5 * h * con41) + 0.5 * h * a * beta2 * x1mth2 * c2u;
    u -= 0.25 * h * x7thm1 * s2u;
    const double node = raan + 1.5 * h * ci * s2u;
    const double inc = i + 1.5 * h * ci * si * c2u;

    const double cn = cos(node), sn = sin(node), cu = cos(u), su = sin(u), cinc = cos(inc);
    const double x = r * (cu * cn - su * cinc * sn), y = r * (cu * sn + su * cinc * cn);
    const double g = orbGmst(t), cg = cos(g), sg = sin(g);
    p[0] = x * cg + y * sg;
    p[1] = -x * sg + y * cg;
    p[2] = r * su * sin(inc);
}

inline OrbitLook orbLook(const OrbitElements &e, double t, double lat, double lon) {
    double s[3];
    orbPosition(e, t, s);
    const double la = lat * ORB_RAD, lo = lon * ORB_RAD;
    const double f = 1 / 298.26, e2 = f * (2 - f), N = ORB_RE / sqrt(1 - e2 * sin(la) * sin(la));
    const double d[3] = { s[0] - N * cos(la) * cos(lo), s[1] - N * cos(la) * sin(lo), s[2] - N * (1 - e2) * sin(la) };
    const double south = sin(la) * cos(lo) * d[0] + sin(la) * sin(lo) * d[1] - cos(la) * d[2];
    const double east = -sin(lo) * d[0] + cos(lo) * d[1];
    const double up = cos(la) * cos(lo) * d[0] + cos(la) * sin(lo) * d[1] + sin(la) * d[2];
    const double range = sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    OrbitLook o;
    o.rangeKm = (float)range;
    o.el = (float)(asin(up / range) / ORB_RAD);
    o.az = (float)(orbWrap(atan2(east, -south)) / ORB_RAD);
    o.lat = (float)(atan2(s[2], sqrt(s[0] * s[0] + s[1] * s[1]) * (1 - e2)) / ORB_RAD);
    o.lon = (float)(atan2(s[1], s[0]) / ORB_RAD);
    return o;
}

// How much the frequency is off, Hz, at t (positive while it comes closer).
inline double orbDoppler(const OrbitElements &e, double t, double lat, double lon, double hz) {
    const double v = (orbLook(e, t + 1, lat, lon).rangeKm - orbLook(e, t - 1, lat, lon).rangeKm) / 2;
    return -v / 299792.458 * hz;
}

struct OrbitPass {
    double start = 0, top = 0, end = 0;     // Unix seconds
    float maxEl = 0, azStart = 0, azEnd = 0;
};

// The next pass above minEl that ends after `from`, within `hours`; false when
// there is none. A pass already under way counts, with its real start.
inline bool orbNextPass(const OrbitElements &e, double from, double hours, double lat, double lon,
                        float minEl, OrbitPass &p) {
    auto el = [&](double t) { return orbLook(e, t, lat, lon).el; };
    auto cross = [&](double a, double b) {          // where el passes minEl between a and b
        const bool up = el(b) > minEl;
        for (int i = 0; i < 9; i++) { const double m = (a + b) / 2; if ((el(m) > minEl) == up) b = m; else a = m; }
        return (a + b) / 2;
    };
    double t = from;
    const double step = 30, limit = from + hours * 3600;
    if (el(t) > minEl) { while (el(t) > minEl && from - t < 1800) t -= step; }
    else {
        while (t < limit && el(t + step) <= minEl) t += el(t) < -25 ? 6 * step : step;
        if (t >= limit) return false;
    }
    p.start = cross(t, t + step);
    double u = t + step;
    while (el(u) > minEl && u - p.start < 1800) u += step;
    p.end = cross(u - step, u);
    double a = p.start, b = p.end;
    for (int i = 0; i < 14; i++) {
        const double m1 = a + (b - a) / 3, m2 = b - (b - a) / 3;
        if (el(m1) < el(m2)) a = m1; else b = m2;
    }
    p.top = (a + b) / 2;
    p.maxEl = el(p.top);
    p.azStart = orbLook(e, p.start, lat, lon).az;
    p.azEnd = orbLook(e, p.end, lat, lon).az;
    return true;
}
