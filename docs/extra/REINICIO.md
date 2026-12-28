# Reinicio de dispositivos (X10)

Por qué a veces hay que desenchufar el adaptador tras reiniciar la consola, y qué hace AnyLink. **Nada de esto está probado en consola.**

## Causa

Al reiniciar en caliente los puertos USB conservan la corriente: el adaptador no arranca de cero.

| Dispositivo | Demostrado con los logs de la 5.3.0 | Supuesto |
|---|---|---|
| Bluetooth (RTL8761BU) | Un arranque con `HCI_Reset` sin respuesta. Dos resets USB lo reenumeraron, pero siguió mudo. En los tres arranques en que contestó, había perdido la corriente. | Se queda así porque la consola se reinicia con enlaces abiertos y sin `HCI_Reset`. |
| Ethernet (RTL8153) | Se inició bien en los cuatro arranques; en tres, tras ofrecer otra vez el puerto (`ENET-COLD`). | Que falle alguna vez por lo mismo. |
| Wi-Fi, audio y mandos USB | Nada: no hay logs con ese fallo. | — |

Un reset USB no quita la corriente. AnyLink no tiene una forma comprobada de cortarla: si un adaptador no vuelve, hay que apagar, desenchufarlo 10 segundos y encender.

## Qué se hace

- **Antes de reiniciar desde el Manager** (también tras instalar o actualizar): el plugin cierra los enlaces Bluetooth sin retenerlos, manda `HCI_Reset` y para Ethernet y Wi-Fi. El Manager espera 3,5 s como mucho y reinicia siempre. Si el reinicio no llega, el Bluetooth vuelve solo a los 15 s; la red, no. Se apaga con `reboot_close=0`.
- **"Reiniciar dispositivos"**, en Configuración del Manager y en el panel de la Guía (pestañas Bluetooth y Wi-Fi). Reset USB de uno en uno y siempre con pregunta. Lógica: `src/dev_restart.h`.
- **Puerto que no contesta al encender (#73, X8A).** Si no aparece ningún adaptador Bluetooth y un puerto sin driver no responde, se vuelve a ofrecer a la consola una vez por arranque, sin reset. La identidad que la consola guarda de él puede ser de otro aparato.
- **Por lo demás, al arrancar no hay nada nuevo.** No hay una señal fiable, anterior al fallo, de que un adaptador venga mal. La recuperación que ya existía actúa cuando `HCI_Reset` no contesta.

## Qué no se toca

Hubs, memorias y discos, lo que tenga una parte de otro driver, mandos de Xbox 360, los de Xbox One y el móvil por USB. En modo Cloud, en una sesión de nube, durante el arranque del Bluetooth y con una descarga o copia en marcha no se reinicia nada. En Cloud tampoco se cierra nada antes de reiniciar.

El cierre solo ocurre al reiniciar desde el Manager: con Aurora, el botón de la consola u otro programa, no. La primera actualización desde una versión sin esta función tampoco lo hace: el plugin que está en marcha es el viejo.
