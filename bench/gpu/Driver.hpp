#ifndef GPU_DRIVER_HPP
#define GPU_DRIVER_HPP

/*
Two small programs for two problems of Mesa d3d12 that cost a lot of time to find:
the timestamps have no precision, and shared memory is sometimes wrong on the AMD card.
	make bench-gpu ARGS="driver --gpu AMD"
*/
void	check_driver();

#endif
