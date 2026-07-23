#pragma once
#include "db.h"
#include <stddef.h>

typedef void (*MpnFormatter)(double value, const char *package, char *out,
                             size_t outlen);

int GenerateSeriesParts(DB *db, PartTypes type, const double *mantissas,
                        int mantissa_count, int decade_min, int decade_max,
                        const char **package, int package_count,
                        MpnFormatter format_mpn);

int GenerateE24Resistors(DB *db);
DBResult SeedFabRules(DB *db);
void FormatResistanceCode(double ohms, char *out, size_t outlen);
void FormatResistorMpn(double ohms, const char *package, char *out,
                       size_t outlen);

void FormatCpacitanceCode(double farads, char *out, size_t outlen);
void FormatCpacitorMpn(double farads, const char *package, char *out,
                       size_t outlen);
int GenerateE6Capacitors(DB *db);
