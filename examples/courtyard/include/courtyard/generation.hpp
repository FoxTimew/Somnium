// Gives each reloadable build distinct EnTT type identities while codecs stay stable.
// Static consumers use a fixed namespace and exactly the same gameplay sources.
#pragma once
#ifndef SOMNIUM_PROJECT_GENERATION
#define SOMNIUM_PROJECT_GENERATION static_game
#endif
namespace somnium::courtyard {
namespace SOMNIUM_PROJECT_GENERATION {}
// Clang omits inline namespaces from __PRETTY_FUNCTION__, which EnTT hashes.
using namespace SOMNIUM_PROJECT_GENERATION;
} // namespace somnium::courtyard
