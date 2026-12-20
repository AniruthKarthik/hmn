#include <set>
#include <vector>
using namespace std;
class Solution {
public:
  set<vector<int>> sol;
  vector<int> temp;

  void dfs(int i, int limit, int target) {
    if (target == 0 && limit == 0) {
      sol.insert(temp);
      return;
    }

    if (target < 0 || limit < 0 || i > 9)
      return;

    temp.push_back(i);
    dfs(i + 1, limit - 1, target - i);
    if (!temp.empty()) {
      temp.pop_back();
    }
    dfs(i + 1, limit, target);
  }
  vector<vector<int>> combinationSum3(int k, int n) {
    if (n < k)
      return {};
    dfs(1, k, n);
    vector<vector<int>> ans;
    for (auto v : sol) {
      ans.push_back(v);
    }

    return ans;
  }
};
