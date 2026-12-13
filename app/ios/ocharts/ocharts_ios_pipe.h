// o-charts_pi on iOS: handle the plugin's FIFO calls inside the app.
//
// Only included in the Linux/macOS part of Osenc.cpp and oernc_inStream.cpp (see
// patches/o-charts_pi/0001-ios.patch), and lifted again at the end of that part with
// ocharts_ios_pipe_end.h. In between, open/mkfifo/write/read/close/unlink go to
// ocharts_ios_pipe.cpp:
//   - open(PUBLIC) only succeeds when the decryption runs (else ENXIO, as when
//     oexserverd does not run);
//   - write() on the public "FIFO" hands the request unchanged to ocios_request();
//   - open/read/close on the private "FIFO" read the answer stream (ocios_stream_read).
// Real file descriptors and paths go to the system unchanged.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <fcntl.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

int OcIosPipeOpen(const char* path, int flags, ...);
int OcIosPipeMkfifo(const char* path, mode_t mode);
ssize_t OcIosPipeWrite(int fd, const void* buf, size_t n);
ssize_t OcIosPipeRead(int fd, void* buf, size_t n);
int OcIosPipeClose(int fd);
int OcIosPipeUnlink(const char* path);
// oernc_inStream.cpp calls unlink() with a wxString.
template <class S, class = decltype(static_cast<const char*>(
                                  ((const S*)nullptr)->mb_str()))>
int OcIosPipeUnlink(const S& path) {
  return OcIosPipeUnlink(static_cast<const char*>(path.mb_str()));
}

#define open(...) OcIosPipeOpen(__VA_ARGS__)
#define mkfifo(...) OcIosPipeMkfifo(__VA_ARGS__)
#define write(...) OcIosPipeWrite(__VA_ARGS__)
#define read(...) OcIosPipeRead(__VA_ARGS__)
#define close(...) OcIosPipeClose(__VA_ARGS__)
#define unlink(...) OcIosPipeUnlink(__VA_ARGS__)
