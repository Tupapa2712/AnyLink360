// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Comprobaciones de test_manager_screens.cpp.

static const char* g_where = "";

static void Fail(const char* what, const ScreenTextProbe& a, const char* other) {
    ++g_checks;
    if (++g_fails <= 60) printf("FAIL %s %s: %s (%.0f %.0f %.0f %.0f)%s%s\n", g_where, what, a.text, a.x0, a.y0, a.x1, a.y1, other ? " | " : "", other ? other : "");
}

// Los textos del fotograma. firstOver: el primero de lo que se dibuja encima (aviso, ventana o teclado).
static void Texts(const XboxClassicRenderer& r, int from, int to, bool compact) {
    const float mx = r.GetSafeMarginX() - 1.5f, my = r.GetSafeMarginY() - 1.5f;
    const float W = static_cast<float>(r.GetWidth()), H = static_cast<float>(r.GetHeight());
    for (int i = from; i < to; ++i) {
        const ScreenTextProbe& a = g_screenText[i];
        ++g_checks;
        if (!compact) continue;
        // La ultima fila de la letra va vacia salvo en las que bajan.
        if (a.x0 < mx || a.x1 > W - mx || a.y0 < my || a.y1 > H - my) Fail("fuera de la zona segura", a, NULL);
        if (a.cut) Fail("cortado", a, NULL);
        if (a.advReal < 7.99f || a.y1 - a.y0 < 12.79f) Fail("pequeno", a, NULL);
        for (int j = from; j < i; ++j) {
            const ScreenTextProbe& b = g_screenText[j];
            if (a.x0 < b.x1 - 0.5f && b.x0 < a.x1 - 0.5f && a.y0 < b.y1 - 0.5f && b.y0 < a.y1 - 0.5f) Fail("pisado", a, b.text);
        }
    }
}

static ManagerApp* NewApp(const Mode& m) {
    g_fakeVideo.dwDisplayWidth = m.w;
    g_fakeVideo.dwDisplayHeight = m.h;
    g_fakeVideo.fIsWideScreen = m.wide;
    ManagerApp* a = new ManagerApp;
    CHECK(a->m_renderer.Initialize());
    return a;
}

// Un aviso, una ventana o el teclado tapan lo de debajo: se comprueban solo ellos.
static int Under(ManagerApp& a, const Scene& s) {
    const bool raster = g_fakeRaster;
    g_fakeRaster = false;
    Paint(a, s);
    if (a.m_kb.state != KB_OWN && a.m_toastTimer <= 0.0f && !a.IsStartupUpdateModalVisible() && !a.m_screenTrial) {
        g_fakeRaster = raster;
        return 0;
    }
    a.m_kb.state = KB_IDLE;
    a.m_toastTimer = 0.0f;
    a.m_screenTrial = false;
    g_startup.dismissed = true;
    g_screenTextCount = 0;
    a.Render();
    g_startup.dismissed = false;
    g_fakeRaster = raster;
    return g_screenTextCount;
}

static bool Drawn(const char* text) {
    for (int i = 0; i < g_screenTextCount; ++i) if (strstr(g_screenText[i].text, text)) return true;
    return false;
}

static void Press(ManagerApp& a, bool InputState::*key) {
    InputState in;
    memset(&in, 0, sizeof(in));
    in.*key = true;
    a.HandleInput(in);
}

static void Frame(ManagerApp& a, unsigned ms) {
    g_tick += ms;
    a.TickScreen();
    g_screenTextCount = 0;
    a.Render();
}

static void Video(int w, int h, BOOL wide) {
    g_fakeVideo.dwDisplayWidth = w;
    g_fakeVideo.dwDisplayHeight = h;
    g_fakeVideo.fIsWideScreen = wide;
}

static void OpenRow(ManagerApp& a, int item) {
    Base(a);
    Go(a, SCREEN_CONFIG);
    while (a.CfgItemAt(a.m_cfgCursor) != item) ++a.m_cfgCursor;
}

// El ajuste se prueba en pantalla y solo A lo guarda.
static void Trial() {
    MSetLang(ML_ES);
    g_ini.clear();
    g_iniWrites = 0;
    ManagerApp* a = NewApp(kModes[5]);
    a->ReadScreenSettings();
    XboxClassicRenderer& r = a->m_renderer;
    CHECK(!r.Compact() && r.GetWidth() == 1280);

    // Sin contestar: a los 15 s vuelve solo y no se ha escrito nada.
    OpenRow(*a, ManagerApp::CFG_ASPECT);
    Press(*a, &InputState::right);
    CHECK(a->m_screenTrial && r.Compact() && r.Is4x3());
    Frame(*a, 14000u);
    CHECK(a->m_screenTrial && Drawn("4:3") && Drawn(MText(MT_SCREEN_KEEP)));
    Press(*a, &InputState::down);                       // nada mas responde
    Press(*a, &InputState::pressX);
    CHECK(a->m_screen == SCREEN_CONFIG && a->CfgItemAt(a->m_cfgCursor) == ManagerApp::CFG_ASPECT);
    CHECK(g_iniWrites == 0);                            // apagar la consola ahora no deja rastro
    Frame(*a, 1000u);
    CHECK(!a->m_screenTrial && !r.Compact() && r.GetWidth() == 1280 && g_iniWrites == 0 && a->m_aspectPref == MANAGER_ASPECT_AUTO);

    // B: igual, en el momento.
    OpenRow(*a, ManagerApp::CFG_TEXT_SIZE);
    Press(*a, &InputState::pressA);
    CHECK(a->m_screenTrial && r.Compact());
    Press(*a, &InputState::pressB);
    CHECK(!a->m_screenTrial && !r.Compact() && g_iniWrites == 0 && a->m_screen == SCREEN_CONFIG);

    // A: se guarda, una sola clave, y vale en el arranque siguiente.
    OpenRow(*a, ManagerApp::CFG_ASPECT);
    Press(*a, &InputState::right);
    Press(*a, &InputState::pressA);
    CHECK(!a->m_screenTrial && r.Compact() && g_iniWrites == 1 && g_ini["screen_aspect"] == "4:3" && g_ini.count("text_size") == 0);
    Frame(*a, 20000u);
    CHECK(r.Compact() && r.Is4x3());
    OpenRow(*a, ManagerApp::CFG_TEXT_SIZE);
    Press(*a, &InputState::left);
    Press(*a, &InputState::pressA);
    CHECK(g_iniWrites == 2 && g_ini["text_size"] == "large");
    ManagerApp* b = NewApp(kModes[5]);
    b->ReadScreenSettings();
    CHECK(b->m_renderer.Is4x3() && b->m_largeText);

    // Con el aviso de actualizacion a la vez, primero la prueba.
    OpenRow(*b, ManagerApp::CFG_ASPECT);
    Press(*b, &InputState::right);
    g_startup.state = ANYLINK_STARTUP_UPD_AVAILABLE;
    g_startup.dismissed = false;
    Frame(*b, 100u);
    CHECK(Drawn(MText(MT_SCREEN_KEEP)) && !Drawn(MText(MT_INST_UPD_NOW)));
    Press(*b, &InputState::pressB);
    CHECK(!g_startup.dismissed && b->m_renderer.Is4x3());
    delete b;

    // No se pudo guardar: se dice, y lo elegido vale hasta salir.
    g_iniFails = true;
    OpenRow(*a, ManagerApp::CFG_ASPECT);
    Press(*a, &InputState::left);
    CHECK(a->m_trialAspect == MANAGER_ASPECT_AUTO);
    Press(*a, &InputState::pressA);
    CHECK(strcmp(a->m_toastText, MText(MT_FLAG_FAIL)) == 0 && !r.Is4x3() && g_ini["screen_aspect"] == "4:3");
    g_iniFails = false;

    // Valores raros en config.ini: lo de siempre.
    g_ini["screen_aspect"] = "21:9";
    g_ini["text_size"] = "";
    a->ReadScreenSettings();
    CHECK(a->m_aspectPref == MANAGER_ASPECT_AUTO && !a->m_largeText && !r.Compact());
    // El lienzo es siempre el de la pantalla entera, sea cual sea el ajuste.
    for (int m = 0; m < MODES; ++m) {
        ManagerApp* q = NewApp(kModes[m]);
        for (int p = 0; p < MANAGER_ASPECT_COUNT * 2; ++p) {
            q->m_renderer.SetScreenPrefs(p / 2, (p & 1) != 0);
            CHECK(fabsf(q->m_renderer.GetWidth() * q->m_renderer.GetPixelX() - kModes[m].w) < 0.01f && q->m_renderer.GetHeight() == kModes[m].h);
        }
        delete q;
    }
    g_ini.clear();
    delete a;
}

// Un cuadro del Manager en marcha: la pulsacion, si la hay, y lo que suena.
static int Heard(ManagerApp& a, bool InputState::*key, unsigned ms) {
    g_sounds.clear();
    g_tick += ms;
    if (key) Press(a, key);
    a.TickSounds();
    return g_sounds.empty() ? UISND_NONE : g_sounds.size() == 1u ? g_sounds[0] : 100;
}

// Dashboard al salir: automatico y solo los que estan.
static void ExitDash() {
    MSetLang(ML_ES);
    g_ini.clear();
    g_iniWrites = 0;
    memset(&g_dashes, 0, sizeof(g_dashes));
    ManagerApp* a = NewApp(kModes[5]);
    a->ReadExitSetting();
    CHECK(a->m_exitDash == DASH_AUTO);
    OpenRow(*a, ManagerApp::CFG_EXIT_DASH);
    Press(*a, &InputState::right);                      // no hay ninguno: se dice y no se escribe
    CHECK(a->m_exitDash == DASH_AUTO && g_iniWrites == 0 && strcmp(a->m_toastText, MText(MT_UNAVAILABLE)) == 0);
    strcpy(g_dashes.xex[DASH_AURORA], "Hdd1:\\Apps\\Aurora\\Aurora.xex");
    strcpy(g_dashes.xex[DASH_OMNI360], "Hdd1:\\Apps\\Omni360\\Omni360.xex");
    Press(*a, &InputState::left);
    CHECK(a->m_exitDash == DASH_OMNI360 && g_iniWrites == 1 && g_ini["exit_dashboard"] == "omni360");
    Frame(*a, 100u);
    CHECK(Drawn(MText(MT_CFG_EXIT_DASH)) && Drawn("Omni 360"));
    a->m_exitDash = DASH_AUTO;
    a->ReadExitSetting();
    CHECK(a->m_exitDash == DASH_OMNI360);
    Press(*a, &InputState::pressA);
    CHECK(a->m_exitDash == DASH_AUTO && g_ini["exit_dashboard"] == "auto");
    g_iniFails = true;                                  // no se pudo guardar: vale para esta salida
    Press(*a, &InputState::right);
    CHECK(a->m_exitDash == DASH_AURORA && g_ini["exit_dashboard"] == "auto" && strcmp(a->m_toastText, MText(MT_FLAG_FAIL)) == 0);
    g_iniFails = false;
    g_ini["exit_dashboard"] = "other";                  // no se sabe que abrir
    a->ReadExitSetting();
    CHECK(a->m_exitDash == DASH_AUTO);
    memset(&g_dashes, 0, sizeof(g_dashes));
    g_ini.clear();
    delete a;
}

static void Sounds() {
    MSetLang(ML_ES);
    g_ini.clear();
    g_iniWrites = 0;
    ManagerApp* a = NewApp(kModes[5]);
    a->ReadSoundSettings();
    CHECK(a->m_soundsOn && a->m_soundVolume == 60 && g_iniWrites == 0);

    // Lo conectado al abrir no suena; lo que llega o se va despues, una vez.
    Base(*a);
    Go(*a, SCREEN_CONFIG);
    memset(&a->m_hidStatus, 0, sizeof(a->m_hidStatus));
    a->m_padPorts = 1u;
    for (int i = 0; i < 300; ++i) CHECK(Heard(*a, NULL, 16u) == UISND_NONE);
    a->m_padPorts = 3u;
    int pair = 0, other = 0;
    for (int i = 0; i < 200; ++i) { const int s = Heard(*a, NULL, 16u); pair += s == UISND_PAIR; other += s != UISND_PAIR && s != UISND_NONE; }
    CHECK(pair == 1 && other == 0);
    // El plugin tarda en decir que ese mando es suyo: es el mismo, no otro.
    a->m_hidStatus.slots[0].attached = a->m_hidStatus.slots[0].ready = 1u;
    a->m_hidStatus.slots[0].transport = 2u << 4;
    for (int i = 0; i < 200; ++i) CHECK(Heard(*a, NULL, 16u) == UISND_NONE);
    a->m_hidStatus.slots[0].attached = 0u;
    a->m_padPorts = 1u;
    int gone = 0;
    for (int i = 0; i < 200; ++i) { const int s = Heard(*a, NULL, 16u); gone += s == UISND_UNPAIR; other += s != UISND_UNPAIR && s != UISND_NONE; }
    CHECK(gone == 1 && other == 0);

    // Moverse, cambiar de volumen y apagar: cada cosa guarda su clave.
    a->m_cfgCursor = 0;
    CHECK(Heard(*a, &InputState::down, 300u) == UISND_MOVE);
    while (a->CfgItemAt(a->m_cfgCursor) != ManagerApp::CFG_SOUND_VOLUME) ++a->m_cfgCursor;
    CHECK(Heard(*a, &InputState::right, 300u) == UISND_SELECT && g_ini["ui_volume"] == "70" && g_iniWrites == 1);
    for (int i = 0; i < 12; ++i) Heard(*a, &InputState::left, 300u);
    CHECK(a->m_soundVolume == 10 && g_ini["ui_volume"] == "10" && g_iniWrites == 7);
    while (a->CfgItemAt(a->m_cfgCursor) != ManagerApp::CFG_SOUNDS) --a->m_cfgCursor;
    CHECK(Heard(*a, &InputState::pressA, 300u) == UISND_NONE && g_ini["ui_sounds"] == "0");
    CHECK(Heard(*a, &InputState::down, 300u) == UISND_NONE);
    Press(*a, &InputState::up);
    CHECK(Heard(*a, &InputState::pressA, 300u) == UISND_SELECT && g_ini["ui_sounds"] == "1");

    // No se pudo guardar: se dice, suena el error y vale hasta salir.
    g_iniFails = true;
    CHECK(Heard(*a, &InputState::down, 2000u) == UISND_MOVE);
    CHECK(Heard(*a, &InputState::right, 300u) == UISND_ERROR && a->m_soundVolume == 20 && strcmp(a->m_toastText, MText(MT_FLAG_FAIL)) == 0);
    g_iniFails = false;

    // Entrar y salir de una pantalla.
    CHECK(Heard(*a, &InputState::pressB, 300u) == UISND_CLOSE && a->m_screen != SCREEN_CONFIG);

    // Reiniciando la consola no suena nada.
    a->m_rebootMs = g_tick;
    a->ShowToast(MText(MT_FLAG_FAIL));
    CHECK(Heard(*a, NULL, 2000u) == UISND_NONE);
    a->m_rebootMs = 0u;

    // Valores raros en config.ini.
    g_ini["ui_volume"] = "900";
    a->ReadSoundSettings();
    CHECK(a->m_soundVolume == 60);
    g_ini.clear();
    delete a;
}

// Menu principal: se resalta la entrada elegida, tambien la ultima, y ninguna otra.
static void HubHighlight() {
    for (int advanced = 0; advanced < 2; ++advanced) {
        ManagerApp* a = NewApp(kModes[5]);
        Base(*a);
        Go(*a, SCREEN_HUB);
        a->m_advancedMode = advanced != 0;
        const int count = a->HubItemCount();
        CHECK(count <= static_cast<int>(sizeof(a->m_hubBarLerp) / sizeof(a->m_hubBarLerp[0])));
        a->m_hubIndex = 0;
        for (int i = 0; i < count; ++i) {
            for (int n = 0; n < 60; ++n) a->UpdateAnimations(1.0f / 60.0f);
            CHECK(a->m_hubIndex == i);
            for (int k = 0; k < count; ++k) CHECK(k == i ? a->m_hubBarLerp[k] > 0.95f : a->m_hubBarLerp[k] < 0.05f);
            Press(*a, &InputState::down);
        }
        delete a;
    }
}

// La consola cambia de modo de video con el Manager abierto.
static void ModeChange() {
    ManagerApp* a = NewApp(kModes[5]);
    XboxClassicRenderer& r = a->m_renderer;
    Base(*a);
    Go(*a, SCREEN_BLUETOOTH);
    Frame(*a, 1100u);
    CHECK(!r.Compact());
    Video(640, 480, FALSE);
    Frame(*a, 1100u);
    CHECK(r.Compact() && r.GetWidth() == 640 && r.GetHeight() == 480 && Drawn("MANDO DualSense"));
    Video(640, 480, TRUE);          // mismo tamano, otra forma
    Frame(*a, 1100u);
    CHECK(r.Compact() && r.GetWidth() == 853);
    Video(0, 0, TRUE);              // lectura fallida
    Frame(*a, 1100u);
    CHECK(r.GetWidth() == 853 && !r.Lost());
    // Sin memoria para el modo nuevo ni para los de reserva: espera y lo repite.
    Video(1920, 1080, TRUE);
    g_fakeResetFails = 3;
    Frame(*a, 1100u);
    CHECK(r.Lost() && g_screenTextCount == 0);
    Frame(*a, 1100u);
    CHECK(!r.Lost() && r.GetWidth() == 1920 && !r.Compact() && g_screenTextCount > 0);
    g_fakeResetFails = 1;
    Video(1024, 768, FALSE);        // falla solo el primero: el de reserva
    Frame(*a, 1100u);
    CHECK(!r.Lost() && r.Compact() && r.Is4x3());
    g_fakeResetFails = 0;
    delete a;
}

// Lo que cambio en X9B y la insignia de un caracter, en todos los modos e idiomas.
static void Badges() {
    for (int m = 0; m < MODES; ++m) {
        ManagerApp* a = NewApp(kModes[m]);
        for (int lang = 0; lang < ML_COUNT; ++lang) {
            MSetLang(lang);
            Base(*a);
            Bluetooth(*a);
            Frame(*a, 0u);
            CHECK(Drawn(MText(MT_BT_ST_CONNECTING)) && Drawn(MText(MT_BT_ST_CLOSING)));
            a->m_btCursor = 6;
            a->m_btScroll = 3;
            Frame(*a, 0u);
            CHECK(Drawn(MText(MT_BT_ST_FAILED)));
            Base(*a);
            Wifi(*a);
            Frame(*a, 0u);
            bool zero = false;
            for (int i = 0; i < g_screenTextCount; ++i) zero = zero || strcmp(g_screenText[i].text, "0") == 0;
            CHECK(zero);
        }
        delete a;
    }
}

// Reiniciar la consola: antes se cierran los dispositivos y despues se reinicia siempre.
static unsigned long g_close = 0ul;
static int g_closeAsked = 0, g_busyAsked = 0;
static unsigned long ANYLINK_IPC_CALL FakeDevRestart(unsigned long op, unsigned long arg) {
    if (op == ANYLINK_DEV_CLOSE && arg != 0ul) ++g_closeAsked;
    if (op == ANYLINK_DEV_BUSY && arg != 0ul) ++g_busyAsked;
    return g_close;
}

static void CloseForReboot() {
    ManagerApp* a = NewApp(kModes[0]);
    a->m_ipc.m_attached = true;
    memset(&g_upd, 0, sizeof(g_upd));                   // las escenas dejan copias a medias
    memset(&g_inst, 0, sizeof(g_inst));
    memset(&g_fw, 0, sizeof(g_fw));
    g_busyAsked = 0;
    g_reboots = 0;
    a->RebootConsole();                                 // plugin anterior: directo
    CHECK(g_reboots == 1 && a->m_rebootMs == 0u);
    a->m_ipc.m_pDevRestart = FakeDevRestart;
    g_close = 0x80000000ul;
    a->RebootConsole();
    a->RebootConsole();                                 // dos pulsaciones: una peticion
    CHECK(g_reboots == 1 && g_closeAsked == 1);
    a->TickDevices();
    g_tick += 1000u;
    a->TickDevices();
    CHECK(g_reboots == 1);
    g_close |= 1ul;                                     // todo cerrado
    a->TickDevices();
    CHECK(g_reboots == 2 && a->m_rebootMs == 0u);
    g_close = 0x80000000ul;
    a->RebootConsole();
    g_tick += DEV_CLOSE_WAIT_MS - 1u;
    a->TickDevices();
    CHECK(g_reboots == 2);
    g_tick += 2u;                                       // no termina: vence el plazo
    a->TickDevices();
    CHECK(g_reboots == 3);
    a->RebootConsole();
    g_close = 0ul;                                      // el plugin deja de contestar
    a->TickDevices();
    CHECK(g_reboots == 4);
    g_close = 0x80000001ul;                             // nada que cerrar
    a->RebootConsole();
    CHECK(g_reboots == 5 && a->m_rebootMs == 0u);
    // Mientras se copia, el plugin lo sabe y se le recuerda cada 3 s.
    g_backupBusy = true;
    a->TickDevices();
    a->TickDevices();
    CHECK(g_busyAsked == 1);
    g_tick += 3001u;
    a->TickDevices();
    CHECK(g_busyAsked == 2);
    g_backupBusy = false;
    a->TickDevices();
    CHECK(a->m_busyMs == 0u);
    delete a;
}

// Nada de lo que se pinta depende de como estaba la memoria: la misma pantalla con el objeto
// creado sobre ceros y sobre basura.
// #35: las ultimas filas del menu principal no se iluminaban.
static void HubRows() {
    for (int adv = 0; adv < 2; ++adv) {
        ManagerApp* a = NewApp(kModes[5]);
        Base(*a);
        a->m_advancedMode = adv != 0;
        a->m_screen = SCREEN_HUB;
        for (int i = 0; i < a->HubItemCount(); ++i) {
            a->m_hubIndex = i;
            for (int f = 0; f < 60; ++f) a->UpdateAnimations(0.033f);
            for (int k = 0; k < a->HubItemCount(); ++k) CHECK(k == i ? a->m_hubBarLerp[k] > 0.95f : a->m_hubBarLerp[k] < 0.05f);
        }
        delete a;
    }
}

static void Fresh() {
    std::vector<unsigned long long> want;
    MSetLang(ML_ES);
    Video(kModes[5].w, kModes[5].h, kModes[5].wide);
    void* mem = malloc(sizeof(ManagerApp));
    g_fakeRaster = true;
    for (int pass = 0; pass < 2; ++pass) {
        for (int i = 0; i < SCENES; ++i) {
            memset(mem, pass ? 0x5A : 0, sizeof(ManagerApp));
            ManagerApp* a = new (mem) ManagerApp;
            CHECK(a->m_renderer.Initialize());
            Paint(*a, kScenes[i]);
            const unsigned long long h = Hash();
            if (!pass) want.push_back(h);
            else if (h != want[i]) { ++g_fails; printf("FAIL sin iniciar: %s\n", kScenes[i].name); }
            ++g_checks;
            a->~ManagerApp();
        }
    }
    g_fakeRaster = false;
    free(mem);
}

static int Checks(const char* shots, const char* only) {
    char where[96], path[400];
    for (int m = 0; m < MODES; ++m) {
        for (int large = 0; large < 2; ++large) {
            ManagerApp* a = NewApp(kModes[m]);
            if (large) a->m_renderer.SetScreenPrefs(MANAGER_ASPECT_AUTO, true);
            const bool compact = a->m_renderer.Compact();
            for (int lang = 0; lang < ML_COUNT; ++lang) {
                MSetLang(lang);
                a->m_lang = lang;
                for (int i = 0; i < SCENES; ++i) {
                    sprintf(where, "%s%s %s %s", kModes[m].name, large ? "L" : "", MLangCode(lang), kScenes[i].name);
                    g_where = where;
                    const bool shot = shots && (!only || strstr(where, only)) &&
                                      (only || (m == 0 && !large && (lang == ML_ES || lang == ML_DE || lang == ML_RU)));
                    g_fakeRaster = shot;
                    const int from = Under(*a, kScenes[i]);
                    g_screenTextCount = 0;
                    Paint(*a, kScenes[i]);
                    const int to = g_screenTextCount;
                    CHECK(to > from && to < 1024);
                    Texts(a->m_renderer, from, to, compact);
                    if (compact && CompactFlow::Get().Over() > 0.01f) Fail("la lista pasa del panel", g_screenText[from], NULL);
                    if (shot) {
                        sprintf(path, "%s\\%s%s_%02d%s_%s.bmp", shots, kModes[m].name, large ? "L" : "", i, kScenes[i].name, MLangCode(lang));
                        CHECK(ShotSave(path));
                    }
                }
            }
            delete a;
        }
    }
    g_fakeRaster = false;
    g_where = "";
    HubRows();
    Fresh();
    Trial();
    ExitDash();
    Sounds();
    ModeChange();
    Badges();
    HubHighlight();
    CloseForReboot();
    printf("test_manager_screens: %d comprobaciones, %d fallos\n", g_checks, g_fails);
    return g_fails ? 1 : 0;
}
