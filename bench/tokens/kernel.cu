#include <stdio.h>
#include <cuda_runtime.h>
__global__ void sq(float *p, int n) { int i = blockIdx.x * blockDim.x + threadIdx.x; if (i < n) p[i] = p[i] * p[i]; }
int main(void) {
    int n = 1000;
    float *p;
    cudaMallocManaged((void **)&p, n * sizeof(float), 1);
    for (int i = 0; i < n; i++) p[i] = i;
    sq<<<(n + 255) / 256, 256>>>(p, n);
    cudaDeviceSynchronize();
    printf("%g %g\n", p[3], p[999]);
    return 0;
}
