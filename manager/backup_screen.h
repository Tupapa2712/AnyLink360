// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Pantalla "Respaldo y restauracion" (X6), dentro de Configuracion. Habla con el disco a traves
// de BackupHost, y por eso se prueba en el PC. La frase solo pasa por aqui camino de la tarea.

#include "backup_task.h"
#include "i18n.h"
#include "pad_screen.h"

class BackupHost {
public:
    virtual ~BackupHost() {}
    virtual bool Start(const BackupRequest& rq) = 0;    // false: ocupado; se vuelve a intentar
    virtual void Cancel() = 0;
    virtual bool Busy(unsigned& pct) = 0;
    virtual const BackupReply& Reply() = 0;
    virtual void Close() = 0;
    virtual void AskPhrase(ManagerText title) = 0;      // teclado; al aceptar, PhraseTyped
    virtual void Reboot() = 0;
};

enum BackupStep { BS_MENU = 0, BS_NEW, BS_WORK, BS_DONE, BS_LIST, BS_OPEN, BS_WARN, BS_CONFIRM, BS_READY, BS_ERROR };

class BackupScreen {
public:
    BackupScreen();
    void Open(BackupHost& host);
    bool Update(BackupHost& host, const PadKeys& keys);     // false: salir
    void Leave(BackupHost& host);
    void PhraseTyped(BackupHost& host, const wchar_t* text);
    void Draw(XboxClassicRenderer& r, const PadSkin& skin, float x, float y, float w, float h);
    ManagerText Prompt(char button) const;

    BackupStep Step() const { return m_step; }
    BackupJobResult Error() const { return m_error; }
    int Cursor() const { return m_cursor; }
    unsigned Marked() const { return m_marked; }
    bool Secrets() const { return m_secrets; }

private:
    enum Row { ROW_ITEM = 0, ROW_PHRASE = 16, ROW_APPLY };
    void Go(BackupStep step);
    void Work(BackupHost& host, int op, BackupStep back);
    void Finished(BackupHost& host);
    int Rows(int* out) const;           // filas de BS_OPEN
    void Rescan(BackupHost& host);
    void List(XboxClassicRenderer& r, const PadSkin& k, float x, float y, float w, float bottom);

    BackupStep m_step, m_back;          // m_back: a donde se vuelve de WORK y ERROR
    BackupRequest m_req;
    bool m_queued;                      // la tarea anterior aun no ha terminado
    unsigned m_pct;
    BackupJobResult m_error;
    std::vector<std::string> m_drives;
    std::vector<BackupEntry> m_list;
    bool m_pending;
    size_t m_drive;
    bool m_secrets;
    std::string m_phrase;               // la primera vez, hasta que se repite
    ManagerText m_notice;
    std::string m_leaf, m_root;
    unsigned m_omitted;
    BackupView m_view;
    unsigned m_marked;
    BackupOutcome m_outcome;
    int m_cursor, m_scroll;
};
