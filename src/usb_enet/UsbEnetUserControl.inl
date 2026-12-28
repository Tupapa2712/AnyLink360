// SPDX-License-Identifier: GPL-2.0-only
// Portado de CUsbEnet/NetUsb360 (ver CREDITS.md) y modificado por AnyLink 360:
// el original esperaba sin limite a ControlEvent en un hilo ajeno (NicGetOpt /
// NicSetOpt) y volvia al acabar la primera etapa de la operacion PHY.
// Aparte del .cpp para que tests/host/test_enet_user_control.cpp compile este codigo.

enum { UserControlLimitMs = 2000, UserControlStepMs = 100 };
static const NTSTATUS UserControlTimedOut = static_cast<NTSTATUS>(0xC00000B5); // STATUS_IO_TIMEOUT

// Suelta NicLock, espera un paso y vuelve a tomarlo. FALSE si se acabo el plazo.
static bool WaitUserControlStep(CUsbEnet* Device, DWORD Start) {
	if (AnyLink_NowMs() - Start >= UserControlLimitMs)
		return false;

	LARGE_INTEGER Step;
	Step.QuadPart = -static_cast<LONGLONG>(UserControlStepMs) * 10000;

	KeEnterCriticalRegion();
	NULL_OWNER_THREAD(Device);
	KfReleaseSpinLock(&Device->NicLock, Device->PreviousIrql);

	KeWaitForSingleObject(&Device->ControlEvent, Executive, KernelMode, FALSE, &Step);

	NicBaseTakeLock(Device);
	KeLeaveCriticalRegion();
	return true;
}

NTSTATUS __fastcall CUsbEnet::PrepareForUserControlTransfer() {
	USBENET_LOG("PrepareForUserControlTransfer this=%p", this);
	TRAP_THREAD(LockOwnerThread);

	if ((Flags & (USBENET_STATE_RESETTING | USBENET_STATE_STOPPING)) != 0)
		return STATUS_DEVICE_REMOVED;

	const DWORD Start = AnyLink_NowMs();

	while ((Flags & USBENET_STATE_CAN_USER_TRANSFER) != 0) {
		if ((Flags & USBENET_STATE_TRANSFER_IN_PROGRESS) != 0) {
			DbgPrint("[usbenet]: Can't intiate another user control transfer, one already in progress!\n");
			return STATUS_DEVICE_BUSY;
		}

		Flags |= USBENET_STATE_TRANSFER_IN_PROGRESS;
		const bool InTime = WaitUserControlStep(this, Start);
		Flags &= ~USBENET_STATE_TRANSFER_IN_PROGRESS;

		// La transferencia en vuelo no es nuestra: se deja como esta.
		if (!InTime || !DeviceAttached || (Flags & (USBENET_STATE_RESETTING | USBENET_STATE_STOPPING)) != 0)
			return STATUS_DEVICE_BUSY;
	}

	// Otro hilo puede haber entrado mientras se esperaba sin NicLock.
	if ((Flags & USBENET_STATE_ACTIVE) != 0)
		return STATUS_DEVICE_BUSY;

	Flags |= USBENET_STATE_ACTIVE;
	return STATUS_SUCCESS;
}

NTSTATUS __fastcall CUsbEnet::WaitForUserControlTransferResult() {
	USBENET_LOG("WaitForUserControlTransferResult this=%p", this);
	TRAP_THREAD(LockOwnerThread);
	TRAP_ASSERT((Flags & USBENET_STATE_ACTIVE) != 0);

	NTSTATUS Status = STATUS_SUCCESS;
	const DWORD Start = AnyLink_NowMs();

	// Una operacion PHY son varias transferencias seguidas (tomar el bus MII,
	// leer o escribir, soltarlo) y cada una senala ControlEvent.
	while ((Flags & (USBENET_STATE_PHY_READ_IN_PROGRESS | USBENET_STATE_PHY_WRITE_IN_PROGRESS)) != 0) {
		if (!DeviceAttached || (Flags & (USBENET_STATE_RESETTING | USBENET_STATE_STOPPING)) != 0) {
			Status = STATUS_DEVICE_REMOVED;
			break;
		}

		if (!WaitUserControlStep(this, Start)) {
			// ControlRequest sigue en vuelo; USBENET_STATE_CAN_USER_TRANSFER
			// impide que nadie lo reutilice hasta que USBD lo devuelva.
			DbgPrint("[usbenet]: User PHY operation did not finish in %u ms.\n", UserControlLimitMs);
			Status = UserControlTimedOut;
			break;
		}
	}

	Flags &= ~USBENET_STATE_ACTIVE;
	return Status;
}
