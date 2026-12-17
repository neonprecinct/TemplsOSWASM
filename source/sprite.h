static char *colorName(int n) {
  static char *names[] = {"BLACK", "BLUE",     "GREEN",  "CYAN",   "RED",     "PURPLE",
                          "BROWN", "LTGRAY",   "DKGRAY", "LTBLUE", "LTGREEN", "LTCYAN",
                          "LTRED", "LTPURPLE", "YELLOW", "WHITE"};
  return names[n & 15];
}
