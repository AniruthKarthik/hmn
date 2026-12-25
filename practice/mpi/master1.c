#include <mpi.h>
#include <stdio.h>

int main ( int argc, char *argv[] )
{
	int rank, size, namelen;
	char processor[ MPI_MAX_PROCESSOR_NAME ];

	MPI_Init ( &argc, &argv );
	MPI_Comm_rank ( MPI_COMM_WORLD, &rank );
	MPI_Comm_size ( MPI_COMM_WORLD, &size );
	MPI_Get_processor_name ( processor, &namelen );

	if ( size != 5 )
	{
		if ( rank == 0 )
			printf ( "Exactly 5 processes required.\n" );
		MPI_Finalize ();
		return 1;
	}

	// PART 1: PROCESSOR INFO
	printf ( "Hello from processor %s, rank %d out of %d\n", processor, rank,
	         size );

	// PART 2: POINT-TO-POINT SEND & RECEIVE WITH TAGS
	char name[ 50 ], dept[ 50 ];
	int student_data[ 2 ];

	if ( rank == 0 )
	{
		printf ( "\n[Part 2] Enter name and department: " );
		scanf ( "%49s %49s", name, dept );
		printf ( "Enter roll number and attendance: " );
		scanf ( "%d %d", &student_data[ 0 ], &student_data[ 1 ] );

		MPI_Send ( name, 50, MPI_CHAR, 1, 0, MPI_COMM_WORLD );
		MPI_Send ( dept, 50, MPI_CHAR, 1, 1, MPI_COMM_WORLD );
		MPI_Send ( student_data, 2, MPI_INT, 1, 2, MPI_COMM_WORLD );
	}
	else if ( rank == 1 )
	{
		MPI_Recv ( name, 50, MPI_CHAR, 0, 0, MPI_COMM_WORLD,
		           MPI_STATUS_IGNORE );
		MPI_Recv ( dept, 50, MPI_CHAR, 0, 1, MPI_COMM_WORLD,
		           MPI_STATUS_IGNORE );
		MPI_Recv ( student_data, 2, MPI_INT, 0, 2, MPI_COMM_WORLD,
		           MPI_STATUS_IGNORE );

		printf ( "\n[Part 2] Student Details on Rank 1:\n" );
		printf ( "Name: %s | Dept: %s | Roll: %d | Attendance: %d%%\n", name,
		         dept, student_data[ 0 ], student_data[ 1 ] );
	}

	// PART 3: BROADCAST & GATHER
	int marks[ 5 ];
	float local_stat = 0.0f, all_stats[ 5 ];

	if ( rank == 0 )
	{
		printf ( "\n[Part 3] Enter 5 subject marks: " );
		for ( int i = 0; i < 5; i++ )
			scanf ( "%d", &marks[ i ] );
	}

	MPI_Bcast ( marks, 5, MPI_INT, 0, MPI_COMM_WORLD );

	if ( rank == 1 ) // Total
	{
		for ( int i = 0; i < 5; i++ )
			local_stat += marks[ i ];
	}
	else if ( rank == 2 ) // Average
	{
		for ( int i = 0; i < 5; i++ )
			local_stat += marks[ i ];
		local_stat /= 5.0f;
	}
	else if ( rank == 3 ) // Maximum
	{
		local_stat = ( float ) marks[ 0 ];
		for ( int i = 1; i < 5; i++ )
			if ( marks[ i ] > local_stat )
				local_stat = ( float ) marks[ i ];
	}
	else if ( rank == 4 ) // Minimum
	{
		local_stat = ( float ) marks[ 0 ];
		for ( int i = 1; i < 5; i++ )
			if ( marks[ i ] < local_stat )
				local_stat = ( float ) marks[ i ];
	}

	MPI_Gather ( &local_stat, 1, MPI_FLOAT, all_stats, 1, MPI_FLOAT, 0,
	             MPI_COMM_WORLD );

	if ( rank == 0 )
	{
		printf ( "[Part 3] Total: %.2f | Avg: %.2f | Max: %.2f | Min: %.2f\n",
		         all_stats[ 1 ], all_stats[ 2 ], all_stats[ 3 ],
		         all_stats[ 4 ] );
	}

	// PART 4: MASTER-WORKER ARITHMETIC USING POINTER ARITHMETIC
	if ( rank == 0 )
	{
		double a, b, res[ 4 ] = { 0 };
		printf ( "\n[Part 4] Enter two numbers (double) for parallel calc: " );
		scanf ( "%lf %lf", &a, &b );

		for ( int i = 1; i <= 4; i++ )
		{
			MPI_Send ( &a, 1, MPI_DOUBLE, i, 10, MPI_COMM_WORLD );
			MPI_Send ( &b, 1, MPI_DOUBLE, i, 11, MPI_COMM_WORLD );
		}

		// Using pointer arithmetic (res + i is identical to &res[i])
		MPI_Recv ( res, 1, MPI_DOUBLE, 1, 12, MPI_COMM_WORLD,
		           MPI_STATUS_IGNORE );
		MPI_Recv ( res + 1, 1, MPI_DOUBLE, 2, 13, MPI_COMM_WORLD,
		           MPI_STATUS_IGNORE );
		MPI_Recv ( res + 2, 1, MPI_DOUBLE, 3, 14, MPI_COMM_WORLD,
		           MPI_STATUS_IGNORE );
		MPI_Recv ( res + 3, 1, MPI_DOUBLE, 4, 15, MPI_COMM_WORLD,
		           MPI_STATUS_IGNORE );

		printf ( "[Part 4] Sum: %.2f | Diff: %.2f | Prod: %.2f | ", res[ 0 ],
		         res[ 1 ], res[ 2 ] );
		if ( b == 0.0 )
			printf ( "Div: undefined (division by zero)\n" );
		else
			printf ( "Div: %.2f\n", res[ 3 ] );
	}
	else
	{
		double A, B, out = 0.0;
		MPI_Recv ( &A, 1, MPI_DOUBLE, 0, 10, MPI_COMM_WORLD,
		           MPI_STATUS_IGNORE );
		MPI_Recv ( &B, 1, MPI_DOUBLE, 0, 11, MPI_COMM_WORLD,
		           MPI_STATUS_IGNORE );

		if ( rank == 1 )
		{
			out = A + B;
			MPI_Send ( &out, 1, MPI_DOUBLE, 0, 12, MPI_COMM_WORLD );
		}
		else if ( rank == 2 )
		{
			out = A - B;
			MPI_Send ( &out, 1, MPI_DOUBLE, 0, 13, MPI_COMM_WORLD );
		}
		else if ( rank == 3 )
		{
			out = A * B;
			MPI_Send ( &out, 1, MPI_DOUBLE, 0, 14, MPI_COMM_WORLD );
		}
		else if ( rank == 4 )
		{
			out = ( B != 0.0 ) ? ( A / B ) : 0.0;
			MPI_Send ( &out, 1, MPI_DOUBLE, 0, 15, MPI_COMM_WORLD );
		}
	}

	// PART 5A: SCATTER
	int arr[ 15 ], recv[ 5 ], sums[ 5 ];
	int local_sum = 0, total = 0;

	if ( rank == 0 )
	{
		printf ( "\n[Part 5A] Enter 10 integers for Scatter: " );
		for ( int i = 0; i < 10; i++ )
			scanf ( "%d", &arr[ i ] );
	}

	MPI_Scatter ( arr, 2, MPI_INT, recv, 2, MPI_INT, 0, MPI_COMM_WORLD );
	local_sum = recv[ 0 ] + recv[ 1 ];
	printf ( "Rank %d Scatter received %d %d -> Sum = %d\n", rank, recv[ 0 ],
	         recv[ 1 ], local_sum );

	MPI_Gather ( &local_sum, 1, MPI_INT, sums, 1, MPI_INT, 0, MPI_COMM_WORLD );
	if ( rank == 0 )
	{
		total = 0;
		for ( int i = 0; i < 5; i++ )
			total += sums[ i ];
		printf ( "[Part 5A] Scatter Total: %d\n", total );
	}

	// PART 5B: SCATTERV
	int sendcounts[ 5 ] = { 1, 2, 3, 4, 5 };
	int displs[ 5 ] = { 0, 1, 3, 6, 10 };

	if ( rank == 0 )
	{
		printf ( "\n[Part 5B] Enter 15 integers for Scatterv: " );
		for ( int i = 0; i < 15; i++ )
			scanf ( "%d", &arr[ i ] );
	}

	MPI_Scatterv ( arr, sendcounts, displs, MPI_INT, recv, rank + 1, MPI_INT, 0,
	               MPI_COMM_WORLD );

	local_sum = 0;
	for ( int i = 0; i < rank + 1; i++ )
		local_sum += recv[ i ];
	printf ( "Rank %d Scatterv Sum = %d\n", rank, local_sum );

	MPI_Gather ( &local_sum, 1, MPI_INT, sums, 1, MPI_INT, 0, MPI_COMM_WORLD );
	if ( rank == 0 )
	{
		total = 0;
		for ( int i = 0; i < 5; i++ )
			total += sums[ i ];
		printf ( "[Part 5B] Scatterv Total: %d\n", total );
	}

	// PART 6: MULTI-SERVER RPC ROUTED VIA MPI_GATHER
	int request[ 3 ] = { 0, 0, 0 };
	float rpc_result = 0.0f, rpc_results[ 5 ] = { 0 };

	if ( rank == 0 )
	{
		printf ( "\n[Part 6] RPC Menu:\n1. Add\n2. Subtract\n3. Multiply\n4. "
		         "Divide\n" );
		printf ( "Enter operation and two integers: " );
		for ( int i = 0; i < 3; i++ )
			scanf ( "%d", &request[ i ] );

		MPI_Send ( request, 3, MPI_INT, 1, 20, MPI_COMM_WORLD );
		MPI_Send ( request, 3, MPI_INT, 2, 20, MPI_COMM_WORLD );
	}
	else if ( rank == 1 || rank == 2 )
	{
		MPI_Recv ( request, 3, MPI_INT, 0, 20, MPI_COMM_WORLD,
		           MPI_STATUS_IGNORE );
		int op = request[ 0 ], x = request[ 1 ], y = request[ 2 ];

		if ( rank == 1 )
		{
			if ( op == 1 )
				rpc_result = ( float ) ( x + y );
			else if ( op == 2 )
				rpc_result = ( float ) ( x - y );
		}
		else if ( rank == 2 )
		{
			if ( op == 3 )
				rpc_result = ( float ) ( x * y );
			else if ( op == 4 && y != 0 )
				rpc_result = ( float ) x / y;
		}
	}

	MPI_Gather ( &rpc_result, 1, MPI_FLOAT, rpc_results, 1, MPI_FLOAT, 0,
	             MPI_COMM_WORLD );

	if ( rank == 0 )
	{
		if ( request[ 0 ] < 1 || request[ 0 ] > 4 )
			printf ( "[Part 6] Invalid operation.\n" );
		else if ( request[ 0 ] == 4 && request[ 2 ] == 0 )
			printf ( "[Part 6] Division by zero.\n" );
		else if ( request[ 0 ] == 1 || request[ 0 ] == 2 )
			printf ( "[Part 6] RPC Result (from Server Rank 1): %.2f\n",
			         rpc_results[ 1 ] );
		else
			printf ( "[Part 6] RPC Result (from Server Rank 2): %.2f\n",
			         rpc_results[ 2 ] );
	}

	MPI_Finalize ();
	return 0;
}
