#include <algorithm>
#include <vector>

class Solution
{
  public:
	bool verify ( std::vector< int > &piles, int h, int n, int x )
	{

		int ans = 0;

		for ( int i : piles )
		{
			if ( x > i )
				ans++;
			else
			{
				ans += ( i + x - 1 ) / x;
			}

			if ( ans > h )
				return false;
		}
		return true;
	}
	int minEatingSpeed ( std::vector< int > &piles, int h )
	{
		int n = piles.size ();

		int lo = 1;
		int hi = 0;

		for ( int i : piles )
		{
			hi = std::max ( hi, i );
		}

		while ( lo < hi )
		{
			int mid = lo + ( hi - lo ) / 2;
			if ( verify ( piles, h, n, mid ) )
			{
				hi = mid;
			}
			else
			{
				lo = mid + 1;
			}
		}

		return lo;
	}
};
