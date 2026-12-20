#include <algorithm>
#include <vector>
using namespace std;
class Solution
{
  public:
	int findMin ( vector< int > &nums )
	{
		int n = nums.size ();
		int lo = 0;
		int hi = n - 1;

		while ( lo < hi )
		{
			int mid = lo + ( hi - lo ) / 2;
			if ( lo == mid || hi == mid )
				return min ( nums[ lo ], nums[ hi ] );
			if ( nums[ hi ] < nums[ mid ] )
			{

				lo = mid;
			}
			else
			{
				hi = mid;
			}
		}

		return nums[ lo ];
	}
};
