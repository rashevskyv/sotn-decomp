// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
void Switch_PreflightEarly(const char* base, const char* version, int checker);
int Switch_Preflight(const char* base, int language, int romfs_ok, int logs_ok,
                     const char* version, int checker);
void Switch_PreflightStage(const char* stage);
void Switch_PreflightEnd(void);
void Switch_PreflightFailure(const char* message);
void Switch_PreflightInitFail(int language);
