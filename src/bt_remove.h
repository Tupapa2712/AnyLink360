// SPDX-License-Identifier: GPL-3.0-or-later
// Retirada del adaptador Bluetooth: lo que hace el worker y el cierre en cadena que hace
// el DPC de USBD. Solo lo incluye usb_bt_driver.cpp; va aparte para que
// tests/host/test_bt_remove.cpp compile este mismo codigo.
#pragma once

static void CancelActiveBtTransfersFromWorker();

// Sin adaptador no queda ningun mando conectado, ni clasico ni LE. Si el LE seguia
// "listo", el juego veia su ultimo estado (palanca o boton pulsado) hasta reconectar.
static void ResetBtPads() {
    BtHid_Reset();
    BleHogp_Reset();
}

// Etapa que debe atender el worker. RemoveDevice puede llegar a mitad de la
// inicializacion o de una recuperacion, y al terminar estas escriben su propia etapa
// encima de REMOVING: sin esto nadie cerraba el adaptador y USBD se quedaba esperando.
// Con el cierre ya empezado no se toca, porque su final escribe la etapa desde el DPC.
static LONG BtRemoval_Stage() {
    const LONG st = InterlockedCompareExchange(&g_drv.stage, 0, 0);
    if (st == USB_STAGE_REMOVING ||
        InterlockedCompareExchange(&g_drv.removing, 0, 0) == 0 ||
        InterlockedCompareExchange(&g_drv.removeCloseStarted, 0, 0) != 0) {
        return st;
    }
    InterlockedExchange(&g_drv.stage, USB_STAGE_REMOVING);
    return USB_STAGE_REMOVING;
}

// Solo el worker, con la etapa en REMOVING. Empieza el cierre una vez.
static void BtRemoval_Service() {
    if (InterlockedCompareExchange(&g_drv.removeCloseStarted, 1, 0) != 0) return;
    if (g_drv.device == NULL) {
        // El acople fallo mientras llegaba la retirada: no hay nada que cerrar.
        InterlockedExchange(&g_drv.removing, 0);
        InterlockedExchange(&g_drv.stage, USB_STAGE_NONE);
        InterlockedExchange(&g_drv.removeCloseStarted, 0);
        return;
    }
    g_drv.btStack.OnControllerReset(); // el adaptador ya no esta
    g_drv.btStack.Reset();
    g_drv.btStack.ResetHidState();
    ResetBtPads();
    ResetAclTxQueues();
    // Cancelar TRBs activos via serializador DPC USBD (nunca en
    // el callback RemoveDevice a DISPATCH_LEVEL).
    CancelActiveBtTransfersFromWorker();
    for (DWORD dw = 0; dw < 250u &&
         (InterlockedCompareExchange(&g_drv.ctrlPending, 0, 0) != 0 ||
          InterlockedCompareExchange(&g_drv.bulkOutPending, 0, 0) != 0); dw += 10u) {
        Sleep(10);
    }
    InterlockedExchange(&g_drv.closeTrbGen, BtCurrentAttachGen());
    if (!PostBtUsbdCall(BT_USBD_OP_CLOSE_BEGIN, g_drv.device, NULL, BT_USBD_TAG_NONE)) {
        // Cola llena: el cierre no quedo pedido. Se repite en la siguiente vuelta.
        InterlockedExchange(&g_drv.removeCloseStarted, 0);
    }
}

static LONG OnCloseCompleteCb(void* /*trb*/, LONG /*status*/) {
    const LONG closeGen = InterlockedCompareExchange(&g_drv.closeTrbGen, 0, 0);
    const LONG curGen = BtCurrentAttachGen();
    if (closeGen != 0 && curGen != 0 && closeGen != curGen) {
        InterlockedIncrement(&g_drv.staleCompletionIgnored);
        DrainBtUsbdCallsFromDpc();
        return 0;
    }
    void* dev = g_drv.device;
    bool told = false; // USBD ya sabe que se solto: no se le avisa dos veces.
    __try {
        if (!dev) return 0;

        u32 ep = g_drv.bulkInHandle;
        if (ep != 0) {
            g_drv.bulkInHandle = 0;
            g_drv.bulkInTrb.endpoint = 0;
            g_drv.closeTrb.endpoint = ep;
            g_drv.closeTrb.savedEndpoint = ep;
            g_drv.closeTrb.flags = 1;
            g_drv.closeTrb.callback = reinterpret_cast<u32>(OnCloseCompleteCb);
            g_drv.p_CloseEndpoint(dev, &g_drv.closeTrb.endpoint);
            return 0;
        }

        ep = g_drv.bulkOutHandle;
        if (ep != 0) {
            g_drv.bulkOutHandle = 0;
            GetBulkOutTrb(0)->endpoint = 0;
            GetBulkOutTrb(1)->endpoint = 0;
            g_drv.closeTrb.endpoint = ep;
            g_drv.closeTrb.savedEndpoint = ep;
            g_drv.closeTrb.flags = 1;
            g_drv.closeTrb.callback = reinterpret_cast<u32>(OnCloseCompleteCb);
            g_drv.p_CloseEndpoint(dev, &g_drv.closeTrb.endpoint);
            return 0;
        }

        ep = g_drv.intrTrb.endpoint;
        if (ep != 0) {
            g_drv.intrTrb.endpoint = 0;
            g_drv.closeTrb.endpoint = ep;
            g_drv.closeTrb.savedEndpoint = ep;
            g_drv.closeTrb.flags = 1;
            g_drv.closeTrb.callback = reinterpret_cast<u32>(OnCloseCompleteCb);
            g_drv.p_CloseEndpoint(dev, &g_drv.closeTrb.endpoint);
            return 0;
        }

        ep = g_drv.ctrlTrb.trb.endpoint;
        if (ep != 0) {
            g_drv.ctrlTrb.trb.endpoint = 0;
            g_drv.closeTrb.endpoint = ep;
            g_drv.closeTrb.savedEndpoint = ep;
            g_drv.closeTrb.flags = 1;
            g_drv.closeTrb.callback = reinterpret_cast<u32>(OnCloseCompleteCb);
            g_drv.p_CloseDefaultEndpoint(dev, &g_drv.closeTrb.endpoint);
            return 0;
        }

        BtSetActiveDevice(NULL);
        InterlockedExchange(&g_drv.resetReenumPending, 0);
        InterlockedExchange(&g_drv.hciReadyStableSinceMs, 0);
        g_drv.adapterInfo.usbAttached = false;
        g_drv.adapterInfo.hciReady = false;
        g_drv.adapterInfo.matchedInterface = 0xFFu;
        g_drv.adapterInfo.firmwareState = BT_FW_NOT_ATTEMPTED;
        memcpy(g_drv.adapterInfo.statusText, "NO ADAPTER", sizeof("NO ADAPTER"));
        g_drv.adapterInfo.reasonText[0] = '\0';
        InterlockedExchange(&g_drv.intrArmed, 0);
        InterlockedExchange(&g_drv.intrDepth, 0);
        InterlockedExchange(&g_drv.intrAgain, 0);
        InterlockedExchange(&g_drv.intrArmPosted, 0);
        InterlockedExchange(&g_drv.bulkInArmed, 0);
        InterlockedExchange(&g_drv.bulkInArmPosted, 0);
        InterlockedExchange(&g_drv.ctrlPending, 0);
        InterlockedExchange(&g_drv.bulkOutPending, 0);
        InterlockedExchange(&g_drv.bulkOutSlotBusy[0], 0);
        InterlockedExchange(&g_drv.bulkOutSlotBusy[1], 0);
        InterlockedExchange(&g_drv.removing, 0);
        InterlockedExchange(&g_drv.removeCloseStarted, 0);
        InterlockedExchange(&g_drv.deviceAttachLock, 0);
        InterlockedExchange(&g_drv.attachedViaColdBoot, 0);
        InterlockedExchange(&g_drv.lastInquiryTimedOut, 0);
        InterlockedExchange(&g_drv.stage, USB_STAGE_NONE);
        const bool hasPendingNew = (InterlockedCompareExchange(&g_drv.pendingAttachFlag, 0, 0) != 0) ||
                                   (g_drv.pendingAttachDevice != NULL);
        if (hasPendingNew) {
            InterlockedExchange(&g_drv.transitionLogPending, 1);
        } else {
            InterlockedExchange(&g_drv.detachLogPending, 1);
        }
        InterlockedExchange(&g_drv.adapterChangedForUi, 1);
        if (g_drv.p_RemoveDeviceComplete) {
            told = true;
            g_drv.p_RemoveDeviceComplete(dev);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        BtSetActiveDevice(NULL);
        InterlockedExchange(&g_drv.hciReadyStableSinceMs, 0);
        InterlockedExchange(&g_drv.removing, 0);
        InterlockedExchange(&g_drv.removeCloseStarted, 0);
        InterlockedExchange(&g_drv.deviceAttachLock, 0);
        InterlockedExchange(&g_drv.stage, USB_STAGE_NONE);
        if (dev && !told && g_drv.p_RemoveDeviceComplete) {
            g_drv.p_RemoveDeviceComplete(dev);
        }
    }
    DrainBtUsbdCallsFromDpc();
    return 0;
}
