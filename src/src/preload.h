#pragma once

#include <cstdint>
#include <string>

#include "texture/texture.h"

namespace Impacto {
// Reads the pictures a scene is about to use before they are asked for: the script is looked through from where it
// stands, and the backgrounds and characters it will load next are decoded in the background and kept for a while.
namespace Preload {

void Look(uint32_t scriptBuffer, uint32_t offset);
// the picture, from the kept ones or from the archive; false if it cannot be read
bool Load(std::string const& mount, uint32_t id, Texture& out);

// The decoded pictures go to the graphics memory a few rows in each frame, so that a script that asks for one gets it at
// once. All of these are for the main thread.
void Pump();
// a texture that is ready (it must be given back with Release); false: not there (yet)
bool Take(std::string const& mount, uint32_t id, uint32_t& texture, int& width, int& height);
bool Release(uint32_t texture);  // false: it is not one of these
// the description that belongs to a character's picture (the caller deletes the stream), read along with it
Io::Stream* OpenLayout(std::string const& mount, uint32_t id);
void Shutdown();

}  // namespace Preload
}  // namespace Impacto
