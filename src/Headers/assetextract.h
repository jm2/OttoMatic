#pragma once

#include "CompilerSupport/filesystem.h"

// Read the APK's assets directly (not through SDL, which prefers already extracted
// files) and atomically replace the extracted Data directory when the generated
// content identity differs from the last successful extraction.
void ExtractAndroidAssets(const fs::path& destinationRoot);
