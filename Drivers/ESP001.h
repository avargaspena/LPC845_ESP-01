/*
 * ESP001.h
 *
 * Driver C++ no bloqueante para el ESP-001
 * Basado en comandos AT y una FSM temporizada.
 * Se integra con la clase 'serialCom' del proyecto.
 *
 * Configurado para operar en modo Access Point (AP) y
 * crear un servidor en 192.168.4.1, puerto 80,
 * para coincidir con la app Qt.
 *
 * Profesor - 2024
 */

#ifndef ESP001_H_
#define ESP001_H_

#include "PerifericoTemporizado.h"
#include "serialCom.h" // <-- Utiliza tu clase HAL
#include <stdint.h>
#include <stdbool.h>

// --- Configuración del Módulo ---
// Configuración del Access Point que creará el ESP
// La app Qt se conectará a esta red
#define AP_SSID     "Oximetro_ESP"
#define AP_PASS     "12345678"
#define SERVER_PORT 80

#define ESP_LINE_BUFFER_SIZE 128
#define ESP_CMD_TIMEOUT_MS 5000 // 5 segundos de timeout para comandos AT

class ESP001 : public PerifericoTemporizado {
public:
    // Estado de la máquina de estados principal (comandos AT)
    enum class FSM_State {
        INIT_START,
        INIT_WAIT_ATE0,
        INIT_WAIT_RST,
        SET_CWMODE,
        WAIT_CWMODE,
        SET_AP_CONFIG,
        WAIT_AP_CONFIG,
        SET_CIPMUX,
        WAIT_CIPMUX,
        SET_CIPSERVER,
        WAIT_CIPSERVER,
        GET_IP,
        WAIT_IP,
        READY,
        ERROR,
        // Estados para enviar datos
        SEND_DATA_START,
        SEND_DATA_WAIT_PROMPT,
        SEND_DATA_WRITE,
        SEND_DATA_WAIT_OK
    };

    /**
     * @brief Constructor
     * @param port Referencia a la instancia de 'serialCom' que usará.
     */
    ESP001(serialCom& port);

    /**
     * @brief Inicia la máquina de estados.
     */
    void start();

    /**
     * @brief handler() principal (llamado por SysTick)
     */
    void handler() override;

    /**
     * @brief Intenta enviar datos a un cliente conectado.
     * @param linkID El ID del cliente (0-4)
     * @param data Puntero a los datos a enviar
     * @param len Longitud de los datos
     * @return true si se acepta el envío, false si está ocupado.
     */
    bool sendData(uint8_t linkID, const char* data, uint16_t len);

    // --- Funciones de Estado ---
    bool isClientConnected() const { return clientConnected; }
    bool isReady() const { return state == FSM_State::READY; }
    bool isSending() const {
        return (state == FSM_State::SEND_DATA_START) ||
               (state == FSM_State::SEND_DATA_WAIT_PROMPT) ||
               (state == FSM_State::SEND_DATA_WRITE) ||
               (state == FSM_State::SEND_DATA_WAIT_OK);
    }
    uint8_t getClientLinkID() const { return currentLinkID; }
    const char* getIPAddress() const { return apIP; }

private:
    serialCom& uart; // Referencia a tu driver UART

    // --- Estado de la FSM ---
    FSM_State state;
    uint32_t lastCmdTimestamp; // Para timeouts
    uint32_t handlerTick;      // Contador interno para temporizar
    uint32_t lastSystick;      // Para calcular el delta-time

    // --- Estado de la conexión ---
    bool clientConnected;
    uint8_t currentLinkID;
    char apIP[16];

    // --- Búfer de línea para parsear respuestas ---
    char lineBuffer[ESP_LINE_BUFFER_SIZE];
    uint8_t linePos;

    // --- Búfer de envío de datos ---
    const char* sendDataPtr;
    uint16_t sendDataLen;
    uint8_t sendDataLinkID;

    // --- Métodos Privados ---
    void processRx();           // Procesa bytes desde serialCom::Recibir()
    void processLine(const char* line); // Parsea una línea de respuesta AT
    void sendCommand(const char* cmd);  // Envía un comando AT vía serialCom
    void writeRaw(const char* data, uint16_t len); // Envía datos crudos vía serialCom
    void resetFSM(FSM_State newState, const char* errorMsg);
};

#endif /* ESP001_H_ */
