#include <stdio.h>

int cube(int x)
{
    return x * x * x;
}

int fourth(int x)
{
    return square(x) * square(x);
}

int square(int x)
{
    return x * x;
}

int main(void)
{
    printf("%d\n", square(4));
    printf("%d\n", cube(3));
    printf("%d\n", fourth(2));
    return 0;
}
