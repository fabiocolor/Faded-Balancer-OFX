// Native OS file open/save dialogs for hosts that render OFX file-path
// parameters as plain text boxes (e.g. DaVinci Resolve, DustBuster+).
#pragma once

#include <string>

namespace fbfile {

// Opens a native file picker filtered to PNG and JPEG stills.
// Returns true and sets outPath (UTF-8) if the user selects a file,
// or false if the user cancels. Throws std::runtime_error if no native
// dialog backend is available on this system.
bool pickReferenceStill(const std::string &currentPath, std::string &outPath);

// Opens a native Save dialog for exporting a 3D .cube LUT.
// Returns true and sets outPath (UTF-8, with .cube extension ensured) if the
// user confirms a destination, or false if cancelled.
bool pickCubeSavePath(const std::string &currentPath, std::string &outPath);

inline std::string displayName(const std::string &path) {
  const auto pos = path.find_last_of("/\\");
  return pos == std::string::npos ? path : path.substr(pos + 1);
}

} // namespace fbfile
