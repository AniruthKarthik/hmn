#include <string>
using namespace std;
class Solution {
public:
  string decryptMessage(string s) {
    int covered = 0;
    int cur = 0;
    int n = s.length();
    string ans = "";

    while (covered <= n) {
      while (s[cur] != '#') {
        cur++;
      }
      int h = cur;
      cur++;
      int k = 0;
      while (cur < n && s[cur] != ' ') {
        k = (k * 10 + (s[cur] - '0')) % 26;
        cur++;
      }
      while (covered < h) {
        ans += 'a' + ((s[covered] - 'a' - k) % 26 + 26) % 26;
        covered++;
      }
      cur++;
      covered = cur;
      if (cur < n) {
        ans += " ";
      }
    }

    return ans;
  }
};
