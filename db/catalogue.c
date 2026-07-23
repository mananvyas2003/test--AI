#include "catalogue.h"
#include "db.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

static const double E24_MANTISSAS[24] = {
    1.0, 1.1, 1.2, 1.3, 1.5, 1.6, 1.8, 2.0, 2.2, 2.4, 2.7, 3.0,
    3.3, 3.6, 3.9, 4.3, 4.7, 5.1, 5.6, 6.2, 6.8, 7.5, 8.2, 9.1};

static const double E6_MANTISSAS[6] = {1.0, 1.5, 2.2, 3.3, 4.7, 6.8};

static const char *STANDARD_PACKAGES[3] = {"0402", "0603", "0805"};

/* --- Resistor Formatting --- */
void FormatResistanceCode(double ohms, char *out, size_t outlen) {
  char unit = 'R';
  double base = ohms;

  if (base >= 1000000.0) {
    unit = 'M';
    base /= 1000000.0;
  } else if (base >= 1000.0) {
    unit = 'K';
    base /= 1000.0;
  }

  if (base < 10.0) {
    int major = (int)base;
    int minor = (int)round((base - major) * 10.0);
    snprintf(out, outlen, "%d%c%d", major, unit, minor);
  } else {
    snprintf(out, outlen, "%d%c", (int)round(base), unit);
  }
}

void FormatResistorMpn(double ohms, const char *package, char *out,
                       size_t outlen) {
  char code[16];
  FormatResistanceCode(ohms, code, sizeof(code));
  snprintf(out, outlen, "RES-%s-%s", package, code);
}

/* --- Capacitor EIA 3-Digit Formatting --- */
void FormatCapacitanceCode(double farads, char *out, size_t outlen) {
  /* Convert Farads to Picofarads (1F = 1e12 pF) */
  double picofarads = farads * 1.0e12;

  if (picofarads < 10.0) {
    /* Under 10pF: use 'C' or 'P' decimal format e.g. 4.7pF -> 4C7 */
    int major = (int)picofarads;
    int minor = (int)round((picofarads - major) * 10.0);
    snprintf(out, outlen, "%dC%d", major, minor);
  } else {
    /* EIA 3-Digit Code: [Digit1][Digit2][Multiplier Exponent] */
    int exp = (int)floor(log10(picofarads)) - 1;
    if (exp < 0)
      exp = 0;

    int mantissa = (int)round(picofarads / pow(10.0, exp));
    if (mantissa >= 100) { /* Edge case overflow rounding */
      mantissa /= 10;
      exp++;
    }
    snprintf(out, outlen, "%02d%d", mantissa, exp);
  }
}

void FormatCapacitorMpn(double farads, const char *package, char *out,
                        size_t outlen) {
  char code[16];
  FormatCapacitanceCode(farads, code, sizeof(code));
  snprintf(out, outlen, "CAP-%s-%s", package, code);
}

/* --- Generalized Generator --- */
int GenerateSeriesParts(DB *db, PartTypes type, const double *mantissas,
                        int mantissa_count, int decade_min, int decade_max,
                        const char **packages, int package_count,
                        MpnFormatter format_mpn) {
  if (DB_BeginTransaction(db) != DB_OK) {
    fprintf(stderr,
            "[GenerateSeriesParts ERROR]: Failed to start transaction.\n");
    return 0;
  }

  int inserted = 0;
  for (int decade = decade_min; decade <= decade_max; decade++) {
    double multiplier = pow(10.0, decade);
    for (int m = 0; m < mantissa_count; m++) {
      double value = mantissas[m] * multiplier;
      for (int p = 0; p < package_count; p++) {
        char mpn[64];
        format_mpn(value, packages[p], mpn, sizeof(mpn));

        int64_t new_id = 0;
        if (DB_InsertPart(db, mpn, type, value, packages[p], &new_id) ==
            DB_OK) {
          inserted++;
        }
      }
    }
  }

  DB_CommitTransaction(db);
  return inserted;
}

int GenerateE24Resistors(DB *db) {
  /* 1 ohm (10^0) to 91M ohm (10^7) */
  return GenerateSeriesParts(db, PART_RESISTOR, E24_MANTISSAS, 24, 0, 7,
                             STANDARD_PACKAGES, 3, FormatResistorMpn);
}

int GenerateE6Capacitors(DB *db) {
  /* 1pF (1e-12) to 68 uF (6.8e-5 -> decade -5 with 6.8 mantissa) */
  return GenerateSeriesParts(db, PART_CAPACITOR, E6_MANTISSAS, 6, -12, -5,
                             STANDARD_PACKAGES, 3, FormatCapacitorMpn);
}

DBResult SeedFabRules(DB *db) {
  int64_t id = 0;
  return DB_InsertFabRule(db, "JLCPCB-2Layer", 2, 0.127, 0.127, 0.3, 0.15, &id);
}
