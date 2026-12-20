class Solution {
public:
  bool isUgly(int n) {
    if (n < 1)
      return false;
    bool poss = true;
    while (poss) {
      poss = false;
      if (n % 2 == 0) {
        n = n / 2;
        poss = true;
      } else if (n % 3 == 0) {
        n = n / 3;
        poss = true;
      } else if (n % 5 == 0) {
        n = n / 5;
        poss = true;
      }
    }

    if (n == 1)
      return true;
    else
      return false;
  }
};
