// Shader programs for the shared hazard cloud volume.
// Distributed under the repository's GPL-3.0 terms; see LICENSE.md.
#pragma once
#include <string>
namespace HazardCloudShared {
enum class ShaderPass { Inject, Light, Volume, Composite, Heat };
// The register spaces are for SDL GPU alone, as in HazardCloudCore.h.
std::string sharedPixelShader(ShaderPass pass, bool registerSpaces);
}
