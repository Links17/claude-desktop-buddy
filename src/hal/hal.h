#pragma once

// Minimal HAL placeholder for platform migration.
// The current stage keeps source compatibility by routing through the
// M5 compatibility shim while introducing a stable include point.
namespace hal {
inline void init() {}
inline void tick() {}
}
