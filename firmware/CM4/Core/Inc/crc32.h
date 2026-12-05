/**
  ******************************************************************************
  * @file    crc32.h
  * @brief   CRC-32 (IEEE) with the hardware CRC unit, identical to Python's
  *          zlib.crc32 (DESIGN.md 6.1).
  ******************************************************************************
  */
#ifndef CRC32_H
#define CRC32_H

#include <stdint.h>

/* CRC-32 over a then b (b may be NULL / len_b 0). Same result as
   zlib.crc32(a + b) in Python. */
uint32_t crc32_two(const uint8_t *a, uint32_t len_a, const uint8_t *b, uint32_t len_b);

/* CRC-32 of "123456789"; the standard check value is 0xCBF43926. */
uint32_t crc32_selftest(void);

#endif /* CRC32_H */
