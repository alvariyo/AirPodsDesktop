# Controles de los AirPods en Windows

Esta rama experimental añade **Controles de los AirPods** al menú del icono de AirPodsDesktop. La ventana permite consultar los auriculares que están vinculados en la aplicación. La versión oficial 0.7.0 no incluye este panel.

![Controles de los AirPods en español con dos auriculares y el estuche](../Assets/Controls-Light-ES.png)

La captura usa dispositivos y datos de prueba. [Compilación para Windows x64](https://github.com/alvariyo/AirPodsDesktop/actions/runs/50505237893) · [Pruebas del complemento](https://github.com/alvariyo/AirPodsDesktop/actions/runs/50505580617). También hay una [vista en modo oscuro](../Assets/Controls-Dark-ES.png).

## Probar el panel sin modificar la instalación

1. En [GitHub Actions](https://github.com/alvariyo/AirPodsDesktop/actions/workflows/windows.yml?query=branch%3Afeature%2Fairpods-pro-controls), abre una ejecución completa con resultado satisfactorio de la rama `feature/airpods-pro-controls`. Los paquetes de prueba caducan a los 30 días. Para generarlos de nuevo, ejecuta el flujo **Windows** sobre esa rama y deja desmarcada la opción de compilar solo el complemento.
2. Descarga el archivo de AirPodsDesktop en **Artifacts** con tu sesión de GitHub iniciada. Extrae el ZIP que termina en `win64-portable.zip` en una carpeta independiente. Conserva todos los archivos de la carpeta. La compilación de pruebas usa la numeración de la base oficial, no está firmada y consulta las versiones del fork.
3. En el menú del icono de la aplicación instalada, pulsa **Salir**. Ejecuta `AirPodsDesktop.exe` de la carpeta portable. Ambas versiones usan los mismos ajustes de usuario y solo puede ejecutarse una a la vez.
4. Si tienes varios pares, ve a **Configuración → Funciones** y elige los AirPods en la lista de conexión rápida. Pulsa **Usar este dispositivo para mostrar la batería** si aparece. El botón se oculta cuando el par ya coincide.
5. Conecta los AirPods a Windows. Haz clic derecho en el icono de la bandeja y selecciona **Controles de los AirPods**. Con Bluetooth normal verás los datos disponibles, la batería aproximada en pasos de 10 puntos y el estado de cada auricular. Una raya indica que falta una lectura. El estuche puede dejar de comunicar la batería al cerrarse.

Para volver a la aplicación instalada, sal de la versión portable y abre AirPodsDesktop desde Inicio. No hace falta desvincular los auriculares en Windows.

## Controles avanzados opcionales

Requieren el servicio de WPods y una copia de su cliente 0.4.5 con el [complemento de esta rama](../Integrations/WPods/README.md). El cliente oficial por sí solo no expone este canal. La aplicación base funciona aunque no se instale WPods.

**Antes de decidir si usas WPods**, revisa [los requisitos del proyecto](https://github.com/FPNDev/wpods#before-you-install). El servicio toma el control del adaptador Bluetooth físico y presenta uno virtual a Windows. Esto afecta a los demás periféricos Bluetooth. El panel de AirPodsDesktop no instala el servicio ni controladores.

Si ya tienes WPods 0.4.5 funcionando, sal de su cliente sin detener el servicio y copia su carpeta completa de programa en otra ubicación privada. Sustituye únicamente `WPods.dll` en la copia por la del paquete **WPods-0.4.5-optional-client**. Inicia `WPods.exe` de esa copia con tu usuario habitual. Mantén seleccionados los mismos AirPods en ambas aplicaciones. Para desactivar la integración, cierra la copia y vuelve al cliente original. No mezcles la DLL con otras versiones.

| Función | Comportamiento |
| --- | --- |
| Modo de escucha | Cambia entre cancelación, ambiente, adaptativo y desactivado según los modos permitidos. |
| Conversación y volumen | Activa la detección de conversación y el volumen personalizado cuando los auriculares comunican su estado. |
| Detección de oído | Ajusta el sensor. Si las dos aplicaciones pausan la reproducción al mismo tiempo, deja la pausa automática a cargo de una sola. |
| Micrófono | Permite elegir un lado y un modo de procesamiento de WPods. En la aplicación de llamadas selecciona la entrada A2DP de WPods para usar el micrófono estéreo compatible. El panel no cambia la entrada predeterminada de Windows. |
| Frecuencia cardíaca | Pulsa **Iniciar** para pedir una lectura en los Pro 3 y **Detener** para finalizar. El panel no guarda un historial. |
| Batería | Con el complemento activo se muestran los porcentajes comunicados por la sesión de WPods. Si se pierde la conexión, el panel vuelve a los anuncios Bluetooth disponibles. |

## Si faltan los controles

- **Esperando a los AirPods** significa que aún no hay datos. Comprueba el dispositivo vinculado y el audio de Windows.
- **Bluetooth · batería aproximada** indica que el panel usa anuncios Bluetooth. Comprueba que has ejecutado la copia compatible del cliente, que el servicio está activo y que el par coincide.
- Si WPods usa otros auriculares, selecciona el mismo par. La aplicación descarta los datos del otro par y evita enviarle órdenes.

## Alcance de las pruebas

La integración tiene pruebas de interfaz en Qt con un servidor local simulado y pruebas del canal de WPods con dos sesiones simuladas. El código de la DLL se compila con el cliente real de WPods 0.4.5. Los resultados automáticos no certifican la compatibilidad con cada adaptador, versión de firmware o dispositivo de audio.
