/*
 * ESP001.cpp
 *
 * Implementación del driver C++ no bloqueante para el ESP-001
 * Se integra con la clase 'serialCom'.
 *
 * Profesor - 2024
 */

#include "ESP001.h"
#include <string.h> // Para strstr, strcmp, strncpy
#include <stdio.h>  // Para sprintf, sscanf
#include <stdlib.h> // Para atoi

// NOTA: Tu 'Systick.cpp' no expone un contador de ticks global.
// Para los timeouts, esta clase cuenta los llamados a su propio handler,
// asumiendo que el SysTick_Handler lo llama cada 1ms.
// 'lastSystick' es el contador de ms.

ESP001::ESP001(serialCom& port) :
    PerifericoTemporizado(nullptr), // Llama al constructor base
    uart(port),
    state(FSM_State::INIT_START),
    lastCmdTimestamp(0),
    handlerTick(0),
    lastSystick(0), // Contador de ms
    clientConnected(false),
    currentLinkID(0),
    linePos(0),
    sendDataPtr(nullptr),
    sendDataLen(0),
    sendDataLinkID(0)
{
    memset(apIP, 0, sizeof(apIP));
    memset(lineBuffer, 0, sizeof(lineBuffer));
}

void ESP001::start() {
    lastCmdTimestamp = lastSystick;
    state = FSM_State::INIT_START;
}

void ESP001::handler() {
    // Este handler es llamado por SysTick_Handler (asumimos cada 1ms)
    lastSystick++; // Incrementamos nuestro propio contador de tiempo

    // 1. Procesar todos los bytes pendientes del buffer de RX
    processRx();

    // 2. Controlar timeouts de comandos AT
    if (state != FSM_State::READY && state != FSM_State::ERROR) {
        if ((lastSystick - lastCmdTimestamp) > ESP_CMD_TIMEOUT_MS) {
            // ¡Timeout! El módulo no respondió.
            resetFSM(FSM_State::INIT_START, "CMD TIMEOUT");
            return;
        }
    }

    // 3. Ejecutar la máquina de estados principal
    // Esta FSM se ejecuta cada 10ms (handlerTick) para no saturar
    handlerTick++;
    if (handlerTick < 10) { // 10ms tick
        return;
    }
    handlerTick = 0;

    char cmd_buffer[128];

    switch (state) {
        case FSM_State::INIT_START:
            sendCommand("ATE0\r\n"); // Desactivar eco
            state = FSM_State::INIT_WAIT_ATE0;
            lastCmdTimestamp = lastSystick;
            break;

        case FSM_State::INIT_WAIT_ATE0:
            // Espera OK, pero mandamos RST de todas formas
            sendCommand("AT+RST\r\n");
            state = FSM_State::INIT_WAIT_RST;
            lastCmdTimestamp = lastSystick;
            break;

        case FSM_State::INIT_WAIT_RST:
            // La FSM avanza a SET_CWMODE al recibir "ready" en processLine()
            break;

        case FSM_State::SET_CWMODE:
            sendCommand("AT+CWMODE=2\r\n"); // Modo Access Point (AP)
            state = FSM_State::WAIT_CWMODE;
            lastCmdTimestamp = lastSystick;
            break;

        case FSM_State::WAIT_CWMODE:
            // Espera "OK"
            break;

        case FSM_State::SET_AP_CONFIG:
            // Configura el SSID y contraseña de nuestra red Wi-Fi
            sprintf(cmd_buffer, "AT+CWSAP=\"%s\",\"%s\",5,3\r\n", AP_SSID, AP_PASS);
            sendCommand(cmd_buffer);
            state = FSM_State::WAIT_AP_CONFIG;
            lastCmdTimestamp = lastSystick;
            break;

        case FSM_State::WAIT_AP_CONFIG:
            // Espera "OK"
            break;

        case FSM_State::SET_CIPMUX:
            sendCommand("AT+CIPMUX=1\r\n"); // Habilitar conexiones múltiples
            state = FSM_State::WAIT_CIPMUX;
            lastCmdTimestamp = lastSystick;
            break;

        case FSM_State::WAIT_CIPMUX:
            // Espera "OK"
            break;

        case FSM_State::SET_CIPSERVER:
            // Inicia el servidor en puerto 80
            sprintf(cmd_buffer, "AT+CIPSERVER=1,%d\r\n", (int)SERVER_PORT);
            sendCommand(cmd_buffer);
            state = FSM_State::WAIT_CIPSERVER;
            lastCmdTimestamp = lastSystick;
            break;

        case FSM_State::WAIT_CIPSERVER:
            // Espera "OK"
            break;

        case FSM_State::GET_IP:
            sendCommand("AT+CIFSR\r\n"); // Consultar nuestra IP
            state = FSM_State::WAIT_IP;
            lastCmdTimestamp = lastSystick;
            break;

        case FSM_State::WAIT_IP:
            // Espera "+CIFSR:APIP,..." y "OK"
            break;

        case FSM_State::READY:
            // El módulo está listo.
            break;

        case FSM_State::ERROR:
            // Estado de error. Intentar reiniciar cada 10 segundos.
            if ((lastSystick - lastCmdTimestamp) > 10000) {
                state = FSM_State::INIT_START;
            }
            break;

        // --- Estados de envío de datos ---
        case FSM_State::SEND_DATA_START:
            sprintf(cmd_buffer, "AT+CIPSEND=%d,%d\r\n", (int)sendDataLinkID, (int)sendDataLen);
            sendCommand(cmd_buffer);
            state = FSM_State::SEND_DATA_WAIT_PROMPT;
            lastCmdTimestamp = lastSystick;
            break;

        case FSM_State::SEND_DATA_WAIT_PROMPT:
            // Espera el ">" en processLine()
            break;

        case FSM_State::SEND_DATA_WRITE:
            // Estado activado por processLine() al ver ">"
            writeRaw(sendDataPtr, sendDataLen);
            state = FSM_State::SEND_DATA_WAIT_OK;
            lastCmdTimestamp = lastSystick;
            break;

        case FSM_State::SEND_DATA_WAIT_OK:
            // Espera "SEND OK" en processLine()
            break;
    }
}

void ESP001::processRx() {
    int16_t c;
    // Vacía el buffer de 'serialCom'
    while ((c = uart.Recibir()) != serialCom::NO_DATA) { //
        char ch = (char)c;

        if (ch == '\n') {
            if (linePos > 0 && lineBuffer[linePos-1] == '\r') {
                // Fin de línea detectado (\r\n)
                lineBuffer[linePos-1] = '\0'; // Terminar el string
                processLine(lineBuffer);
                linePos = 0; // Resetear para la próxima línea
            } else {
                 linePos = 0; // Error de formato, descartar
            }
        } else if (linePos < (ESP_LINE_BUFFER_SIZE - 1)) {
            lineBuffer[linePos++] = ch;
        } else {
            linePos = 0; // Overflow del búfer de línea, descartar
        }
    }
}

void ESP001::processLine(const char* line) {
    // Parsea la respuesta y avanza la FSM
    // --- Respuestas genéricas ---
    if (strcmp(line, "OK") == 0) {
        if (state == FSM_State::WAIT_CWMODE) state = FSM_State::SET_AP_CONFIG;
        else if (state == FSM_State::WAIT_AP_CONFIG) state = FSM_State::SET_CIPMUX;
        else if (state == FSM_State::WAIT_CIPMUX) state = FSM_State::SET_CIPSERVER;
        else if (state == FSM_State::WAIT_CIPSERVER) state = FSM_State::GET_IP;
        else if (state == FSM_State::WAIT_IP) state = FSM_State::READY; // "OK" finaliza el comando CIFSR
    }
    else if (strcmp(line, "ERROR") == 0) {
        if (state == FSM_State::SEND_DATA_WAIT_OK) {
            state = FSM_State::READY; // Error al enviar (cliente desconectado)
        } else {
            resetFSM(FSM_State::INIT_START, "AT ERROR");
        }
    }
    else if (strcmp(line, "ready") == 0) {
        if (state == FSM_State::INIT_WAIT_RST) {
            state = FSM_State::SET_CWMODE;
        }
    }
    // --- Respuestas de IP ---
    else if (strstr(line, "+CIFSR:APIP,\"") == line) {
        // Parsea la IP: +CIFSR:APIP,"192.168.4.1"
        const char* start = line + 15; // Avanza hasta después de la comilla
        const char* end = strchr(start, '"');
        if (end) {
            size_t len = end - start;
            if (len < 16) {
                strncpy(apIP, start, len);
                apIP[len] = '\0';
                // La app Qt espera 192.168.4.1
            }
        }
    }
    // --- Respuestas del servidor TCP ---
    else if (strstr(line, ",CONNECT") != NULL) {
        // Formato: "0,CONNECT" (o 1, 2, 3, 4)
        int linkID = atoi(line);
        if (!clientConnected) { // Aceptamos solo al primer cliente
            clientConnected = true;
            currentLinkID = (uint8_t)linkID;
        }
    }
    else if (strstr(line, ",CLOSED") != NULL) {
        // Formato: "0,CLOSED"
        int linkID = atoi(line);
        if (clientConnected && (uint8_t)linkID == currentLinkID) {
            clientConnected = false;
        }
    }
    // --- Respuestas de envío de datos ---
    else if (strcmp(line, ">") == 0) {
        if (state == FSM_State::SEND_DATA_WAIT_PROMPT) {
            state = FSM_State::SEND_DATA_WRITE;
        }
    }
    else if (strcmp(line, "SEND OK") == 0) {
        if (state == FSM_State::SEND_DATA_WAIT_OK) {
            state = FSM_State::READY;
        }
    }
}

void ESP001::resetFSM(FSM_State newState, const char* errorMsg) {
    state = newState;
    lastCmdTimestamp = lastSystick; // Pone un timestamp para el reintento
    clientConnected = false;
}

void ESP001::sendCommand(const char* cmd) {
    // Pasa el comando directamente a tu clase 'serialCom'
    uart.Transmitir((uint8_t*)cmd, strlen(cmd)); //
}

void ESP001::writeRaw(const char* data, uint16_t len) {
    // Pasa los datos crudos directamente a tu clase 'serialCom'
    uart.Transmitir((uint8_t*)data, len); //
}

bool ESP001::sendData(uint8_t linkID, const char* data, uint16_t len) {
    if (state != FSM_State::READY) {
        return false; // El módulo está ocupado
    }

    sendDataPtr = data;
    sendDataLen = len;
    sendDataLinkID = linkID;
    state = FSM_State::SEND_DATA_START;

    // El handler() tomará el control desde aquí
    return true;
}
