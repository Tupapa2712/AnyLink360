// SPDX-License-Identifier: GPL-3.0-or-later
// Excepciones de test_dpc_paths.cpp: { funcion, llamada, motivo }.
{ "PostBtUsbdCall", "Sleep", "solo con el IRQL por debajo de DISPATCH; en un DPC vacia la cola o devuelve false" },
{ "OnPowerDown", "WaitForMark", "solo con el IRQL por debajo de DISPATCH, 150 ms como mucho" },
{ "CloudExitFix_OnTitleTerminate", "LogFlush", "aviso de cierre de titulo del kernel: solo a IRQL 0, una vez por salida; 100 ms como mucho" },
{ "ExitDiag_Leaving", "LogFlush", "solo con diag_verbose=1, en Cloud y por debajo de DISPATCH; 100 ms como mucho" },
{ "ForgetUser", "KeDelayExecutionThread", "sale antes si el IRQL no es 0; desde el aviso, solo con early_notify" },
{ "ForgetUser", "ExFreePool", "sale antes si el IRQL no es 0" },
