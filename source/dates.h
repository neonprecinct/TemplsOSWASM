typedef unsigned short U16;
typedef union {
  U64 raw;
  struct {
    U32 time, date;
  };
} CDate;
typedef struct {
  I64 day_of_week, year, mon, day_of_mon, hour, min, sec, sec100, sec10000;
} CDateStruct;
#define CDATE_YEAR_DAYS_INT 36524225
#define CDATE_BASE_DAY_OF_WEEK 0
static I64 ModU64(I64 *k, I64 n) {
  I64 r = *k % n;
  *k /= n;
  return r;
}
#include "date.inc"
static void dirDate(U64 raw) {
  if (!raw) {
    puts1("           ");
    return;
  }
  CDateStruct ds;
  Date2Struct(&ds, (CDate){.raw = raw});
  char buf[] = "00/00 00:00";
  digits(buf, ds.mon, 2, 10);
  digits(buf + 3, ds.day_of_mon, 2, 10);
  digits(buf + 6, ds.hour, 2, 10);
  digits(buf + 9, ds.min, 2, 10);
  puts1(buf);
}
