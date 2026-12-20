#include <vector>
using namespace std;
class Solution {
public:
  void permute(vector<int> &nums, int start, vector<vector<int>> &result) {
    if (start == nums.size()) {
      result.push_back(nums);
      return;
    }
    for (int i = start; i < nums.size(); i++) {
      swap(nums[start], nums[i]);
      permute(nums, start + 1, result);
      swap(nums[start], nums[i]); // undo the swap
    }
  }
  vector<int> rearrangeArray(vector<int> &nums, long long k) {
    vector<vector<int>> vecs;
    permute(nums, 0, vecs);

    for (vector<int> v : vecs) {
      bool poss = false;
      long long sum = 0;
      for (int i : v) {
        sum += i;
        if (sum == k)
          poss = true;
      }
      if (!poss) {
        return v;
      }
    }

    return {};
  }
};
