// SPDX-License-Identifier: AGPL-3.0-or-later
// The built-in FTP server (ftp_server.c). It does not include game.h, so the
// host test (ftp_server_test.c) links it alone.
#ifndef FTP_SERVER_H
#define FTP_SERVER_H

// Serve root (a path, "sdmc:/" on Switch) on ip ("127.0.0.1", NULL: any
// address) and port (0: any free port, see Ftp_Port). 0: running, -1: not
// started (port in use, no sockets), logged. A second call while it runs
// does nothing.
int Ftp_Start(const char* root, const char* ip, int port);
// Stop: the worker ends, every socket closes. Safe to call twice.
void Ftp_Stop(void);
// HOME or sleep (Switch): stop, then retry the start a few times after it
void Ftp_Suspend(void);
int Ftp_Port(void); // the bound port while it runs

// The game: once a frame (editor_net.c Editor_OnFrame) it follows g_FtpOn and
// g_FtpPort (sotn.ini ftp_server, ftp_port; the port menu row).
void Ftp_OnFrame(void);
// The port menu line under the row: "FTP://<ip>:<port>/", "PORT 5000 IN USE"
// or "NO NETWORK"; NULL while ftp_server is 0.
const char* Ftp_Status(void);
void Ftp_RefreshAddress(void); // the port menu opens: the network may change

#endif
