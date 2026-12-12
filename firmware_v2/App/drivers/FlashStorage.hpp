#ifndef FLASH_STORAGE_HPP
#define FLASH_STORAGE_HPP

#include "IStorage.hpp"

namespace ffb {

class FlashStorage final : public IStorage {
public:
  bool load(PersistedConfig& out) override;
  bool save(const PersistedConfig& cfg) override;
};

} // namespace ffb

#endif /* FLASH_STORAGE_HPP */
