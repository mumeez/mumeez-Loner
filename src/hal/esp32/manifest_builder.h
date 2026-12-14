#pragma once

#include <string>

#include "hal/hal.h"

namespace eink::esp32 {

// Builds the JSON payload for GET /api/manifest listing /books, /notes, /cheatsheets
// with path, size, and mtime (clean hook for future Seeker sync).
std::string buildManifestJson(const hal::Storage& storage);

}  // namespace eink::esp32
