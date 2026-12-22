// SPDX-License-Identifier: AGPL-3.0-or-later
#include <switch.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include "switch_preflight.h"

int main(void) {
    static const char base[] = "sdmc:/switch/sotn-native";
    char line[1024]; int language = 0;
    FILE* ini;
    mkdir(base, 0755);
    ini = fopen("sdmc:/switch/sotn-native/sotn.ini", "r");
    if (ini) {
        while (fgets(line, sizeof(line), ini)) {
            char key[64], value[64];
            if (sscanf(line, " %63[^= ] = %63s", key, value) == 2 && !strcmp(key, "language")) {
                language = !strcmp(value, "uk") ? 1 : !strcmp(value, "es") ? 2 : 0;
                break;
            }
        }
        fclose(ini);
    }
    Switch_Preflight(base, language, -1, 1, SOTN_VERSION, 1);
    return 0;
}
