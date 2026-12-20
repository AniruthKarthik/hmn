#include <algorithm>
#include <vector>
using namespace std;

class Solution {
public:
  vector<int> temp;
  vector<vector<int>> sol;

  void dfs(vector<int> &nums, int target, int i, int n) {
    if (target == 0) {
      sol.push_back(temp);
      return;
    }
    if (i == n || target < 0)
      return;

    temp.push_back(nums[i]);

    dfs(nums, target - nums[i], i + 1, n);

    if (!temp.empty()) {
      temp.pop_back();
    }
    while (i + 1 < n && nums[i] == nums[i + 1]) {
      i++;
    }

    dfs(nums, target, i + 1, n);
  }

  vector<vector<int>> combinationSum2(vector<int> &candidates, int target) {
    int n = candidates.size();
    sort(candidates.begin(), candidates.end());
    if (!n)
      return {};

    dfs(candidates, target, 0, n);

    return sol;
  }
};
