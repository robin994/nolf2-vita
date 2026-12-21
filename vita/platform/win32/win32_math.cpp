// kernel32's MulDiv (wingdi.h says why its rounding matters).

#include <windows.h>

int WINAPI MulDiv(int a, int b, int c)
{
	if (c == 0)
		return -1;
	long long p = (long long)a * b;
	long long d = c;
	// Round half away from zero: with the divisor made positive, move the
	// product half a divisor away from zero, then truncate
	if (d < 0)
	{
		p = -p;
		d = -d;
	}
	long long q = (p < 0 ? p - d / 2 : p + d / 2) / d;
	if (q > 2147483647LL || q < -2147483647LL)
		return -1;
	return (int)q;
}
