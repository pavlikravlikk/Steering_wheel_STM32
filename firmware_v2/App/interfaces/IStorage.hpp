#ifndef I_STORAGE_HPP
#define I_STORAGE_HPP

#include "persisted_config.hpp"

namespace ffb {

class IStorage {
public:
  virtual ~IStorage() = default;

  virtual bool load(PersistedConfig& out)        = 0;
  virtual bool save(const PersistedConfig& cfg)  = 0;
};

} // namespace ffb

#endif /* I_STORAGE_HPP */
