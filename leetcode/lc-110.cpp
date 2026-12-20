#include <algorithm>
#include <cstdlib>
struct TreeNode {
  int val;
  TreeNode *left;
  TreeNode *right;
  TreeNode() : val(0), left(nullptr), right(nullptr) {}
  TreeNode(int x) : val(x), left(nullptr), right(nullptr) {}
  TreeNode(int x, TreeNode *left, TreeNode *right)
      : val(x), left(left), right(right) {}
};

class Solution {
public:
  bool valid = true;
  int dfs(TreeNode *root, int d) {
    if (!root)
      return d;

    int left;
    int right;
    left = dfs(root->left, d + 1);
    right = dfs(root->right, d + 1);

    // std::cout << root->val << " (" << left << " , " << right << ")"<<
    // std::endl;

    if (std::abs(left - right) > 1)
      valid = false;

    return std::max(left, right);
  }
  bool isBalanced(TreeNode *root) {
    if (!root) {
      return true;
    }

    int maxdepth = dfs(root, 0);

    if (valid)
      return true;
    else
      return false;
    ;
  }
};
