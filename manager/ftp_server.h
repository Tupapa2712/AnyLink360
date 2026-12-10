#pragma once

// Minimal FTP server embedded in the AnyLink 360 Manager.
// Lets the developer read/write files while the Manager is running
// (the dashboard FTP server is suspended while a title is in foreground).
void Ftp_Init();
void Ftp_Poll();
void Ftp_Shutdown();
