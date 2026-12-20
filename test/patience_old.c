#include <stdio.h>

int square(int x)
{
    return x * x;
}

int cube(int x)
{
    return x * x * x;
}

int main(void)
{
    printf("%d\n", square(4));
    printf("%d\n", cube(3));
    return 0;
}
