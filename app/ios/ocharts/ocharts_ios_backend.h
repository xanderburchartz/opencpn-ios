// o-charts on iOS: the one interface between the open o-charts plugin and the closed
// o-charts decryption.
//
// On Windows, macOS, Linux and Android the plugin starts a separate program, oexserverd,
// and talks to it in two ways:
//   1. command line: `oexserverd -a` (version), `-g <dir>` (make a fingerprint), etc.;
//      the plugin reads the output lines;
//   2. a server process with a public FIFO (/tmp/OCPN_PIPEX): the plugin writes a
//      request (struct fifo_msg or rnc_fifo_msg, see Osenc.h and oernc_inStream.h) and
//      reads the answer from a private FIFO of its own.
// On iOS an app may not start processes of its own. So both ways are functions inside
// the app here. The plugin itself asks and expects the same as before; only the
// transport differs (see ocharts_ios_glue.cpp and ocharts_ios_pipe.cpp).
//
// Who provides what:
//   - This header and the plugin side: opencpn-ios (GPL-2.0-or-later).
//   - The implementation: o-charts, as a static library or xcframework in the app
//     (CMake option OCPNIOS_OCHARTS_BACKEND). Without that library the app links
//     ocharts_backend_stub.cpp, which answers every call with OCIOS_ERR_NOT_AVAILABLE.
//
// All functions are called from the plugin's thread (the wx main thread or an OpenCPN
// worker thread while charts load). An implementation must therefore be thread-safe;
// two streams can be open at the same time.
//
// Text is UTF-8. Paths are absolute paths inside the app container.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

// Version of this interface. An implementation returns it from
// ocios_backend_abi_version(); the plugin refuses another major version.
#define OCIOS_BACKEND_ABI 1

// Error codes (negative).
#define OCIOS_OK 0
#define OCIOS_ERR_NOT_AVAILABLE (-1)  // no decryption in this build (the stub)
#define OCIOS_ERR_BAD_ARGS (-2)
#define OCIOS_ERR_FAILED (-3)         // general error; details in ocios_backend_status()

// ---- Life cycle -------------------------------------------------------------------

// Major version of the interface the implementation was built against.
int ocios_backend_abi_version(void);

// Start, where the plugin starts oexserverd on other platforms (`oexserverd [-d]`,
// wxEXEC_ASYNC). May be called more than once; a second call does nothing.
//   private_data_dir: writable directory of the plugin (GetpPrivateApplicationDataLocation),
//                     for fingerprints and the implementation's own files;
//   debug: 1 when the plugin asks for verbose logging (`-d`).
// Returns OCIOS_OK or an error code.
int ocios_backend_start(const char* private_data_dir, int debug);

// Stop (CMD_EXIT). ocios_backend_start may be called again after it.
void ocios_backend_stop(void);

// Short, readable state for the log and for messages, e.g. "stub: not available".
// Valid until the next call of an ocios_ function.
const char* ocios_backend_status(void);

// ---- 1. Command line --------------------------------------------------------------

// Runs one call with the same arguments and the same output lines as
// `oexserverd <argv...>` on macOS. argv[0] is the first argument (not the program name).
// The plugin now uses (o-charts_pi 2.2.5.0):
//   -a            server version                  (fpr.cpp GetServerVersionString)
//   -s            dongle present: "1" or "0"      (fpr.cpp IsDongleAvailable)
//   -t            dongle serial number            (fpr.cpp GetDongleSN)
//   -v <key>      expiry date                     (fpr.cpp getExpDate)
//   -g <dir>      make a fingerprint, output line "FPR:<path>"  (fpr.cpp getFPR)
//   -k <dir>      the same for the SGLock dongle
//   -y '<text>'   extra info with -g/-k
// Each output line (without line end) goes to out_line(ctx, line, is_stderr).
// Returns the exit code of the call (0 = good) or a negative error code.
typedef void (*ocios_line_fn)(void* ctx, const char* line, int is_stderr);
int ocios_exec(int argc, const char* const* argv, ocios_line_fn out_line, void* ctx);

// ---- 2. Server requests (the FIFO way) ------------------------------------------------

typedef struct ocios_stream ocios_stream;

// One request, byte for byte as the plugin writes it into the public FIFO:
// struct fifo_msg (Osenc.cpp: CMD_READ_ESENC, CMD_READ_ESENC_HDR, CMD_TEST_AVAIL,
// CMD_EXIT, CMD_GET_HK) or struct rnc_fifo_msg (oernc_inStream.cpp: CMD_OPEN_RNC,
// CMD_OPEN_RNC_FULL). The field fifo_name holds a name that only means something inside
// the app; the implementation need not open it.
// Returns a stream with exactly the bytes oexserverd would write into the private FIFO,
// or NULL on an error (the plugin treats that as "server not reachable").
ocios_stream* ocios_request(const void* msg, size_t msg_len);

// Reads up to n bytes. Returns the count (>0), 0 at the end of the stream, or -1 on an
// error. May block until there is data (as read() on the FIFO).
long ocios_stream_read(ocios_stream* s, void* buf, size_t n);

// Closes the stream and frees everything. May be called mid-stream (with
// CMD_READ_ESENC_HDR the plugin reads only the header).
void ocios_stream_close(ocios_stream* s);

#ifdef __cplusplus
}
#endif
