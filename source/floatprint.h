// Render an immediate F64 answer with the prompt's seven significant digits.
// Normalization keeps scientific notation useful even for tiny values.
static void floatText(I64 bits) {
  union {
    I64 raw;
    double value;
  } num = {.raw = bits};
  double x = num.value;

  if (x != x) {
    puts1("NaN");
    return;
  }
  if (bits < 0) {
    RawPutChar('-');
    x = -x;
  }
  if (__builtin_isinf(x)) {
    puts1("Inf");
    return;
  }
  if (!x) {
    RawPutChar('0');
    return;
  }
  int exp = 0;
  while (x >= 10) {
    x *= 0.1;
    exp++;
  }
  while (x < 1) {
    x *= 10;
    exp--;
  }
  int sig = (int)(x * 1000000 + 0.5);
  if (sig >= 10000000) {
    sig /= 10;
    exp++;
  }
  char d[7];
  for (int i = 6; i >= 0; i--) {
    d[i] = '0' + sig % 10;
    sig /= 10;
  }
  int end = 6;
  while (end && d[end] == '0')
    end--;
  int sci = exp >= 7 || exp < -4;
  int point = sci ? 1 : exp + 1;
  if (point <= 0) {
    puts1("0.");
    for (int i = point; i < 0; i++)
      RawPutChar('0');
  }
  for (int i = 0; i <= end || i < point; i++) {
    if (i > 0 && i == point)
      RawPutChar('.');
    RawPutChar(d[i]);
  }
  if (sci) {
    RawPutChar('e');
    if (exp >= 0)
      RawPutChar('+');
    number(exp);
  }
}

static void printFloatAnswer(I64 bits) {
  puts1(" ansf=");
  floatText(bits);
}
static void fixedText(I64 bits, int places, int field) {
  double v;
  memcpy(&v, &bits, 8);
  if (!__builtin_isfinite(v) || __builtin_fabs(v) > 1e15 || places > 12) {
    floatText(bits);
    return;
  }
  int neg = bits < 0;
  if (neg)
    v = -v;
  U64 mult = 1;
  for (int i = 0; i < places; i++)
    mult *= 10;
  U64 whole = (U64)v, frac = (U64)((v - whole) * mult + 0.5);
  if (frac >= mult) {
    whole++;
    frac = 0;
  }
  int len = 1 + neg + (places > 0 ? 1 + places : 0);
  for (U64 i = whole; i >= 10; i /= 10)
    len++;
  for (int i = len; i < field; i++)
    RawPutChar(32);
  if (neg)
    RawPutChar('-');
  number(whole);
  if (places)
    RawPutChar('.');
  while (places--) {
    mult /= 10;
    RawPutChar('0' + frac / mult % 10);
  }
}
