#include <algorithm>
#include <iostream>
using namespace std;

class Solution {
public:
  int candyDistribution(int numAdults, int numChildren) {
    int sol = 0;

    numChildren++;

    while (numChildren > 0) {
      // cout << numAdults << "  " << numChildren << endl;
      if (numChildren <= 8 + max(0, 4 - numAdults)) {
        break;
      } else if (numAdults <= 4) {
        numChildren = max(0, numChildren - (12 - numAdults));
        numAdults = 0;
      } else if (numChildren <= 8) {
        numAdults = max(0, numAdults - 4 - numChildren);
        numChildren = 0;
      } else {
        numChildren -= 8;
        numAdults -= 4;
      }
      sol += 5;
    }

    return sol;
  }
};

int main() {
  Solution s;
  std::cout << s.candyDistribution(6, 16);
  return 0;
}
