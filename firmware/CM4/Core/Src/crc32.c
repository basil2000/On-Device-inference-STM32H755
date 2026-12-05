/**
  ******************************************************************************
  * @file    crc32.c
  * @brief   CRC-32 (IEEE, as zlib.crc32) using the STM32 hardware CRC unit.
  *
  *  CubeMX configures the unit (crc.c) with: polynomial 0x04C11DB7, initial
  *  value 0xFFFFFFFF, input bit order reversed per byte, output reversed,
  *  byte input. zlib additionally XORs the result with 0xFFFFFFFF, which the
  *  hardware cannot do, so it is done here.
  ******************************************************************************
  */
#include "crc32.h"
#include "crc.h"

uint32_t crc32_two(const uint8_t *a, uint32_t len_a, const uint8_t *b, uint32_t len_b)
{
  /* HAL_CRC_Calculate resets the unit to the initial value first;
     HAL_CRC_Accumulate continues from the current value.
     With byte input format the HAL reads the buffer byte by byte, so the
     uint32_t* cast is only for the function signature. */
  uint32_t crc = HAL_CRC_Calculate(&hcrc, (uint32_t *)(uintptr_t)a, len_a);
  if (b != NULL && len_b > 0U)
  {
    crc = HAL_CRC_Accumulate(&hcrc, (uint32_t *)(uintptr_t)b, len_b);
  }
  return crc ^ 0xFFFFFFFFUL;
}

uint32_t crc32_continue(uint32_t crc, const uint8_t *buf, uint32_t len)
{
  if (len == 0U)
  {
    return crc;
  }
  /* The unit's internal register R and the zlib value Z are related by
     Z = bitreverse(R) ^ 0xFFFFFFFF (output reversal + final XOR).
     So to continue from Z, preload R = bitreverse(Z ^ 0xFFFFFFFF) through
     the INIT register (HAL_CRC_Calculate copies INIT into the unit first),
     then put the normal initial value back for everyone else. */
  hcrc.Instance->INIT = __RBIT(crc ^ 0xFFFFFFFFUL);
  uint32_t r = HAL_CRC_Calculate(&hcrc, (uint32_t *)(uintptr_t)buf, len);
  hcrc.Instance->INIT = 0xFFFFFFFFUL;
  return r ^ 0xFFFFFFFFUL;
}

uint32_t crc32_selftest(void)
{
  static const uint8_t check[] = { '1','2','3','4','5','6','7','8','9' };
  return crc32_two(check, sizeof(check), NULL, 0);
}

uint32_t crc32_selftest_continue(void)
{
  static const uint8_t check[] = { '1','2','3','4','5','6','7','8','9' };
  uint32_t crc = crc32_continue(0, check, 5);       /* "12345" */
  return crc32_continue(crc, check + 5, 4);         /* + "6789" */
}
