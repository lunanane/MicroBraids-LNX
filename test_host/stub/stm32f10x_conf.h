// Host stand-in for the STM32F10x flash API, for test_host/preset_flash_test.cc.
// The test implements these on an array with the flash's programming rules.
#ifndef TEST_HOST_STUB_STM32F10X_CONF_H_
#define TEST_HOST_STUB_STM32F10X_CONF_H_

#include <stdint.h>

typedef int FLASH_Status;
void FLASH_Unlock();
FLASH_Status FLASH_ErasePage(uint32_t address);
FLASH_Status FLASH_ProgramHalfWord(uint32_t address, uint16_t data);
FLASH_Status FLASH_ProgramWord(uint32_t address, uint32_t data);

#endif  // TEST_HOST_STUB_STM32F10X_CONF_H_
