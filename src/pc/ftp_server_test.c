// SPDX-License-Identifier: AGPL-3.0-or-later
// Host driver of the FTP server test (tools/test/run.py t_ftp_server, which
// talks to it with ftplib and curl): ftp_server_test <root> [port] serves
// root on 127.0.0.1 (port 0: a free one) and prints "port N status S". A line
// "restart" on stdin stops the server and starts it on the same port again;
// the end of stdin stops it. Exit 1: the server did not start.
#include "ftp_server.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int g_FtpOn = 1, g_FtpPort;

int Net_HostIp(char* ip, int size) {
    snprintf(ip, size, "127.0.0.1");
    return 0;
}

static int Start(const char* root, int port) {
    if (Ftp_Start(root, "127.0.0.1", port)) {
        printf("failed %s\n", Ftp_Status());
        return 1;
    }
    printf("port %d status %s\n", Ftp_Port(), Ftp_Status());
    fflush(stdout);
    return 0;
}

int main(int argc, char** argv) {
    char line[64];
    int port;
    if (argc < 2 || Start(argv[1], argc > 2 ? atoi(argv[2]) : 0)) {
        return 1;
    }
    port = Ftp_Port();
    while (fgets(line, sizeof(line), stdin)) {
        if (!strncmp(line, "restart", 7)) {
            Ftp_Stop();
            if (Start(argv[1], port)) {
                return 1;
            }
        }
    }
    Ftp_Stop();
    Ftp_Stop(); // twice is safe
    return 0;
}
