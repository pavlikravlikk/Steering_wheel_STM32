#include "FlashStorage.hpp"

#include "app_config.h"
#include "main.h"

#include <cstddef>
#include <cstdint>
#include <cstring>

namespace ffb {

bool FlashStorage::load(PersistedConfig& out) {
  PersistedConfig candidate{};
  std::memcpy(&candidate,
              reinterpret_cast<const void*>(FLASH_CONFIG_PAGE_ADDR),
              sizeof(PersistedConfig));

  if (!validateConfig(candidate)) {
    return false;
  }

  out = candidate;
  return true;
}

bool FlashStorage::save(const PersistedConfig& cfg) {
  PersistedConfig prepared = cfg;
  sanitizeConfig(prepared);

  if (std::memcmp(reinterpret_cast<const void*>(FLASH_CONFIG_PAGE_ADDR),
                  &prepared, sizeof(PersistedConfig)) == 0) {
    return true;
  }

  (void)HAL_IWDG_Refresh(&hiwdg);

  if (HAL_FLASH_Unlock() != HAL_OK) {
    return false;
  }

  __HAL_FLASH_CLEAR_FLAG(FLASH_FLAG_EOP | FLASH_FLAG_PGERR | FLASH_FLAG_WRPERR);

  FLASH_EraseInitTypeDef erase{};
  erase.TypeErase   = FLASH_TYPEERASE_PAGES;
  erase.PageAddress = FLASH_CONFIG_PAGE_ADDR;
  erase.NbPages     = 1U;

  uint32_t page_error = 0U;
  if (HAL_FLASHEx_Erase(&erase, &page_error) != HAL_OK ||
      page_error != 0xFFFFFFFFUL) {
    (void)HAL_FLASH_Lock();
    return false;
  }

  (void)HAL_IWDG_Refresh(&hiwdg);

  const auto* bytes = reinterpret_cast<const uint8_t*>(&prepared);
  bool        ok    = true;
  for (std::size_t offset = 0U; offset < sizeof(PersistedConfig); offset += 4U) {
    uint32_t word = 0U;
    std::memcpy(&word, bytes + offset, sizeof(word));
    const uint32_t addr =
        static_cast<uint32_t>(FLASH_CONFIG_PAGE_ADDR) +
        static_cast<uint32_t>(offset);
    if (HAL_FLASH_Program(FLASH_TYPEPROGRAM_WORD, addr,
                          static_cast<uint64_t>(word)) != HAL_OK) {
      ok = false;
      break;
    }
  }

  (void)HAL_FLASH_Lock();

  if (!ok) {
    return false;
  }

  return std::memcmp(reinterpret_cast<const void*>(FLASH_CONFIG_PAGE_ADDR),
                     &prepared, sizeof(PersistedConfig)) == 0;
}

} // namespace ffb
