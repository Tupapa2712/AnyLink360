#pragma once

void LogInit(const char* logFilePath);
void LogInfo(const char* fmt, ...);
void LogError(const char* fmt, ...);
void ShowConsoleNotification(const wchar_t* message);
