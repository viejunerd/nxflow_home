// SPDX-License-Identifier: GPL-2.0-only
// The icons' screens in Spanish: see tr.h.
#include "tr.h"

#include <stddef.h>
#include <string.h>

bool tr_spanish = false;

static const char *const kSpanish[][2] = {
    {"No icons made yet", "Aún no hay iconos"},
    {"In nx2-flow, open a game's options and choose Library, HOME icon. The games it makes an icon for are listed here.",
     "En nx2-flow, abre las opciones de un juego y elige Biblioteca, Icono en HOME. Aquí aparecen los juegos para los que hace un icono."},
    {"Moved: A reinstalls", "Movido: A lo reinstala"},
    {"On HOME", "En HOME"},
    {"Its LayeredFS is on.", "Su LayeredFS está activado."},
    {"Its LayeredFS isn't on (kaiHEN 20261201.1 or newer).", "Su LayeredFS no está activado (kaiHEN 20261201.1 o posterior)."},
    {"On the SD card.", "En la tarjeta SD."},
    {"Not on the SD card. Put your own console's at SD:/switch/prod.keys.",
     "No está en la tarjeta SD. Pon el de tu propia consola en SD:/switch/prod.keys."},
    {"%s. Y: choose another.", "%s. Y: elegir otro."},
    {"Not chosen. Y: choose one of yours.", "Sin elegir. Y: elige uno de los tuyos."},
    {"Switch 2 game for the permissions", "Juego de Switch 2 para los permisos"},
    {"Installing titles that aren't Nintendo's can get a console banned. Stay offline, and have a backup. It is experimental: an icon "
     "may not open.",
     "Instalar títulos que no son de Nintendo puede hacer que se banee una consola. No te conectes a internet y ten una copia de "
     "seguridad. Es experimental: puede que un icono no se abra."},
    {"After the console restarts, start kaiHEN before opening an icon.", "Después de reiniciar la consola, inicia kaiHEN antes de abrir un icono."},
    {"Don't turn off the console.", "No apagues la consola."},
    {"Unnamed game", "Juego sin nombre"},
    {"Use this game", "Usar este juego"},
    {"Back", "Atrás"},
    {"Back to nx2-flow", "Volver a nx2-flow"},
    {"OK", "Aceptar"},
    {"Put on HOME", "Poner en HOME"},
    {"Take off HOME", "Quitar de HOME"},
    {"Another Switch 2 game", "Otro juego de Switch 2"},
    {"Cancel", "Cancelar"},
    {"Icons on the HOME menu", "Iconos en el menú HOME"},
    {"%d of %d chosen", "%d de %d elegidos"},
    {"%d made by nx2-flow", "%d hechos por nx2-flow"},
    {"Tick", "Marcar"},
    {"None", "Ninguno"},
    {"All", "Todos"},
    {"Switch 2 game", "Juego de Switch 2"},
    {"Take off", "Quitar"},
    {"Switch 2 games", "Juegos de Switch 2"},
    {"Looking for the Switch 2 games on this console", "Buscando los juegos de Switch 2 de esta consola"},
    {"No Switch 2 game found", "No se encontró ningún juego de Switch 2"},
    {"An icon takes its permissions from a Switch 2 game of yours, and none is installed on this console. Any will do, also a free "
     "demo. A game card has to be in the console.",
     "Un icono toma sus permisos de un juego de Switch 2 tuyo, y no hay ninguno instalado en esta consola. Vale cualquiera, también "
     "una demo gratuita. Una tarjeta de juego tiene que estar en la consola."},
    {"Choose a Switch 2 game", "Elige un juego de Switch 2"},
    {"The icons take their permissions and memory from a Switch 2 game installed on this console. Choose the one you open the "
     "homebrew menu with, if it runs your games well. Nothing of it is changed.",
     "Los iconos toman sus permisos y su memoria de un juego de Switch 2 instalado en esta consola. Elige con el que abres el menú "
     "homebrew, si tus juegos van bien con él. No se cambia nada de él."},
    {"prod.keys is needed", "Hace falta prod.keys"},
    {"An icon is installed with the header key of your console's keys file. Put your own console's at SD:/switch/prod.keys and come "
     "back here.",
     "Un icono se instala con la clave de cabecera del archivo de claves de tu consola. Pon el de tu propia consola en "
     "SD:/switch/prod.keys y vuelve aquí."},
    {"kaiHEN's LayeredFS is needed", "Hace falta el LayeredFS de kaiHEN"},
    {"Icons need kaiHEN 20261201.1 or newer with its LayeredFS on, and it isn't on now. Turn it on in kaiHEN and come back here.",
     "Los iconos necesitan kaiHEN 20261201.1 o posterior con su LayeredFS activado, y ahora no lo está. Actívalo en kaiHEN y vuelve "
     "aquí."},
    {"One step first", "Antes, un paso"},
    {"%s\n\nThen start kaiHEN, open nx2-flow and come back here: this is only needed once. Nothing was put on HOME yet.",
     "%s\n\nDespués inicia kaiHEN, abre nx2-flow y vuelve aquí: solo hace falta una vez. Aún no se ha puesto nada en HOME."},
    {"Put %d icons on HOME?", "¿Poner %d iconos en HOME?"},
    {"Put %s on HOME?", "¿Poner %s en HOME?"},
    {"Permissions from: %s.\n\nEach icon is a small title installed in system memory that opens nx2-flow and starts its game; the game "
     "isn't copied.%s kaiHEN's signature patches are turned on for them.\n\nInstalling titles that aren't Nintendo's can get this "
     "console banned. Stay offline.",
     "Permisos de: %s.\n\nCada icono es un pequeño título instalado en la memoria del sistema que abre nx2-flow e inicia su juego; el "
     "juego no se copia.%s Los parches de firma de kaiHEN se activan para ellos.\n\nInstalar títulos que no son de Nintendo puede "
     "hacer que se banee esta consola. No te conectes a internet."},
    {" Those on HOME already are made again.", " Los que ya están en HOME se vuelven a hacer."},
    {"Icon %d of %d: %s", "Icono %d de %d: %s"},
    {"Starting", "Empezando"},
    {"Not all the icons are on HOME", "No todos los iconos están en HOME"},
    {"The icons aren't on HOME", "Los iconos no están en HOME"},
    {"The icon isn't on HOME", "El icono no está en HOME"},
    {"%s\n\n%d put on HOME, %d not. SD:%s has the details.", "%s\n\n%d puestos en HOME, %d no. SD:%s tiene los detalles."},
    {"On the HOME menu", "En el menú HOME"},
    {"%d icons are on the HOME menu. Press HOME to see them: to open one, close this game first.",
     "%d iconos están en el menú HOME. Pulsa HOME para verlos: para abrir uno, cierra antes este juego."},
    {"%s is on the HOME menu. Press HOME to see it: to open it, close this game first.",
     "%s está en el menú HOME. Pulsa HOME para verlo: para abrirlo, cierra antes este juego."},
    {"Taking it off the HOME menu", "Quitándolo del menú HOME"},
    {"Taken off the HOME menu", "Quitado del menú HOME"},
    {"%s is no longer on the HOME menu. The game is still in nx2-flow.", "%s ya no está en el menú HOME. El juego sigue en nx2-flow."},
    {"Still on the HOME menu", "Sigue en el menú HOME"},
    {"Game deleted", "Juego borrado"},
    {"%s is no longer on the card nor on the HOME menu.", "%s ya no está en la tarjeta ni en el menú HOME."},
    {"The game is deleted, but nx2-flow is open from its icon now, and the console can't take off what is open. Close it, open nx2-flow "
     "another way and take it off there: any game's options, Library, HOME icons of all games, and the minus button on it.",
     "El juego está borrado, pero ahora mismo nx2-flow está abierto desde su icono, y la consola no puede quitar lo que está abierto. "
     "Ciérralo, abre nx2-flow de otra forma y quítalo ahí: opciones de cualquier juego, Biblioteca, Iconos en HOME de todos los juegos, "
     "y el botón menos sobre él."},
    {"Reading the game's permissions", "Leyendo los permisos del juego"},
    {"That game can't be used", "Ese juego no se puede usar"},
    {"Take %s off HOME?", "¿Quitar %s de HOME?"},
    {"Its icon is uninstalled. The game, its options and its saves stay in nx2-flow.",
     "Se desinstala su icono. El juego, sus opciones y sus partidas se quedan en nx2-flow."},
    {"Reading the SD card", "Leyendo la tarjeta SD"},
    {"The console refuses to read any game's permissions until it restarts (%s). Turn it off and on again, start kaiHEN and come "
     "back here.",
     "La consola se niega a leer los permisos de ningún juego hasta que se reinicie (%s). Apágala y enciéndela, inicia kaiHEN y "
     "vuelve aquí."},
    {"%s's permissions couldn't be read (%s). A game card has to be in the console, and an archived game has to be downloaded again. "
     "Otherwise, choose another game.",
     "No se pudieron leer los permisos de %s (%s). Una tarjeta de juego tiene que estar en la consola, y un juego archivado hay que "
     "volver a descargarlo. Si no, elige otro juego."},
    {"The game", "este juego"},
    {"The SD card can't be written (%s).", "No se puede escribir en la tarjeta SD (%s)."},
    {"Making the icon's title", "Creando el título del icono"},
    {"System memory can't be opened for installing (%s).", "No se puede abrir la memoria del sistema para instalar (%s)."},
    {"The installed games can't be listed (%s).", "No se pueden listar los juegos instalados (%s)."},
    {"No free title id was found for this icon.", "No se encontró un id de título libre para este icono."},
    {"prod.keys isn't on the SD card (SD:/switch/prod.keys).", "prod.keys no está en la tarjeta SD (SD:/switch/prod.keys)."},
    {"nx2-flow's own path can't be used (%s).", "No se puede usar la ruta de nx2-flow (%s)."},
    {"Choose first the Switch 2 game the icons take their permissions from.",
     "Elige primero el juego de Switch 2 del que los iconos toman sus permisos."},
    {"The icon's title couldn't be made: %s", "No se pudo crear el título del icono: %s"},
    {"It isn't on the HOME menu.", "No está en el menú HOME."},
    {"Stopped.", "Detenido."},
    {"Copying game data (%d of %d)", "Copiando los datos del juego (%d de %d)"},
    {"Writing the game data failed (%s).", "Falló la escritura de los datos del juego (%s)."},
    {"Adding the game to HOME", "Añadiendo el juego a HOME"},
    {"Writing the new control data failed (%s).", "Falló la escritura de los nuevos datos de control (%s)."},
};

const char *tr_text(const char *en) {
    if (!tr_spanish || !en) return en;
    for (size_t i = 0; i < sizeof(kSpanish) / sizeof(kSpanish[0]); i++)
        if (!strcmp(kSpanish[i][0], en)) return kSpanish[i][1];
    return en;
}
