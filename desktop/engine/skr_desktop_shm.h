// skr_desktop_shm.h - shared memory for SKRATCHA FEED <-> SKRATCHA on the desktop (SKR_DESKTOP).
//   Windows:     a named file mapping "Local\skratcha_desk_<n>" (pagefile backed, gone when the last user closes)
//   macOS/Linux: POSIX shared memory "/skratcha_desk_<n>"
// Both plugins (and other DAWs or MPC 2 on the same computer and login) find the same channel.
#pragma once
#include <cstddef>

namespace skrdesk {
void* shmMap(int channel, size_t size, bool create);   // nullptr: not there (create = false) or failed
void shmUnmap(void* p, size_t size);
void shmRemove(int channel);
}
