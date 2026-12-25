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
			printf ( "\nexactly 4 processes required\n" );
		}
		MPI_Finalize ();
		return 1;
	}

	if ( rank == 0 || rank == 1 || rank == 2 )
	{
		int acno;
		int amnt;

		printf ( "\nenter acno and amnt\n" );
		scanf ( "%d %d", &acno, &amnt );

		MPI_Send ( &acno, 1, MPI_INT, 3, 1, MPI_COMM_WORLD );
		MPI_Send ( &amnt, 1, MPI_INT, 3, 2, MPI_COMM_WORLD );
	}

	if ( rank == 3 )
	{
		int maxamnt[ 3 ] = { 100, 1000, 10000 };
		int acno;
		int amnt;

		for ( int i = 0; i < 3; i++ )
		{
			MPI_Recv ( &acno, 1, MPI_INT, i, 1, MPI_COMM_WORLD,
			           MPI_STATUS_IGNORE );
			MPI_Recv ( &amnt, 1, MPI_INT, i, 2, MPI_COMM_WORLD,
			           MPI_STATUS_IGNORE );

			if ( amnt > maxamnt[ i ] )
			{
				printf ( "\nINVALID: bank %d accno: %d amnt: %d\n", i, acno,
				         amnt );
			}
			else
			{

				printf ( "\nVALID: bank %d accno: %d amnt: %d\n", i, acno,
				         amnt );
			}
		}
	}

	MPI_Finalize ();
	return 0;
}
