#ifndef FUNPROG_CONFIG_H
#define FUNPROG_CONFIG_H

#define DEBUG_PRINT              0
#define OLD_SWD_SUPPORT          1 // CH32V103, CH571/3, CH582/3 as targets

#define CH5xx_SUPPORT            1
#define CH5xx_EEPROM             1
#define CH5xx_OPTIONS            1
#define CH5xx_UNLOCK             1
#define UPDI_SUPPORT             0

// Capability bits and the programmer type of the funprog protocol. The type is CH570: minichlink has none for
// the CH573 and only picks buffer sizes with it.
#define PROGRAMMER_TYPE          3
#define CAPABILITIES             ((1 << 7) | (CH5xx_UNLOCK << 3) | (CH5xx_OPTIONS << 2) | (CH5xx_EEPROM << 1) | CH5xx_SUPPORT)

#endif
