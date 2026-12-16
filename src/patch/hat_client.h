#pragma once

// Tangar client-side v20 HAT authorization & extended-packet wire framing,
// ported from a2mgr/network_protocol.cpp (crcmain,
// NETPROTO_createAuthorizationPacket, recv_) and a2mgr/a2mgr.cpp (SHA1
// fingerprint setup for self-update).

#include <cstdint>
#ifndef _WINSOCKAPI_
#include <winsock2.h>
#endif
#include "core/str_util.h"

#include "hat_packet.h"

class MainWindow;
class PacketJoin;

namespace tangar_client {

constexpr uint32_t PROTO_VER = 20;

#ifdef A2TANGAR_HAT
// Remove displaced *.old / data/.update_old artifacts left over from a previous update.
void CleanupOldUpdateFiles();

// If data/ is missing (or an initial bootstrap was interrupted before populating data/),
// download the game files from GitHub with a native Win32 progress window before InitInstance
// loads resources. Returns false if cancelled or if the initial download failed.
bool EnsureDataBootstrapped();

// Check GitHub (igroglaz/a2) for updated allods2.exe and data/* files (plus
// initial allods2.cfg if missing), download any changed blobs over HTTPS, and
// self-restart if files changed. Passes through cleanly when GitHub is unreachable.
bool RunAutoUpdater(MainWindow* wnd);
#endif

// Lazily compute SHA-1 digests of executable, resources, and first volume UUID
// used by the v20 HAT authorization fingerprint (a2mgr/a2mgr.cpp:107-174).
void EnsureFileHashes();

// Populate PacketJoin as a v20 HAT authorization packet (id = 0) and apply
// the crcmain gamemode -> z_softcore side effect (client: 50e48b).
void BuildAuthorizationPacket(PacketJoin* pkt, const std::string& login, const std::string& password, uint32_t flags);

// Handle extended server->client manager packets (pkt_flags == 0x80100000).
bool ProcessServerPacket(tangar_hat::Packet& pack);

// Deferred screen-surface capture + background PNG upload hook for
// UnlockPrimarySurface (imp_MakeScreenshotNet, client: 457ff4).
void ProcLastScreenshot();

// Release any unconsumed pending screenshot buffer on client shutdown.
void FreePendingScreenshot();

// Framed TCP receive hook for CLlDriver::RecvThreadTcp (client: 5122d1,
// a2mgr recv_). Demultiplexes 0x80100000 manager packets and normal
// 8-byte-headed game packets.
int RecvClientFramed(SOCKET s, char* buf, int len, int flags);

} // namespace tangar_client
