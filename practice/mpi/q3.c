#include <mpi.h>
#include <stdio.h>

int main ( int argc, char *argv[] )
{
	int size, rank;

	MPI_Init ( &argc, &argv );
	MPI_Comm_rank ( MPI_COMM_WORLD, &rank );
	MPI_Comm_size ( MPI_COMM_WORLD, &size );

	if ( size != 4 )
	{
		if ( rank == 0 )
		{
			printf ( "\n exactly 4 processes required\n" );
		}
		MPI_Finalize ();
		return 1;
	}

	int safetemp;
	if ( rank == 0 )
	{
		printf ( "\nenter max safe temp\n" );
		scanf ( "%d", &safetemp );
	}

	MPI_Bcast ( &safetemp, 1, MPI_INT, 0, MPI_COMM_WORLD );

	int houses[ 8 ] = { 0 };

	if ( rank == 0 )
	{
		printf ( "\n enter 8 temps\n" );
		for ( int i = 0; i < 8; i++ )
		{
			scanf ( "%d", &houses[ i ] );
		}
	}
	int localtemp[ 2 ];

	MPI_Scatter ( houses, 2, MPI_INT, localtemp, 2, MPI_INT, 0,
	              MPI_COMM_WORLD );

	int localerts = 0;
	for ( int i = 0; i < 2; i++ )
	{
		if ( localtemp[ i ] > safetemp )
			localerts++;
	}

	int alerts[ 4 ];
	MPI_Gather ( &localerts, 1, MPI_INT, alerts, 1, MPI_INT, 0,
	             MPI_COMM_WORLD );

	if ( rank == 0 )
	{
		int tota = 0;
		for ( int i = 0; i < 4; i++ )
		{
			tota += alerts[ i ];
		}

		printf ( "\ntotal overheating alerts: %d\n", tota );
	}

	int palts[ 10 ];
	int sendcounts[ 4 ] = { 1, 2, 3, 4 };
	int displs[ 4 ] = { 0, 1, 3, 6 };

	int localplts[ 4 ];

	if ( rank == 0 )
	{
		printf ( "\nenter 10 pallet qts\n" );
		{
			for ( int i = 0; i < 10; i++ )
			{
				scanf ( "%d", &palts[ i ] );
			}
		}
	}

	MPI_Scatterv ( palts, sendcounts, displs, MPI_INT, localplts,
	               sendcounts[ rank ], MPI_INT, 0, MPI_COMM_WORLD );

	int locals = 0;
	for ( int i = 0; i < sendcounts[ rank ]; i++ )
	{
		locals += localplts[ i ];
	}

	printf ( "\nrank: %d -> local pallet sum: %d\n", rank, locals );

	int allsums[ 4 ];
	MPI_Gather ( &locals, 1, MPI_INT, allsums, 1, MPI_INT, 0, MPI_COMM_WORLD );

	if ( rank == 0 )
	{
		int gtot = 0;
		for ( int i = 0; i < 4; i++ )
		{
			gtot += allsums[ i ];
		}

		printf ( "grand total items: %d\n", gtot );
	}

	MPI_Finalize ();
	return 0;
}
