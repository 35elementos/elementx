#pragma once

// ElementX's own version (minor bumped per owner test build). CROSSPOINT_VERSION stays the upstream base build id used
// by the OTA/plugin protocols; user-facing screens show this one.
#define ELEMENTX_VERSION "1.0.3"
// Owner test build number ("testeNN"), bumped with every build sent for testing. The Beta update channel installs a
// published test build only when its number is higher than this one.
#define ELEMENTX_BUILD 59
