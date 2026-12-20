#include <vector>
using namespace std;
class Solution {
public:
  vector<int> dp;
  int dfs(vector<int> &nums, int target) {
    if (!target)
      return 1;
    if (dp[target] != -1)
      return dp[target];

    int c = 0;

    for (int x : nums) {
      if (target >= x) {
        c += dfs(nums, target - x);
      }
    }

    return dp[target] = c;
  }

  int combinationSum4(vector<int> &nums, int target) {
    dp.assign(target + 1, -1);
    return dfs(nums, target);
  }
};
