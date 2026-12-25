#include <mpi.h>
#include <stdio.h>

int isPrime ( int n )
{
	if ( n < 2 )
		return 0;

	for ( int i = 2; i <= n / i; i++ )
	{
		if ( n % i == 0 )
			return 0;
	}

	return 1;
}

int main ( int argc, char *argv[] )
{
	int rank, size;
	int proclen;
	char processor[ MPI_MAX_PROCESSOR_NAME ];

	MPI_Init ( &argc, &argv );
	MPI_Comm_rank ( MPI_COMM_WORLD, &rank );
	MPI_Comm_size ( MPI_COMM_WORLD, &size );
	MPI_Get_processor_name ( processor, &proclen );

	if ( size != 3 )
	{
		if ( rank == 0 )
		{
			printf ( "exactly 3 processes required\n" );
		}
		MPI_Finalize ();
		return 1;
	}

	int arr[ 6 ] = { 0 };
	int local[ 2 ];
	if ( rank == 0 )
	{
		printf ( "\nenter 4 numbers: \n" );
		for ( int i = 2; i < 6; i++ )
		{
			scanf ( "%d", &arr[ i ] );
		}
	}
	MPI_Scatter ( arr, 2, MPI_INT, local, 2, MPI_INT, 0, MPI_COMM_WORLD );

	if ( rank == 1 )
	{
		int sum = 0;
		for ( int i = local[ 0 ]; i <= local[ 1 ]; i++ )
		{
			sum += i;
		}

		MPI_Send ( &sum, 1, MPI_INT, 0, 0, MPI_COMM_WORLD );
	}

	else if ( rank == 2 )
	{
		int count = 0;
		int primes[ 1000 ];

		for ( int i = local[ 0 ]; i <= local[ 1 ]; i++ )
		{
			if ( isPrime ( i ) )
			{
				primes[ count++ ] = i;
			}
		}

		MPI_Send ( &count, 1, MPI_INT, 0, 0, MPI_COMM_WORLD );
		MPI_Send ( primes, count, MPI_INT, 0, 1, MPI_COMM_WORLD );
	}

	if ( rank == 0 )
	{
		int sum = 0;
		int count = 0;
		int primes[ 1000 ];

		MPI_Recv ( &sum, 1, MPI_INT, 1, 0, MPI_COMM_WORLD, MPI_STATUS_IGNORE );
		MPI_Recv ( &count, 1, MPI_INT, 2, 0, MPI_COMM_WORLD,
		           MPI_STATUS_IGNORE );
		MPI_Recv ( primes, count, MPI_INT, 2, 1, MPI_COMM_WORLD,
		           MPI_STATUS_IGNORE );

		printf ( "\nsum: %d , count: %d\n", sum, count );

		printf ( "\nPRIMES:\n" );
		for ( int i = 0; i < count; i++ )
		{
			printf ( "%d ", primes[ i ] );
		}
	}

	MPI_Finalize ();
	return 0;
}
