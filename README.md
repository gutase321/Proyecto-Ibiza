# Proyecto Ibiza

Ibiza es una mascota virtual compartida hecha con dos ESP32-S3. 

La idea principal es que los dos dispositivos representen a la misma mascota. Las acciones realizadas en uno se sincronizan con el otro mediante Firebase, pero el juego también puede seguir funcionando aunque no tenga Internet.

Este proyecto empezó como una mascota virtual sencilla, pero poco a poco fui agregando sincronización, funcionamiento offline, persistencia local, portal para configurar Wi-Fi y recuperación automática de conexión.

Actualmente esta versión corresponde a la **V1.0 estable**.

## Características principales

* Mascota virtual compartida entre dos dispositivos.
* Sincronización en tiempo real mediante Firebase Realtime Database.
* Funcionamiento offline.
* Guardado local usando NVS/Preferences.
* Recuperación automática al regresar Wi-Fi o Internet.
* Portal Wi-Fi para configurar una nueva red.
* Pantalla OLED de 128 × 64 píxeles.
* Cinco botones físicos.
* Sensor LDR para detectar luz y cambiar automáticamente entre día y noche.
* Eventos especiales, como Navidad y cumpleaños.
* Sistema de sueño.
* Barras de hambre, felicidad y sueño.
* Sincronización mediante revisiones para evitar sobrescribir datos nuevos con datos antiguos.
* Funcionamiento continuo aunque Firebase no esté disponible.

## Idea del proyecto

La mascota se comparte entre dos personas.

Cada persona tiene un dispositivo, pero ambos representan a la misma mascota. Cuando alguien realiza una acción, el cambio se guarda localmente y después se sincroniza con Firebase.

Si uno de los dispositivos pierde Internet, puede seguir funcionando normalmente. Las acciones quedan guardadas y se sincronizan cuando regresa la conexión.

La idea es que la nube ayude a mantener sincronizados los dispositivos, pero que el juego no dependa completamente de Internet.

## Hardware usado

* 2 × ESP32-S3 Supermini.
* Pantalla OLED SSD1306 de 0.96 pulgadas.
* Resolución de 128 × 64 píxeles.
* 5 botones.
* LDR GL5537.
* Resistencia de 10 kΩ para el divisor de voltaje del LDR.
* PCB diseñada para el proyecto.
* Alimentación por USB.

## Pines

| Componente | GPIO |
| ---------- | ---: |
| OLED SDA   |    1 |
| OLED SCL   |    2 |
| LDR        |    6 |
| Botón A    |    9 |
| Botón B    |   10 |
| Botón P    |   11 |
| Botón M    |   12 |
| Botón Z    |   13 |

No es recomendable cambiar los pines sin revisar también el esquemático y la PCB.

## Estructura del proyecto

PROYECTO_IBIZA/
├── hardware/
│   ├── Esquematico.pdf
│   └── ibiza.stl
├── include/
│   ├── AppConfig.h
│   ├── ConnectivityManager.h
│   ├── Globals.h
│   ├── Graphics.h
│   ├── Logic.h
│   ├── Network.h
│   ├── StateStorage.h
│   └── secrets/
│       └── Credentials.example.h
├── src/
│   ├── ConnectivityManager.cpp
│   ├── Graphics.cpp
│   ├── Logic.cpp
│   ├── main.cpp
│   ├── Network.cpp
│   └── StateStorage.cpp
├── .gitignore
├── platformio.ini
└── README.md

## Organización del código

### `main.cpp`

Se encarga de iniciar el hardware, leer los botones y coordinar las diferentes partes del juego.

### `Logic.cpp`

Contiene las reglas principales de la mascota, como:

* hambre;
* felicidad;
* sueño;
* acciones;
* cambios de estadísticas;
* paso del tiempo.

### `Graphics.cpp`

Contiene los dibujos, menús, animaciones y elementos que aparecen en la pantalla OLED.

### `Network.cpp`

Se encarga de:

* Firebase;
* autenticación;
* lectura y escritura del estado;
* stream en tiempo real;
* sincronización entre dispositivos;
* recuperación de conexión.

### `ConnectivityManager.cpp`

Se encarga de:

* conexión Wi-Fi;
* reconexión;
* portal de configuración;
* modo punto de acceso;
* cambio de red.

### `StateStorage.cpp`

Guarda y recupera el estado local usando NVS/Preferences.

Esto permite que la mascota no pierda su estado al reiniciar o quedarse sin Internet.

---

## Funcionamiento offline

Una de las partes principales del proyecto es que el dispositivo no deja de funcionar cuando se pierde Internet.

El flujo general es:

Se pierde Internet
→ el juego sigue funcionando
→ las acciones se guardan localmente
→ el estado queda pendiente de sincronización
→ regresa Internet
→ Firebase se recupera
→ los dispositivos vuelven a sincronizarse

El portal Wi-Fi también puede abrirse si el dispositivo no logra conectarse a una red.

El nombre del punto de acceso usa un formato parecido a:

IBIZA-XXXXXX

Cada ESP genera un nombre diferente usando parte de su identificador.

## Sincronización

Los dos dispositivos utilizan Firebase Realtime Database para compartir el estado.

Cada cambio genera una revisión compuesta por:

revTs
revSeq
revDev

Estas revisiones ayudan a saber cuál estado es más reciente.

La sincronización usa una estrategia llamada **last-write-wins**.

Esto significa que, si los dos dispositivos cambian mientras están desconectados, al volver a conectarse gana el estado con la revisión más nueva.

Los estados no se mezclan estadística por estadística. Se adopta el snapshot completo que resulte ganador.

## Ejemplo de conflicto offline

Puede ocurrir algo como esto:

Dispositivo A:
sleep = true
la mascota duerme y pierde pocas estadísticas

Dispositivo B:
sleep = false
la mascota sigue despierta y pierde estadísticas normalmente

Cuando ambos se vuelven a conectar, uno de los dos estados debe ganar.

El sistema elige el estado con la revisión más reciente y después ambos dispositivos vuelven a quedar sincronizados.

Este comportamiento es intencional, ya que la idea es que las dos personas estén al pendiente de la misma mascota.

## Cambios manuales en Firebase

Cambiar únicamente una barra o estadística desde Firebase puede no producir ningún cambio en el dispositivo.

Para que el firmware acepte un estado remoto, este debe tener una revisión superior a la revisión local.

Esto evita que datos viejos o modificaciones incompletas sobrescriban un estado más reciente.

## Configuración de Firebase

Para utilizar el proyecto se necesita:

1. Crear un proyecto en Firebase.
2. Activar Realtime Database.
3. Activar Authentication.
4. Habilitar autenticación mediante correo y contraseña.
5. Crear un usuario para los dispositivos.
6. Configurar las reglas de la base de datos.
7. Crear el archivo local de credenciales.

La ruta usada para guardar el estado tiene una estructura similar a:

/pets/<PET_ID>/state

## Credenciales

El repositorio no incluye credenciales reales.

Dentro de:

include/secrets/

se encuentra:

Credentials.example.h

Se debe copiar y renombrar como:

Credentials.h

Después se agregan los datos del proyecto de Firebase.

Ejemplo:

#define DEFAULT_WIFI_SSID ""

#define DEFAULT_WIFI_PASSWORD ""

#define FIREBASE_API_KEY ""

#define FIREBASE_DATABASE_URL ""

#define FIREBASE_USE_TEST_MODE false

#define FIREBASE_USER_EMAIL ""

#define FIREBASE_USER_PASSWORD ""

#define PET_ID ""

## Compilación

El proyecto utiliza PlatformIO.

Para compilar:

pio run

Para subirlo al ESP32-S3:

pio run -t upload

Para abrir el monitor serial:

pio device monitor

La velocidad del monitor es:

115200 baud

## Dependencias

Las dependencias principales son:

lib_deps =
    adafruit/Adafruit SSD1306 @ ^2.5.13
    adafruit/Adafruit GFX Library @ ^1.11.11
    https://github.com/mobizt/Firebase-ESP-Client.git

PlatformIO las descarga automáticamente al compilar.

## Pruebas realizadas para la V1.0

La V1.0 fue probada físicamente con dos ESP32-S3.

Entre las pruebas realizadas están:

* Arranque con Internet.
* Arranque sin Internet.
* Arranque sin Wi-Fi.
* Funcionamiento offline.
* Recuperación automática de Wi-Fi.
* Recuperación automática de Firebase.
* Apertura automática del portal.
* Apertura manual del portal.
* Cierre y reapertura del portal.
* Sincronización de un dispositivo al otro.
* Sincronización en ambos sentidos.
* Cambios realizados mientras un dispositivo estaba offline.
* Cambios realizados en ambos dispositivos mientras estaban offline.
* Persistencia después de reiniciar.
* Persistencia después de desconectar la alimentación.
* Recuperación del stream de Firebase.
* Prueba continua de 24 horas.

Durante la prueba de 24 horas:

* no hubo congelamientos;
* no hubo reinicios espontáneos;
* no aparecieron watchdogs;
* ambos dispositivos permanecieron sincronizados;
* el juego siguió funcionando normalmente.

Esto no significa que sea imposible encontrar algún caso muy específico, pero actualmente no se conocen fallos críticos.

## Estado actual

La versión actual es:

V1.0.0

Esta versión se considera estable bajo las pruebas realizadas.

La prioridad de esta versión fue asegurar:

* estabilidad;
* funcionamiento offline;
* sincronización;
* persistencia;
* recuperación de red;
* recuperación de Firebase.

## Futuras versiones

Algunas ideas para versiones posteriores son:

* agregar sonidos con el buzzer;
* más animaciones;
* nuevas expresiones;
* más eventos;
* nuevos minijuegos;
* más interacciones;
* objetos o inventario;
* mejoras en la experiencia del usuario;
* posibles actualizaciones OTA.

Estas funciones no forman parte de la V1.0 porque primero quería terminar una versión estable antes de seguir agregando cosas.

## Archivos de hardware

En la carpeta:

hardware/

se incluyen:

* el esquemático del proyecto;
* el archivo STL de la carcasa.

## Nota

Este proyecto fue hecho principalmente para aprender y experimentar con:

* ESP32-S3;
* sistemas embebidos;
* Firebase;
* sincronización;
* funcionamiento offline;
* persistencia;
* Wi-Fi;
* diseño de PCB;
* programación de interfaces gráficas pequeñas.

La intención es seguir mejorándolo después de cerrar esta primera versión estable.
