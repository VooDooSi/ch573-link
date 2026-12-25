// Stands in for the SDK in the tests on a computer.
#include <stddef.h>
#include <stdint.h>
static struct { uint32_t CNTL; } systick_, * const SysTick __attribute__((unused)) = &systick_;
#define __HIGH_CODE
