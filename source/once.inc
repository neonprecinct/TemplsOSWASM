static int YorN(int ch){    if (ch=='Y') {
      printColor(2,"YES\n");
      return TRUE;
    } else if (ch=='N') {
      printColor(2,"NO\n");
      return FALSE;
    }
 return -1;}